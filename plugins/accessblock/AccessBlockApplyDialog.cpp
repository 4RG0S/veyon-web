#include "AccessBlockApplyDialog.h"
#include "AccessBlockCatalog.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
QString computerBlockStatusText( const ComputerControlInterface::Pointer& computer )
{
	if( !computer )
	{
		return {};
	}
	return AccessBlockApplyDialog::formatBlockStatus(
			computer->state() == ComputerControlInterface::State::Connected,
			computer->showAccessBlockStatus(),
			computer->accessBlockStatus(),
			computer->accessBlockStatusGroup(),
			computer->accessBlockRequest() );
}

QList<AccessBlockApplyDialog::Target> buildTargets( const ComputerControlInterfaceList& computers,
													const ComputerControlInterfaceList& preselectedComputers )
{
	QSet<const ComputerControlInterface*> preselectedSet;
	for( const auto& computer : preselectedComputers )
	{
		if( computer )
		{
			preselectedSet.insert( computer.data() );
		}
	}

	QList<AccessBlockApplyDialog::Target> result;
	result.reserve( computers.size() );
	for( const auto& computer : computers )
	{
		const auto& details = computer->computer();
		const auto locationLabel = details.locationPath().isEmpty()
				? details.location().trimmed()
				: details.locationPath().trimmed();
		const auto locationKey = details.locationUid().isNull()
				? locationLabel
				: details.locationUid().toString( QUuid::WithoutBraces );
		result.append( {
			details.networkObjectUid().toString( QUuid::WithoutBraces ),
			locationLabel,
			computer->computerName(),
			computer->state() == ComputerControlInterface::State::Connected,
			preselectedSet.contains( computer.data() ),
			computerBlockStatusText( computer ),
			locationKey
		} );
	}
	return result;
}
}


QString AccessBlockApplyDialog::formatBlockStatus( bool connected, bool showStatus,
												   const ComputerControlInterface::AccessBlockStatus& status,
												   const QString& confirmedGroup,
												   const ComputerControlInterface::AccessBlockRequest& request )
{
	if( !connected )
	{
		return {};
	}
	const bool statusKnown = status.revision.isNull() == false;
	const bool statusActive = statusKnown && ( status.active || status.browserEnforcementUnconfirmed == true );
	const auto activeLabel = confirmedGroup.isEmpty() ? tr("Blocked") : confirmedGroup;
	if( showStatus )
	{
		return statusActive ? activeLabel : tr("Not blocked");
	}
	if( request.time.isValid() )
	{
		using Delivery = ComputerControlInterface::AccessBlockRequest::Delivery;
		const bool clearing = request.group.isEmpty();
		const bool failed = request.delivery == Delivery::Failed || request.delivery == Delivery::Rejected;
		const bool pending = request.delivery == Delivery::Queued ||
							 request.delivery == Delivery::Sent ||
							 request.delivery == Delivery::Unverified;
		if( clearing )
		{
			if( failed )
			{
				return statusActive ? tr("%1 (unblock failed)").arg( activeLabel ) : tr("Unblock failed");
			}
			if( pending )
			{
				return statusActive ? tr("%1 (unblock unconfirmed)").arg( activeLabel ) : tr("Unblock unconfirmed");
			}
			return statusActive ? activeLabel : tr("Not blocked");
		}
		if( failed )
		{
			return statusActive ? tr("%1 (apply failed)").arg( activeLabel ) : tr("%1 (failed)").arg( request.group );
		}
		if( pending )
		{
			return statusActive ? tr("%1 (update unconfirmed)").arg( activeLabel ) : tr("%1 (unconfirmed)").arg( request.group );
		}
		return request.group;
	}
	return statusActive ? activeLabel : tr("Not blocked");
}


AccessBlockApplyDialog::AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
											   const QStringList& commonApps, const ComputerControlInterfaceList& computers,
											   QWidget* parent, const ComputerControlInterfaceList& preselectedComputers ) :
	AccessBlockApplyDialog( settings, commonUrls, commonApps, buildTargets( computers, preselectedComputers ), parent )
{
	m_computers = computers;
	for( int row = 0; row < m_computers.size(); ++row )
	{
		const auto& computer = m_computers.at( row );
		const auto syncTarget = [this, row] {
			const auto& current = m_computers.at( row );
			setTargetState( row, current->computerName(),
							current->state() == ComputerControlInterface::State::Connected,
							computerBlockStatusText( current ) );
		};
		connect( computer.data(), &ComputerControlInterface::stateChanged, this, syncTarget );
		connect( computer.data(), &ComputerControlInterface::accessBlockRequestChanged, this, syncTarget );
	}
}


AccessBlockApplyDialog::AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
											   const QStringList& commonApps, const QList<Target>& targets,
											   QWidget* parent ) :
	QDialog( parent ),
	m_settings( settings ),
	m_commonUrls( commonUrls ),
	m_commonApps( commonApps ),
	m_targetEntries( targets ),
	m_targets( new QTreeWidget( this ) ),
	m_groups( new QListWidget( this ) )
{
	setWindowTitle( tr("Block access") );
	resize( 660, 640 );
	auto* layout = new QVBoxLayout( this );
	auto* form = new QFormLayout;
	layout->addLayout( form, 1 );

	auto* targetsContainer = new QWidget( this );
	auto* targetsLayout = new QVBoxLayout( targetsContainer );
	targetsLayout->setContentsMargins( 0, 0, 0, 0 );
	targetsLayout->setSpacing( 4 );

	auto* targetsToolbar = new QHBoxLayout;
	targetsToolbar->setContentsMargins( 0, 0, 0, 0 );
	m_targetSummary = new QLabel( this );
	m_targetSummary->setObjectName( QStringLiteral("blockTargetSummary") );
	m_selectAllTargets = new QPushButton( tr("Select all"), this );
	m_selectAllTargets->setObjectName( QStringLiteral("selectAllTargets") );
	m_selectAllTargets->setAutoDefault( false );
	m_clearTargets = new QPushButton( tr("Clear selection"), this );
	m_clearTargets->setObjectName( QStringLiteral("clearTargets") );
	m_clearTargets->setAutoDefault( false );
	targetsToolbar->addWidget( m_targetSummary );
	targetsToolbar->addStretch();
	targetsToolbar->addWidget( m_selectAllTargets );
	targetsToolbar->addWidget( m_clearTargets );
	targetsLayout->addLayout( targetsToolbar );

	m_targets->setObjectName( QStringLiteral("blockTargets") );
	m_targets->setHeaderHidden( true );
	m_targets->setSelectionMode( QAbstractItemView::NoSelection );
	m_targets->setRootIsDecorated( true );
	m_targets->setUniformRowHeights( true );
	m_targets->setMinimumHeight( 104 );
	m_targets->setMaximumHeight( 160 );
	targetsLayout->addWidget( m_targets );
	form->addRow( tr("Target computers"), targetsContainer );

	QSet<QStringList> rememberedAssignments;
	bool hasNewTarget = false;
	QHash<QString, QTreeWidgetItem*> locationNodes;
	QHash<QString, int> labelTotalCounts;
	QSet<QString> seenKeys;
	for( const auto& entry : m_targetEntries )
	{
		const auto locationName = entry.location.isEmpty() ? tr("Ungrouped") : entry.location;
		const auto locationKey = entry.locationKey.isEmpty() ? locationName : entry.locationKey;
		if( seenKeys.contains( locationKey ) == false )
		{
			seenKeys.insert( locationKey );
			labelTotalCounts[locationName] += 1;
		}
	}

	QHash<QString, int> labelSeenCounts;
	m_targetItems.reserve( m_targetEntries.size() );
	for( int row = 0; row < m_targetEntries.size(); ++row )
	{
		const auto& entry = m_targetEntries.at( row );
		const auto locationName = entry.location.isEmpty() ? tr("Ungrouped") : entry.location;
		const auto locationKey = entry.locationKey.isEmpty() ? locationName : entry.locationKey;
		auto* locationItem = locationNodes.value( locationKey, nullptr );
		if( locationItem == nullptr )
		{
			const int duplicateIndex = ++labelSeenCounts[locationName];
			const auto displayLocation = labelTotalCounts.value( locationName ) > 1
					? QStringLiteral("%1 #%2").arg( locationName ).arg( duplicateIndex )
					: locationName;
			locationItem = new QTreeWidgetItem( m_targets );
			locationItem->setData( 0, Qt::UserRole, -1 );
			locationItem->setData( 0, Qt::UserRole + 1, displayLocation );
			locationItem->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
			locationItem->setCheckState( 0, Qt::Unchecked );
			locationNodes.insert( locationKey, locationItem );
			m_locationItems.append( locationItem );
		}

		auto* item = new QTreeWidgetItem( locationItem );
		item->setData( 0, Qt::UserRole, row );
		item->setText( 0, entry.online ? entry.name : tr("%1 (offline)").arg( entry.name ) );
		item->setFlags( entry.online ? ( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable ) : Qt::ItemIsUserCheckable );
		// Only pre-check explicitly preselected online targets to prevent accidental mass block/unblock.
		const bool checked = entry.online && entry.preselected;
		item->setCheckState( 0, checked ? Qt::Checked : Qt::Unchecked );
		m_targetItems.append( item );

		if( checked )
		{
			const auto assignment = m_settings.assignments.value( entry.id );
			if( AccessBlockGroupSettings::hasAssignment( assignment ) )
			{
				rememberedAssignments.insert( AccessBlockGroupSettings::assignedGroupIds( assignment ) );
			}
			else
			{
				hasNewTarget = true;
			}
		}
	}
	m_targets->expandAll();

	auto* groupsContainer = new QWidget( this );
	auto* groupsLayout = new QVBoxLayout( groupsContainer );
	groupsLayout->setContentsMargins( 0, 0, 0, 0 );
	groupsLayout->setSpacing( 4 );

	auto* groupsToolbar = new QHBoxLayout;
	groupsToolbar->setContentsMargins( 0, 0, 0, 0 );
	m_groupSummary = new QLabel( this );
	m_groupSummary->setObjectName( QStringLiteral("blockGroupSummary") );
	m_selectAllGroups = new QPushButton( tr("Select all"), this );
	m_selectAllGroups->setObjectName( QStringLiteral("selectAllGroups") );
	m_selectAllGroups->setAutoDefault( false );
	m_clearGroups = new QPushButton( tr("Clear selection"), this );
	m_clearGroups->setObjectName( QStringLiteral("clearGroups") );
	m_clearGroups->setAutoDefault( false );
	groupsToolbar->addWidget( m_groupSummary );
	groupsToolbar->addStretch();
	groupsToolbar->addWidget( m_selectAllGroups );
	groupsToolbar->addWidget( m_clearGroups );
	groupsLayout->addLayout( groupsToolbar );

	m_groups->setObjectName( QStringLiteral("blockGroups") );
	m_groups->setSelectionMode( QAbstractItemView::NoSelection );
	m_groups->setMinimumHeight( 76 );
	m_groups->setMaximumHeight( 124 );
	groupsLayout->addWidget( m_groups );
	form->addRow( tr("Block groups"), groupsContainer );

	auto* commonItem = new QListWidgetItem( tr("Common rules (always included)"), m_groups );
	commonItem->setData( Qt::UserRole, QStringLiteral("") );
	commonItem->setFlags( Qt::ItemIsUserCheckable );
	commonItem->setCheckState( Qt::Checked );

	QStringList initialGroupIds;
	if( hasNewTarget == false && rememberedAssignments.size() == 1 )
	{
		initialGroupIds = *rememberedAssignments.constBegin();
	}

	QMap<QString, QString> groupsByName;
	for( auto group = m_settings.groups.constBegin(); group != m_settings.groups.constEnd(); ++group )
	{
		groupsByName.insert( group.value().toObject().value( QStringLiteral("name") ).toString(), group.key() );
	}
	for( auto group = groupsByName.constBegin(); group != groupsByName.constEnd(); ++group )
	{
		auto* item = new QListWidgetItem( group.key(), m_groups );
		item->setData( Qt::UserRole, group.value() );
		item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
		item->setCheckState( initialGroupIds.contains( group.value() ) ? Qt::Checked : Qt::Unchecked );
	}

	m_urlPreview = new QPlainTextEdit( this );
	m_appPreview = new QPlainTextEdit( this );
	m_urlPreview->setReadOnly( true );
	m_appPreview->setReadOnly( true );
	form->addRow( tr("Domains and URL patterns"), m_urlPreview );
	form->addRow( tr("Applications"), m_appPreview );
	m_ruleStatus = new QLabel( this );
	m_ruleStatus->setWordWrap( true );
	form->addRow( m_ruleStatus );

	auto* buttons = new QHBoxLayout;
	m_apply = new QPushButton( tr("Block"), this );
	m_apply->setObjectName( QStringLiteral("applyBlockButton") );
	m_unblock = new QPushButton( tr("Unblock access"), this );
	m_unblock->setObjectName( QStringLiteral("unblockAccessButton") );
	buttons->addStretch();
	buttons->addWidget( m_unblock );
	buttons->addWidget( m_apply );
	layout->addLayout( buttons );
	m_apply->setDefault( true );
	m_unblock->setAutoDefault( false );
	connect( m_apply, &QPushButton::clicked, this, &QDialog::accept );
	connect( m_unblock, &QPushButton::clicked, this, [this] { done( Unblock ); } );

	connect( m_selectAllTargets, &QPushButton::clicked, this, [this] { setAllTargetsChecked( true ); } );
	connect( m_clearTargets, &QPushButton::clicked, this, [this] { setAllTargetsChecked( false ); } );
	connect( m_selectAllGroups, &QPushButton::clicked, this, [this] { setAllGroupsChecked( true ); } );
	connect( m_clearGroups, &QPushButton::clicked, this, [this] { setAllGroupsChecked( false ); } );
	connect( m_targets, &QTreeWidget::itemChanged, this, &AccessBlockApplyDialog::handleTargetItemChanged );
	connect( m_groups, &QListWidget::itemChanged, this, &AccessBlockApplyDialog::updatePreview );
	updatePreview();
}


void AccessBlockApplyDialog::handleTargetItemChanged( QTreeWidgetItem* item, int column )
{
	if( item == nullptr || column != 0 )
	{
		return;
	}
	if( item->data( 0, Qt::UserRole ).toInt() < 0 )
	{
		const bool checkOnlineChildren = item->checkState( 0 ) == Qt::Checked;
		const QSignalBlocker blocker( m_targets );
		for( int childIndex = 0; childIndex < item->childCount(); ++childIndex )
		{
			auto* child = item->child( childIndex );
			const int row = child->data( 0, Qt::UserRole ).toInt();
			const bool online = row >= 0 && row < m_targetEntries.size() && m_targetEntries.at( row ).online;
			child->setCheckState( 0, ( checkOnlineChildren && online ) ? Qt::Checked : Qt::Unchecked );
		}
	}
	updatePreview();
}


void AccessBlockApplyDialog::setTargetState( int row, const QString& name, bool online, const QString& statusText )
{
	if( row < 0 || row >= m_targetEntries.size() )
	{
		return;
	}
	m_targetEntries[row].name = name;
	m_targetEntries[row].online = online;
	m_targetEntries[row].statusText = statusText;
	updatePreview();
}


void AccessBlockApplyDialog::setAllTargetsChecked( bool checked )
{
	{
		const QSignalBlocker blocker( m_targets );
		for( int row = 0; row < m_targetEntries.size() && row < m_targetItems.size(); ++row )
		{
			const bool online = m_targetEntries.at( row ).online;
			m_targetItems.at( row )->setCheckState( 0, ( checked && online ) ? Qt::Checked : Qt::Unchecked );
		}
	}
	updatePreview();
}


void AccessBlockApplyDialog::setAllGroupsChecked( bool checked )
{
	{
		const QSignalBlocker blocker( m_groups );
		for( int row = 1; row < m_groups->count(); ++row )
		{
			m_groups->item( row )->setCheckState( checked ? Qt::Checked : Qt::Unchecked );
		}
	}
	updatePreview();
}


void AccessBlockApplyDialog::updatePreview()
{
	int onlineCount = 0;
	int checkedOnlineCount = 0;
	{
		const QSignalBlocker blocker( m_targets );
		for( int row = 0; row < m_targetEntries.size() && row < m_targetItems.size(); ++row )
		{
			const auto& entry = m_targetEntries.at( row );
			auto* item = m_targetItems.at( row );
			const auto onlineLabel = entry.statusText.isEmpty()
					? entry.name
					: QStringLiteral("%1 — %2").arg( entry.name, entry.statusText );
			item->setText( 0, entry.online ? onlineLabel : tr("%1 (offline)").arg( entry.name ) );
			item->setFlags( entry.online ? ( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable ) : Qt::ItemIsUserCheckable );
			if( entry.online )
			{
				++onlineCount;
				if( item->checkState( 0 ) == Qt::Checked )
				{
					++checkedOnlineCount;
				}
			}
			else if( item->checkState( 0 ) == Qt::Checked )
			{
				item->setCheckState( 0, Qt::Unchecked );
			}
		}

		for( auto* locationItem : std::as_const( m_locationItems ) )
		{
			int groupOnline = 0;
			int groupChecked = 0;
			for( int childIndex = 0; childIndex < locationItem->childCount(); ++childIndex )
			{
				const auto* child = locationItem->child( childIndex );
				const int row = child->data( 0, Qt::UserRole ).toInt();
				if( row >= 0 && row < m_targetEntries.size() && m_targetEntries.at( row ).online )
				{
					++groupOnline;
					if( child->checkState( 0 ) == Qt::Checked )
					{
						++groupChecked;
					}
				}
			}
			const auto locationName = locationItem->data( 0, Qt::UserRole + 1 ).toString();
			if( groupOnline == 0 )
			{
				locationItem->setText( 0, tr("%1 (offline)").arg( locationName ) );
				locationItem->setFlags( Qt::ItemIsUserCheckable );
				locationItem->setCheckState( 0, Qt::Unchecked );
			}
			else
			{
				locationItem->setText( 0, QStringLiteral("%1 (%2/%3)").arg( locationName ).arg( groupChecked ).arg( groupOnline ) );
				locationItem->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
				locationItem->setCheckState( 0, groupChecked == 0 ? Qt::Unchecked
											 : ( groupChecked == groupOnline ? Qt::Checked : Qt::PartiallyChecked ) );
			}
		}
	}

	const int customGroupCount = qMax( 0, m_groups->count() - 1 );
	const int checkedGroupCount = groupIds().size();
	m_groupSummary->setText( checkedGroupCount > 0
			? tr("Common rules + %1 of %2 groups selected").arg( checkedGroupCount ).arg( customGroupCount )
			: tr("Common rules only") );
	m_selectAllGroups->setEnabled( customGroupCount > 0 && checkedGroupCount < customGroupCount );
	m_clearGroups->setEnabled( checkedGroupCount > 0 );

	m_targetSummary->setText( tr("%1 of %2 online computers selected").arg( checkedOnlineCount ).arg( onlineCount ) );
	m_selectAllTargets->setEnabled( onlineCount > 0 && checkedOnlineCount < onlineCount );
	m_clearTargets->setEnabled( checkedOnlineCount > 0 );
	m_apply->setText( checkedOnlineCount > 0 ? tr("Block (%1)").arg( checkedOnlineCount ) : tr("Block") );
	m_unblock->setText( checkedOnlineCount > 0 ? tr("Unblock access (%1)").arg( checkedOnlineCount ) : tr("Unblock access") );
	m_unblock->setEnabled( checkedOnlineCount > 0 );

	QString error;
	const auto effectiveUrls = urls( &error );
	const auto effectiveApps = apps();
	if( error.isEmpty() )
	{
		error = AccessBlockCatalog::limitError( effectiveUrls, effectiveApps );
	}
	m_urlPreview->setPlainText( effectiveUrls.join( QLatin1Char('\n') ) );
	m_appPreview->setPlainText( effectiveApps.join( QLatin1Char('\n') ) );
	m_ruleStatus->setText( error );
	m_ruleStatus->setVisible( error.isEmpty() == false );
	m_apply->setEnabled( error.isEmpty() && checkedOnlineCount > 0 &&
						 ( effectiveUrls.isEmpty() == false || effectiveApps.isEmpty() == false ) );
}


QStringList AccessBlockApplyDialog::groupIds() const
{
	QStringList selected;
	for( int row = 1; row < m_groups->count(); ++row )
	{
		const auto* item = m_groups->item( row );
		if( item->checkState() == Qt::Checked )
		{
			const auto id = item->data( Qt::UserRole ).toString();
			if( id.isEmpty() == false )
			{
				selected.append( id );
			}
		}
	}
	return selected;
}


QString AccessBlockApplyDialog::groupName() const
{
	QStringList names;
	for( int row = 1; row < m_groups->count(); ++row )
	{
		const auto* item = m_groups->item( row );
		if( item->checkState() == Qt::Checked )
		{
			names.append( item->text() );
		}
	}
	if( names.isEmpty() )
	{
		return tr("Common rules only");
	}
	if( names.size() == 1 )
	{
		return names.first();
	}
	return tr("%1 +%2").arg( names.first() ).arg( names.size() - 1 );
}


QStringList AccessBlockApplyDialog::urls( QString* error ) const
{
	const auto selectedGroups = groupIds();
	QStringList manualUrls = m_commonUrls;
	for( const auto& id : selectedGroups )
	{
		const auto group = m_settings.groups.value( id ).toObject();
		manualUrls.append( AccessBlockGroupSettings::rules( group.value( QStringLiteral("urls") ) ) );
	}
	QString localError;
	return AccessBlockCatalog::instance().effectiveUrls(
			manualUrls, m_settings.selectedServices( selectedGroups ), error ? error : &localError );
}


QStringList AccessBlockApplyDialog::apps() const
{
	QStringList combinedApps = m_commonApps;
	for( const auto& id : groupIds() )
	{
		const auto group = m_settings.groups.value( id ).toObject();
		combinedApps.append( AccessBlockGroupSettings::rules( group.value( QStringLiteral("apps") ) ) );
	}
	return AccessBlockGroupSettings::uniqueRules( combinedApps, Qt::CaseInsensitive );
}


QList<int> AccessBlockApplyDialog::checkedTargetRows() const
{
	QList<int> rows;
	for( int row = 0; row < m_targetEntries.size() && row < m_targetItems.size(); ++row )
	{
		if( m_targetEntries.at( row ).online && m_targetItems.at( row )->checkState( 0 ) == Qt::Checked )
		{
			rows.append( row );
		}
	}
	return rows;
}


ComputerControlInterfaceList AccessBlockApplyDialog::targetComputers() const
{
	ComputerControlInterfaceList selected;
	for( const auto row : checkedTargetRows() )
	{
		if( row >= 0 && row < m_computers.size() )
		{
			const auto& computer = m_computers.at( row );
			if( computer && computer->state() == ComputerControlInterface::State::Connected )
			{
				selected.append( computer );
			}
		}
	}
	return selected;
}
