#include "AccessBlockGroupsDialog.h"
#include "AccessBlockCatalog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>


AccessBlockGroupsDialog::AccessBlockGroupsDialog( const QJsonObject& settings, const QStringList& legacyUrls,
												 const QStringList& legacyApps, QWidget* parent ) :
	QDialog( parent ),
	m_settings( settings ),
	m_legacyUrls( legacyUrls ),
	m_legacyApps( legacyApps ),
	m_groups( new QListWidget( this ) ),
	m_services( new QListWidget( this ) ),
	m_urls( new QPlainTextEdit( this ) ),
	m_apps( new QPlainTextEdit( this ) ),
	m_rename( new QPushButton( tr("Rename"), this ) ),
	m_remove( new QPushButton( tr("Remove"), this ) )
{
	setWindowTitle( tr("Block groups") );
	resize( 940, 680 );

	auto* layout = new QVBoxLayout( this );
	auto* columns = new QHBoxLayout;
	layout->addLayout( columns, 1 );

	auto* groupBox = new QGroupBox( tr("Groups"), this );
	auto* groupLayout = new QVBoxLayout( groupBox );
	groupLayout->addWidget( m_groups );
	auto* add = new QPushButton( tr("Add group"), this );
	groupLayout->addWidget( add );
	groupLayout->addWidget( m_rename );
	groupLayout->addWidget( m_remove );
	columns->addWidget( groupBox );

	auto* rulesBox = new QGroupBox( tr("Rules"), this );
	auto* rulesLayout = new QFormLayout( rulesBox );
	m_services->setObjectName( QStringLiteral("blockServices") );
	m_services->setSelectionMode( QAbstractItemView::NoSelection );
	const auto& catalog = AccessBlockCatalog::instance();
	QStringList knownIds;
	for( const auto& value : catalog.services() )
	{
		const auto service = value.toObject();
		const auto id = service.value( QStringLiteral("id") ).toString();
		knownIds.append( id );
		const auto category = service.value( QStringLiteral("category") ).toString();
		const auto categoryName = category == QStringLiteral("AI services") ? tr("AI services") :
				category == QStringLiteral("Search and portals") ? tr("Search and portals") : category;
		auto* item = new QListWidgetItem( tr("%1 / %2 (%3 rules)")
				.arg( categoryName, service.value( QStringLiteral("name") ).toString() )
				.arg( service.value( QStringLiteral("domains") ).toArray().size() * 2 ), m_services );
		item->setData( Qt::UserRole, id );
		item->setCheckState( Qt::Unchecked );
		item->setToolTip( tr("Source: %1\nOmitted entries: %2 (unsupported patterns, tracking or public suffixes).\nService lists may include other products from the same provider.")
				.arg( service.value( QStringLiteral("source") ).toString() )
				.arg( service.value( QStringLiteral("omitted") ).toArray().size() ) );
	}
	// Preserve unavailable IDs from a newer/different catalog so they cannot silently disappear on Save.
	auto savedIds = m_settings.commonServices();
	for( const auto& group : m_settings.groups )
	{
		savedIds.append( AccessBlockGroupSettings::rules( group.toObject().value( QStringLiteral("services") ) ) );
	}
	for( const auto& id : AccessBlockGroupSettings::uniqueRules( savedIds ) )
	{
		if( !knownIds.contains( id ) )
		{
			auto* item = new QListWidgetItem( tr("Unavailable service: %1").arg( id ), m_services );
			item->setData( Qt::UserRole, id );
			item->setCheckState( Qt::Unchecked );
		}
	}
	rulesLayout->addRow( tr("Services (Chrome / Edge)"), m_services );
	auto* catalogHelp = new QLabel( catalog.error().isEmpty() ?
		tr("Service selections expand automatically into HTTP/HTTPS rules. Review the combined list before applying. Catalog: %1")
			.arg( catalog.revision().left( 12 ) ) : catalog.error(), this );
	catalogHelp->setWordWrap( true );
	rulesLayout->addRow( catalogHelp );
	m_urls->setPlaceholderText( tr("One domain or URL pattern per line") );
	m_urls->setToolTip( tr("Plain domains and IP addresses use Windows network filtering. Browser URL patterns use Chrome and Edge policies.") );
	m_apps->setPlaceholderText( tr("One executable name per line") );
	rulesLayout->addRow( tr("Domains and URL patterns"), m_urls );
	rulesLayout->addRow( tr("Applications"), m_apps );
	columns->addWidget( rulesBox, 2 );

	auto* commonHelp = new QLabel( tr("Common rules are included whenever you apply a block."), this );
	commonHelp->setWordWrap( true );
	layout->addWidget( commonHelp );
	auto* buttons = new QDialogButtonBox( QDialogButtonBox::Save | QDialogButtonBox::Cancel, this );
	layout->addWidget( buttons );
	connect( buttons, &QDialogButtonBox::accepted, this, [this] {
		storeRules( selectedGroupId() );
		accept();
	} );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
	connect( add, &QPushButton::clicked, this, &AccessBlockGroupsDialog::addGroup );
	connect( m_rename, &QPushButton::clicked, this, &AccessBlockGroupsDialog::renameGroup );
	connect( m_remove, &QPushButton::clicked, this, &AccessBlockGroupsDialog::removeGroup );
	connect( m_groups, &QListWidget::currentItemChanged, this, &AccessBlockGroupsDialog::selectGroup );
	{
		const QSignalBlocker groupListBlocker( m_groups );
		for( auto group = m_settings.groups.constBegin(); group != m_settings.groups.constEnd(); ++group )
		{
			auto* item = new QListWidgetItem( group.value().toObject().value( QStringLiteral("name") ).toString(), m_groups );
			item->setData( Qt::UserRole, group.key() );
		}
		m_groups->sortItems();
		m_groups->insertItem( 0, tr("Common rules") );
		m_groups->setCurrentRow( 0 );
	}
	selectGroup( m_groups->currentItem(), nullptr );
}


QJsonObject AccessBlockGroupsDialog::settings() const
{
	return m_settings.toJson();
}


void AccessBlockGroupsDialog::selectGroup( QListWidgetItem* current, QListWidgetItem* previous )
{
	if( previous )
	{
		storeRules( previous->data( Qt::UserRole ).toString() );
	}

	const auto groupId = current ? current->data( Qt::UserRole ).toString() : QString();
	const bool common = groupId.isEmpty();
	const auto group = m_settings.groups.value( groupId ).toObject();
	const auto services = common ? m_settings.commonServices() : AccessBlockGroupSettings::rules( group.value( QStringLiteral("services") ) );
	for( int row = 0; row < m_services->count(); ++row )
	{
		auto* item = m_services->item( row );
		item->setCheckState( services.contains( item->data( Qt::UserRole ).toString() ) ? Qt::Checked : Qt::Unchecked );
	}
	m_urls->setPlainText( ( common ? m_settings.commonUrls( m_legacyUrls ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("urls") ) ) ).join( QLatin1Char('\n') ) );
	m_apps->setPlainText( ( common ? m_settings.commonApps( m_legacyApps ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("apps") ) ) ).join( QLatin1Char('\n') ) );
	m_rename->setEnabled( common == false );
	m_remove->setEnabled( common == false );
}


void AccessBlockGroupsDialog::storeRules( const QString& groupId )
{
	const auto urls = AccessBlockGroupSettings::uniqueRules( m_urls->toPlainText().split( QLatin1Char('\n') ) );
	const auto apps = AccessBlockGroupSettings::uniqueRules( m_apps->toPlainText().split( QLatin1Char('\n') ), Qt::CaseInsensitive );
	QStringList services;
	for( int row = 0; row < m_services->count(); ++row )
	{
		const auto* item = m_services->item( row );
		if( item->checkState() == Qt::Checked )
		{
			services.append( item->data( Qt::UserRole ).toString() );
		}
	}
	if( groupId.isEmpty() )
	{
		if( urls != m_settings.commonUrls( m_legacyUrls ) || apps != m_settings.commonApps( m_legacyApps ) )
		{
			m_settings.setCommonRules( urls, apps );
		}
		m_settings.setCommonServices( services );
		return;
	}
	if( m_settings.groups.contains( groupId ) == false )
	{
		return;
	}
	auto group = m_settings.groups.value( groupId ).toObject();
	group.insert( QStringLiteral("urls"), QJsonArray::fromStringList( urls ) );
	group.insert( QStringLiteral("apps"), QJsonArray::fromStringList( apps ) );
	group.insert( QStringLiteral("services"), QJsonArray::fromStringList( services ) );
	m_settings.groups.insert( groupId, group );
}


void AccessBlockGroupsDialog::addGroup()
{
	const auto name = promptForGroupName( {} );
	if( name.isEmpty() )
	{
		return;
	}
	const auto id = QUuid::createUuid().toString( QUuid::WithoutBraces );
	m_settings.groups.insert( id, QJsonObject{ { QStringLiteral("name"), name } } );
	auto* item = new QListWidgetItem( name, m_groups );
	item->setData( Qt::UserRole, id );
	m_groups->setCurrentItem( item );
}


void AccessBlockGroupsDialog::renameGroup()
{
	const auto id = selectedGroupId();
	const auto name = promptForGroupName( id );
	if( name.isEmpty() )
	{
		return;
	}
	auto group = m_settings.groups.value( id ).toObject();
	group.insert( QStringLiteral("name"), name );
	m_settings.groups.insert( id, group );
	m_groups->currentItem()->setText( name );
}


void AccessBlockGroupsDialog::removeGroup()
{
	const auto id = selectedGroupId();
	m_settings.groups.remove( id );
	const auto computerIds = m_settings.assignments.keys();
	for( const auto& computerId : computerIds )
	{
		auto assigned = AccessBlockGroupSettings::assignedGroupIds( m_settings.assignments.value( computerId ) );
		if( assigned.removeAll( id ) > 0 )
		{
			if( assigned.isEmpty() )
			{
				m_settings.assignments.remove( computerId );
			}
			else
			{
				m_settings.assignments.insert( computerId, AccessBlockGroupSettings::assignmentValue( assigned ) );
			}
		}
	}
	const auto row = m_groups->currentRow();
	m_groups->setCurrentRow( 0 );
	delete m_groups->takeItem( row );
}


QString AccessBlockGroupsDialog::promptForGroupName( const QString& groupId )
{
	bool accepted = false;
	const auto currentName = m_settings.groups.value( groupId ).toObject().value( QStringLiteral("name") ).toString();
	const auto name = QInputDialog::getText( this, tr("Block groups"), tr("Group name"), QLineEdit::Normal, currentName, &accepted ).trimmed();
	if( accepted == false || name.isEmpty() )
	{
		return {};
	}
	bool duplicate = name.compare( tr("Common rules"), Qt::CaseInsensitive ) == 0;
	for( auto group = m_settings.groups.constBegin(); group != m_settings.groups.constEnd(); ++group )
	{
		if( group.key() != groupId && name.compare( group.value().toObject().value( QStringLiteral("name") ).toString(), Qt::CaseInsensitive ) == 0 )
		{
			duplicate = true;
			break;
		}
	}
	if( duplicate )
	{
		QMessageBox::warning( this, tr("Block groups"), tr("Choose a group name that is not already in use.") );
		return {};
	}
	return name;
}


QString AccessBlockGroupsDialog::selectedGroupId() const
{
	const auto* item = m_groups->currentItem();
	return item ? item->data( Qt::UserRole ).toString() : QString();
}
