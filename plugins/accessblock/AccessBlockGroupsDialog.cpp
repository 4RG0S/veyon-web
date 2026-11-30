#include "AccessBlockGroupsDialog.h"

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
	m_urls( new QPlainTextEdit( this ) ),
	m_apps( new QPlainTextEdit( this ) ),
	m_rename( new QPushButton( tr("Rename"), this ) ),
	m_remove( new QPushButton( tr("Remove"), this ) )
{
	setWindowTitle( tr("Block groups") );
	resize( 690, 440 );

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
	m_urls->setPlainText( ( common ? m_settings.commonUrls( m_legacyUrls ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("urls") ) ) ).join( QLatin1Char('\n') ) );
	m_apps->setPlainText( ( common ? m_settings.commonApps( m_legacyApps ) : AccessBlockGroupSettings::rules( group.value( QStringLiteral("apps") ) ) ).join( QLatin1Char('\n') ) );
	m_rename->setEnabled( common == false );
	m_remove->setEnabled( common == false );
}


void AccessBlockGroupsDialog::storeRules( const QString& groupId )
{
	const auto urls = AccessBlockGroupSettings::uniqueRules( m_urls->toPlainText().split( QLatin1Char('\n') ) );
	const auto apps = AccessBlockGroupSettings::uniqueRules( m_apps->toPlainText().split( QLatin1Char('\n') ), Qt::CaseInsensitive );
	if( groupId.isEmpty() )
	{
		if( urls != m_settings.commonUrls( m_legacyUrls ) || apps != m_settings.commonApps( m_legacyApps ) )
		{
			m_settings.setCommonRules( urls, apps );
		}
		return;
	}
	if( m_settings.groups.contains( groupId ) == false )
	{
		return;
	}
	auto group = m_settings.groups.value( groupId ).toObject();
	group.insert( QStringLiteral("urls"), QJsonArray::fromStringList( urls ) );
	group.insert( QStringLiteral("apps"), QJsonArray::fromStringList( apps ) );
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
		if( m_settings.assignments.value( computerId ).toString() == id )
		{
			m_settings.assignments.remove( computerId );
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
