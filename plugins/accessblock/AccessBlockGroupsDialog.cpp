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
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>


AccessBlockGroupsDialog::AccessBlockGroupsDialog( const QJsonObject& settings, const QStringList& legacyUrls,
												 const QStringList& legacyApps, QWidget* parent ) :
	QDialog( parent ),
	m_settings( settings ),
	m_legacyUrls( legacyUrls ),
	m_legacyApps( legacyApps ),
	m_groups( new QListWidget( this ) ),
	m_services( new QTreeWidget( this ) ),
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
	m_services->setHeaderHidden( true );
	m_services->setSelectionMode( QAbstractItemView::NoSelection );
	m_services->setRootIsDecorated( true );
	m_services->setUniformRowHeights( true );

	const auto& catalog = AccessBlockCatalog::instance();
	QStringList knownIds;
	QMap<QString, QTreeWidgetItem*> categoryNodes;
	const auto categoryItemFor = [this, &categoryNodes]( const QString& key, const QString& label ) {
		auto* node = categoryNodes.value( key, nullptr );
		if( node == nullptr )
		{
			node = new QTreeWidgetItem( m_services );
			node->setData( 0, Qt::UserRole, QStringLiteral("") );
			node->setData( 0, Qt::UserRole + 1, label );
			node->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
			node->setCheckState( 0, Qt::Unchecked );
			categoryNodes.insert( key, node );
			m_serviceCategoryItems.append( node );
		}
		return node;
	};

	for( const auto& value : catalog.services() )
	{
		const auto service = value.toObject();
		const auto id = service.value( QStringLiteral("id") ).toString();
		knownIds.append( id );
		const auto category = service.value( QStringLiteral("category") ).toString();
		const auto categoryName = category == QStringLiteral("AI services") ? tr("AI services") :
				category == QStringLiteral("Search and portals") ? tr("Search and portals") : category;
		auto* parentNode = categoryItemFor( category, categoryName );
		auto* item = new QTreeWidgetItem( parentNode );
		item->setText( 0, tr("%1 (%2 rules)")
				.arg( service.value( QStringLiteral("name") ).toString() )
				.arg( service.value( QStringLiteral("domains") ).toArray().size() * 2 ) );
		item->setData( 0, Qt::UserRole, id );
		item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
		item->setCheckState( 0, Qt::Unchecked );
		item->setToolTip( 0, tr("Source: %1\nOmitted entries: %2 (unsupported patterns, tracking or public suffixes).\nService lists may include other products from the same provider.")
				.arg( service.value( QStringLiteral("source") ).toString() )
				.arg( service.value( QStringLiteral("omitted") ).toArray().size() ) );
		m_serviceItems.append( item );
	}
	// Preserve unavailable IDs from a newer/different catalog so they cannot silently disappear on Save.
	auto savedIds = catalog.resolveServiceIds( m_settings.commonServices() );
	for( const auto& group : m_settings.groups )
	{
		savedIds.append( catalog.resolveServiceIds( AccessBlockGroupSettings::rules( group.toObject().value( QStringLiteral("services") ) ) ) );
	}
	for( const auto& id : AccessBlockGroupSettings::uniqueRules( savedIds ) )
	{
		if( !knownIds.contains( id ) )
		{
			auto* parentNode = categoryItemFor( QStringLiteral("__unavailable__"), tr("Unavailable services") );
			auto* item = new QTreeWidgetItem( parentNode );
			item->setText( 0, tr("Unavailable service: %1").arg( id ) );
			item->setData( 0, Qt::UserRole, id );
			item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
			item->setCheckState( 0, Qt::Unchecked );
			m_serviceItems.append( item );
		}
	}
	m_services->expandAll();
	rulesLayout->addRow( tr("Services (Chrome / Edge)"), m_services );

	m_catalogHelp = new QLabel( this );
	m_catalogHelp->setObjectName( QStringLiteral("blockCatalogHelp") );
	m_catalogHelp->setWordWrap( true );
	m_catalogHelp->setVisible( false );
	rulesLayout->addRow( m_catalogHelp );

	m_urls->setPlaceholderText( tr("One domain or URL pattern per line") );
	m_urls->setToolTip( tr("Plain domains and IP addresses use Windows network filtering. Browser URL patterns use Chrome and Edge policies.") );
	m_apps->setPlaceholderText( tr("One executable name per line") );
	rulesLayout->addRow( tr("Domains and URL patterns"), m_urls );
	rulesLayout->addRow( tr("Applications"), m_apps );
	columns->addWidget( rulesBox, 2 );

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
	connect( m_services, &QTreeWidget::itemChanged, this, &AccessBlockGroupsDialog::handleServiceItemChanged );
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


void AccessBlockGroupsDialog::handleServiceItemChanged( QTreeWidgetItem* item, int column )
{
	if( item == nullptr || column != 0 )
	{
		return;
	}
	if( item->data( 0, Qt::UserRole ).toString().isEmpty() )
	{
		const auto targetState = item->checkState( 0 ) == Qt::Checked ? Qt::Checked : Qt::Unchecked;
		const QSignalBlocker blocker( m_services );
		for( int i = 0; i < item->childCount(); ++i )
		{
			item->child( i )->setCheckState( 0, targetState );
		}
	}
	updateServiceTreeSummary();
}


void AccessBlockGroupsDialog::updateServiceTreeSummary()
{
	{
		const QSignalBlocker blocker( m_services );
		for( auto* categoryItem : std::as_const( m_serviceCategoryItems ) )
		{
			const int total = categoryItem->childCount();
			int checked = 0;
			for( int i = 0; i < total; ++i )
			{
				if( categoryItem->child( i )->checkState( 0 ) == Qt::Checked )
				{
					++checked;
				}
			}
			const auto label = categoryItem->data( 0, Qt::UserRole + 1 ).toString();
			categoryItem->setText( 0, QStringLiteral("%1 (%2/%3)").arg( label ).arg( checked ).arg( total ) );
			categoryItem->setCheckState( 0, checked == 0 ? Qt::Unchecked
										 : ( checked == total ? Qt::Checked : Qt::PartiallyChecked ) );
		}
	}

	const auto& catalog = AccessBlockCatalog::instance();
	QString error = catalog.error();
	if( error.isEmpty() )
	{
		catalog.urls( checkedServiceIds(), &error );
	}
	m_catalogHelp->setText( error );
	m_catalogHelp->setVisible( error.isEmpty() == false );
}


QStringList AccessBlockGroupsDialog::checkedServiceIds() const
{
	QStringList services;
	for( const auto* item : m_serviceItems )
	{
		if( item->checkState( 0 ) == Qt::Checked )
		{
			const auto id = item->data( 0, Qt::UserRole ).toString();
			if( id.isEmpty() == false )
			{
				services.append( id );
			}
		}
	}
	return services;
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
	const auto services = AccessBlockCatalog::instance().resolveServiceIds(
			common ? m_settings.commonServices() : AccessBlockGroupSettings::rules( group.value( QStringLiteral("services") ) ) );
	{
		const QSignalBlocker blocker( m_services );
		for( auto* item : std::as_const( m_serviceItems ) )
		{
			item->setCheckState( 0, services.contains( item->data( 0, Qt::UserRole ).toString() ) ? Qt::Checked : Qt::Unchecked );
		}
	}
	updateServiceTreeSummary();
	m_urls->setPlainText( ( common ? m_settings.commonUrls( m_legacyUrls ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("urls") ) ) ).join( QLatin1Char('\n') ) );
	m_apps->setPlainText( ( common ? m_settings.commonApps( m_legacyApps ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("apps") ) ) ).join( QLatin1Char('\n') ) );
	m_rename->setEnabled( common == false );
	m_remove->setEnabled( common == false );
}


void AccessBlockGroupsDialog::storeRules( const QString& groupId )
{
	const auto urls = AccessBlockGroupSettings::uniqueRules( m_urls->toPlainText().split( QLatin1Char('\n') ) );
	const auto apps = AccessBlockGroupSettings::uniqueRules( m_apps->toPlainText().split( QLatin1Char('\n') ), Qt::CaseInsensitive );
	const auto services = checkedServiceIds();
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
		if( group.key() != groupId &&
			group.value().toObject().value( QStringLiteral("name") ).toString().compare( name, Qt::CaseInsensitive ) == 0 )
		{
			duplicate = true;
			break;
		}
	}
	if( duplicate )
	{
		QMessageBox::warning( this, tr("Block groups"), tr("A group with this name already exists.") );
		return {};
	}
	return name;
}


QString AccessBlockGroupsDialog::selectedGroupId() const
{
	return m_groups->currentItem() ? m_groups->currentItem()->data( Qt::UserRole ).toString() : QString();
}
