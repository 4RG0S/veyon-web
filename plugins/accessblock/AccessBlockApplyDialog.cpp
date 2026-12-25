#include "AccessBlockApplyDialog.h"
#include "AccessBlockCatalog.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QLabel>
#include <QMap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>


AccessBlockApplyDialog::AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
											   const QStringList& commonApps, const ComputerControlInterfaceList& computers,
											   QWidget* parent ) :
	QDialog( parent ),
	m_settings( settings ),
	m_commonUrls( commonUrls ),
	m_commonApps( commonApps ),
	m_group( new QComboBox( this ) )
{
	setWindowTitle( tr("Block access") );
	resize( 640, 490 );
	auto* layout = new QVBoxLayout( this );
	auto* form = new QFormLayout;
	layout->addLayout( form, 1 );
	auto* targets = new QListWidget( this );
	targets->setSelectionMode( QAbstractItemView::NoSelection );
	targets->setMaximumHeight( 104 );
	form->addRow( tr("Selected computers"), targets );

	QSet<QString> rememberedGroups;
	bool hasNewTarget = false;
	for( const auto& computer : computers )
	{
		const auto& details = computer->computer();
		const auto name = computer->computerName();
		const auto text = details.location().isEmpty() ? name : QStringLiteral("%1 / %2").arg( details.location(), name );
		if( computer->state() == ComputerControlInterface::State::Connected )
		{
			targets->addItem( text );
			const auto computerId = details.networkObjectUid().toString( QUuid::WithoutBraces );
			const auto assignment = m_settings.assignments.value( computerId );
			if( assignment.isString() )
			{
				rememberedGroups.insert( assignment.toString() );
			}
			else
			{
				hasNewTarget = true;
			}
		}
		else
		{
			targets->addItem( tr("%1 (offline)").arg( text ) );
		}
	}

	m_group->setPlaceholderText( tr("Choose a group") );
	m_group->addItem( tr("Common rules only"), QStringLiteral("") );
	QMap<QString, QString> groupsByName;
	for( auto group = m_settings.groups.constBegin(); group != m_settings.groups.constEnd(); ++group )
	{
		groupsByName.insert( group.value().toObject().value( QStringLiteral("name") ).toString(), group.key() );
	}
	for( auto group = groupsByName.constBegin(); group != groupsByName.constEnd(); ++group )
	{
		m_group->addItem( group.key(), group.value() );
	}
	auto initialGroup = m_group->count() == 1 ? 0 : -1;
	if( m_group->count() > 1 && hasNewTarget == false && rememberedGroups.size() == 1 )
	{
		initialGroup = m_group->findData( *rememberedGroups.constBegin() );
	}
	m_group->setCurrentIndex( initialGroup );
	form->addRow( tr("Block group"), m_group );

	auto* urlPreview = new QPlainTextEdit( this );
	auto* appPreview = new QPlainTextEdit( this );
	urlPreview->setReadOnly( true );
	appPreview->setReadOnly( true );
	form->addRow( tr("Domains and URL patterns"), urlPreview );
	form->addRow( tr("Applications"), appPreview );
	auto* ruleStatus = new QLabel( this );
	ruleStatus->setWordWrap( true );
	form->addRow( ruleStatus );

	auto* buttons = new QHBoxLayout;
	auto* apply = new QPushButton( tr("Block"), this );
	auto* unblock = new QPushButton( tr("Unblock access"), this );
	buttons->addStretch();
	buttons->addWidget( unblock );
	buttons->addWidget( apply );
	layout->addLayout( buttons );
	apply->setDefault( true );
	unblock->setAutoDefault( false );
	connect( apply, &QPushButton::clicked, this, &QDialog::accept );
	connect( unblock, &QPushButton::clicked, this, [this] { done( Unblock ); } );
	const auto updatePreview = [this, urlPreview, appPreview, ruleStatus, apply, unblock, targets, computers] {
		int connectedCount = 0;
		for( int row = 0; row < computers.size(); ++row )
		{
			const auto& computer = computers.at( row );
			const auto& details = computer->computer();
			const auto name = computer->computerName();
			const auto text = details.location().isEmpty() ? name : QStringLiteral("%1 / %2").arg( details.location(), name );
			const bool connected = computer->state() == ComputerControlInterface::State::Connected;
			targets->item( row )->setText( connected ? text : tr("%1 (offline)").arg( text ) );
			connectedCount += connected;
		}
		unblock->setEnabled( connectedCount > 0 );
		QString error;
		const auto effectiveUrls = urls( &error );
		const auto effectiveApps = apps();
		if( error.isEmpty() )
		{
			error = AccessBlockCatalog::limitError( effectiveUrls, effectiveApps );
		}
		urlPreview->setPlainText( effectiveUrls.join( QLatin1Char('\n') ) );
		appPreview->setPlainText( effectiveApps.join( QLatin1Char('\n') ) );
		ruleStatus->setText( error.isEmpty() ? tr("%1 / %2 URL rules, %3 application rules. Existing browser policies on the target may reduce available capacity.")
				.arg( effectiveUrls.size() ).arg( AccessBlockCatalog::MaximumUrls ).arg( effectiveApps.size() ) : error );
		apply->setEnabled( error.isEmpty() && connectedCount > 0 && m_group->currentIndex() >= 0 &&
						   ( effectiveUrls.isEmpty() == false || effectiveApps.isEmpty() == false ) );
	};
	connect( m_group, QOverload<int>::of( &QComboBox::currentIndexChanged ), this, updatePreview );
	for( const auto& computer : computers )
	{
		connect( computer.data(), &ComputerControlInterface::stateChanged, this, updatePreview );
	}
	updatePreview();
}


QString AccessBlockApplyDialog::groupId() const
{
	return m_group->currentData().toString();
}


QString AccessBlockApplyDialog::groupName() const
{
	return m_group->currentText();
}


QStringList AccessBlockApplyDialog::urls( QString* error ) const
{
	const auto group = m_settings.groups.value( groupId() ).toObject();
	QString localError;
	return AccessBlockCatalog::instance().effectiveUrls(
			m_commonUrls + AccessBlockGroupSettings::rules( group.value( QStringLiteral("urls") ) ),
			m_settings.selectedServices( groupId() ), error ? error : &localError );
}


QStringList AccessBlockApplyDialog::apps() const
{
	const auto group = m_settings.groups.value( groupId() ).toObject();
	return AccessBlockGroupSettings::uniqueRules( m_commonApps + AccessBlockGroupSettings::rules( group.value( QStringLiteral("apps") ) ),
												  Qt::CaseInsensitive );
}
