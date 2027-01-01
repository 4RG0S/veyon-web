// SPDX-License-Identifier: GPL-2.0-or-later
#include "AccessBlockApplyDialog.h"
#include "AccessBlockCatalog.h"
#include "AccessBlockGroupSettings.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTest>
#include <QTreeWidget>
#include <QUuid>

class AccessBlockApplyDialogTest : public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void noPreselectionStartsUncheckedAndTogglesPerLocation()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("openai")} );
		const QList<AccessBlockApplyDialog::Target> entries{
			{QStringLiteral("id-1"), QStringLiteral("Lab A"), QStringLiteral("PC-01"), true, false},
			{QStringLiteral("id-2"), QStringLiteral("Lab A"), QStringLiteral("PC-02"), true, false},
			{QStringLiteral("id-3"), QStringLiteral("Lab A"), QStringLiteral("PC-03"), false, false},
			{QStringLiteral("id-4"), QStringLiteral("Lab B"), QStringLiteral("PC-04"), true, false},
		};

		AccessBlockApplyDialog dialog( settings, {}, {}, entries, nullptr );
		auto* tree = dialog.findChild<QTreeWidget*>( QStringLiteral("blockTargets") );
		auto* summary = dialog.findChild<QLabel*>( QStringLiteral("blockTargetSummary") );
		auto* selectAll = dialog.findChild<QPushButton*>( QStringLiteral("selectAllTargets") );
		auto* clearBtn = dialog.findChild<QPushButton*>( QStringLiteral("clearTargets") );
		auto* applyBtn = dialog.findChild<QPushButton*>( QStringLiteral("applyBlockButton") );
		auto* unblockBtn = dialog.findChild<QPushButton*>( QStringLiteral("unblockAccessButton") );

		QVERIFY( tree && summary && selectAll && clearBtn && applyBtn && unblockBtn );
		QCOMPARE( tree->topLevelItemCount(), 2 );

		auto* labA = tree->topLevelItem( 0 );
		auto* labB = tree->topLevelItem( 1 );
		QCOMPARE( labA->childCount(), 3 );
		QCOMPARE( labB->childCount(), 1 );

		// Without preselection, 0 computers are checked so accidental mass block/unblock cannot happen.
		QVERIFY( dialog.checkedTargetRows().isEmpty() );
		QCOMPARE( labA->text( 0 ), QStringLiteral("Lab A (0/2)") );
		QCOMPARE( labA->checkState( 0 ), Qt::Unchecked );
		QCOMPARE( labB->text( 0 ), QStringLiteral("Lab B (0/1)") );
		QCOMPARE( labB->checkState( 0 ), Qt::Unchecked );
		QVERIFY( labA->child( 2 )->text( 0 ).contains( QStringLiteral("(offline)") ) );
		QVERIFY( !( labA->child( 2 )->flags() & Qt::ItemIsEnabled ) );
		QCOMPARE( summary->text(), QStringLiteral("0 of 3 online computers selected") );
		QVERIFY( selectAll->isEnabled() );
		QVERIFY( !clearBtn->isEnabled() );
		QVERIFY( !applyBtn->isEnabled() );
		QVERIFY( !unblockBtn->isEnabled() );
		QCOMPARE( applyBtn->text(), QStringLiteral("Block") );
		QCOMPARE( unblockBtn->text(), QStringLiteral("Unblock access") );

		// Checking Lab A parent checks only Lab A's online children, leaving offline child and Lab B unchecked.
		labA->setCheckState( 0, Qt::Checked );
		QCOMPARE( labA->text( 0 ), QStringLiteral("Lab A (2/2)") );
		QCOMPARE( labA->checkState( 0 ), Qt::Checked );
		QCOMPARE( labA->child( 0 )->checkState( 0 ), Qt::Checked );
		QCOMPARE( labA->child( 1 )->checkState( 0 ), Qt::Checked );
		QCOMPARE( labA->child( 2 )->checkState( 0 ), Qt::Unchecked );
		QCOMPARE( labB->checkState( 0 ), Qt::Unchecked );
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{0, 1}) );
		QCOMPARE( applyBtn->text(), QStringLiteral("Block (2)") );
		QCOMPARE( unblockBtn->text(), QStringLiteral("Unblock access (2)") );

		// Unchecking one child in Lab A sets Lab A to PartiallyChecked (1/2).
		labA->child( 1 )->setCheckState( 0, Qt::Unchecked );
		QCOMPARE( labA->checkState( 0 ), Qt::PartiallyChecked );
		QCOMPARE( labA->text( 0 ), QStringLiteral("Lab A (1/2)") );
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{0}) );

		// Select all & Clear selection work across all locations.
		selectAll->click();
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{0, 1, 3}) );
		QCOMPARE( labA->checkState( 0 ), Qt::Checked );
		QCOMPARE( labB->checkState( 0 ), Qt::Checked );
		QCOMPARE( applyBtn->text(), QStringLiteral("Block (3)") );

		clearBtn->click();
		QVERIFY( dialog.checkedTargetRows().isEmpty() );
		QCOMPARE( labA->checkState( 0 ), Qt::Unchecked );
		QCOMPARE( labB->checkState( 0 ), Qt::Unchecked );
		QVERIFY( !applyBtn->isEnabled() );
		QVERIFY( !unblockBtn->isEnabled() );
	}

	void duplicateLocationNamesStaySeparateByLocationKey()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("openai")} );
		const QList<AccessBlockApplyDialog::Target> entries{
			{QStringLiteral("id-1"), QStringLiteral("Room 1"), QStringLiteral("A-PC-01"), true, false, {}, QStringLiteral("loc-uid-a")},
			{QStringLiteral("id-2"), QStringLiteral("Room 1"), QStringLiteral("A-PC-02"), true, false, {}, QStringLiteral("loc-uid-a")},
			{QStringLiteral("id-3"), QStringLiteral("Room 1"), QStringLiteral("B-PC-01"), true, false, {}, QStringLiteral("loc-uid-b")},
		};

		AccessBlockApplyDialog dialog( settings, {}, {}, entries, nullptr );
		auto* tree = dialog.findChild<QTreeWidget*>( QStringLiteral("blockTargets") );
		QVERIFY( tree );
		QCOMPARE( tree->topLevelItemCount(), 2 );

		auto* roomA = tree->topLevelItem( 0 );
		auto* roomB = tree->topLevelItem( 1 );
		QCOMPARE( roomA->childCount(), 2 );
		QCOMPARE( roomB->childCount(), 1 );
		QCOMPARE( roomA->text( 0 ), QStringLiteral("Room 1 #1 (0/2)") );
		QCOMPARE( roomB->text( 0 ), QStringLiteral("Room 1 #2 (0/1)") );

		// Checking Room 1 #1 selects ONLY building A's PCs, never building B's PC.
		roomA->setCheckState( 0, Qt::Checked );
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{0, 1}) );
		QCOMPARE( roomB->checkState( 0 ), Qt::Unchecked );
		QCOMPARE( roomB->child( 0 )->checkState( 0 ), Qt::Unchecked );
	}

	void unblockFailureAndPendingNeverShowNotBlocked()
	{
		using Status = ComputerControlInterface::AccessBlockStatus;
		using Request = ComputerControlInterface::AccessBlockRequest;
		using Delivery = Request::Delivery;

		Status activeStatus;
		activeStatus.revision = QUuid::createUuid();
		activeStatus.active = true;
		activeStatus.appTerminationConfirmed = true;
		activeStatus.browserEnforcementUnconfirmed = false;

		Status inactiveStatus;
		inactiveStatus.revision = QUuid::createUuid();
		inactiveStatus.active = false;
		inactiveStatus.browserEnforcementUnconfirmed = false;

		// Unblock rejected while PC is still blocked -> must NOT say "Not blocked".
		Request failedUnblock{QString(), {}, {}, QDateTime::currentDateTime(), Delivery::Rejected};
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, activeStatus, QStringLiteral("Exam"), failedUnblock ),
				  QStringLiteral("Exam (unblock failed)") );
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, activeStatus, QString(), failedUnblock ),
				  QStringLiteral("Blocked (unblock failed)") );
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, Status{}, QString(), failedUnblock ),
				  QStringLiteral("Unblock failed") );

		// Unblock pending/unconfirmed while PC is still blocked.
		Request pendingUnblock{QString(), {}, {}, QDateTime::currentDateTime(), Delivery::Sent};
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, activeStatus, QStringLiteral("Exam"), pendingUnblock ),
				  QStringLiteral("Exam (unblock unconfirmed)") );
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, Status{}, QString(), pendingUnblock ),
				  QStringLiteral("Unblock unconfirmed") );

		// Apply rejected while previous block remains active -> preserves previous active group + failure info.
		Request failedApply{QStringLiteral("NewGroup"), {QStringLiteral("example.com")}, {}, QDateTime::currentDateTime(), Delivery::Rejected};
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, activeStatus, QStringLiteral("Exam"), failedApply ),
				  QStringLiteral("Exam (apply failed)") );
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, inactiveStatus, QString(), failedApply ),
				  QStringLiteral("NewGroup (failed)") );

		// Confirmed unblock -> shows "Not blocked".
		Request confirmedUnblock{QString(), {}, {}, QDateTime::currentDateTime(), Delivery::Confirmed};
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, true, inactiveStatus, QString(), confirmedUnblock ),
				  QStringLiteral("Not blocked") );
		QCOMPARE( AccessBlockApplyDialog::formatBlockStatus( true, false, inactiveStatus, QString(), confirmedUnblock ),
				  QStringLiteral("Not blocked") );
	}

	void multiGroupChecklistMergingAndRememberedAssignments()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.groups.insert( QStringLiteral("ai"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("01 AI")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("openai")}},
			{QStringLiteral("urls"), QJsonArray{QStringLiteral("example.org")}},
			{QStringLiteral("apps"), QJsonArray{QStringLiteral("discord.exe")}}
		} );
		settings.groups.insert( QStringLiteral("search"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("02 Search")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("claude")}},
			{QStringLiteral("urls"), QJsonArray{QStringLiteral("example.org"), QStringLiteral("search.test")}},
			{QStringLiteral("apps"), QJsonArray{QStringLiteral("DISCORD.EXE"), QStringLiteral("kakao.exe")}}
		} );
		settings.assignments.insert( QStringLiteral("id-1"),
									 AccessBlockGroupSettings::assignmentValue( {QStringLiteral("ai"), QStringLiteral("search")} ) );
		settings.assignments.insert( QStringLiteral("id-2"), QStringLiteral("ai") );

		const QList<AccessBlockApplyDialog::Target> entries{
			{QStringLiteral("id-1"), QStringLiteral("Lab A"), QStringLiteral("PC-01"), true, true, QStringLiteral("01 AI +1")},
			{QStringLiteral("id-2"), QStringLiteral("Lab A"), QStringLiteral("PC-02"), true, false, QStringLiteral("Not blocked")},
		};

		AccessBlockApplyDialog dialog( settings, {QStringLiteral("common.test")}, {QStringLiteral("common.exe")}, entries, nullptr );
		auto* tree = dialog.findChild<QTreeWidget*>( QStringLiteral("blockTargets") );
		auto* groups = dialog.findChild<QListWidget*>( QStringLiteral("blockGroups") );
		auto* groupSummary = dialog.findChild<QLabel*>( QStringLiteral("blockGroupSummary") );
		auto* selectAllGroups = dialog.findChild<QPushButton*>( QStringLiteral("selectAllGroups") );
		auto* clearGroups = dialog.findChild<QPushButton*>( QStringLiteral("clearGroups") );
		auto* applyBtn = dialog.findChild<QPushButton*>( QStringLiteral("applyBlockButton") );

		QVERIFY( tree && groups && groupSummary && selectAllGroups && clearGroups && applyBtn );
		QCOMPARE( tree->topLevelItem( 0 )->child( 0 )->text( 0 ), QStringLiteral("PC-01 — 01 AI +1") );
		QCOMPARE( tree->topLevelItem( 0 )->child( 1 )->text( 0 ), QStringLiteral("PC-02 — Not blocked") );
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{0}) );
		QCOMPARE( dialog.groupIds(), (QStringList{QStringLiteral("ai"), QStringLiteral("search")}) );
		QCOMPARE( dialog.groupName(), QStringLiteral("01 AI +1") );
		QCOMPARE( groupSummary->text(), QStringLiteral("Common rules + 2 of 2 groups selected") );

		QString error;
		const auto combinedUrls = dialog.urls( &error );
		QVERIFY( error.isEmpty() );
		QVERIFY( combinedUrls.contains( QStringLiteral("common.test") ) );
		QVERIFY( combinedUrls.contains( QStringLiteral("https://chatgpt.com") ) );
		QVERIFY( combinedUrls.contains( QStringLiteral("https://claude.ai") ) );
		QCOMPARE( combinedUrls.count( QStringLiteral("example.org") ), 1 );
		QVERIFY( combinedUrls.contains( QStringLiteral("search.test") ) );
		QCOMPARE( dialog.apps(), (QStringList{QStringLiteral("common.exe"), QStringLiteral("discord.exe"), QStringLiteral("kakao.exe")}) );

		clearGroups->click();
		QVERIFY( dialog.groupIds().isEmpty() );
		QCOMPARE( dialog.groupName(), QStringLiteral("Common rules only") );
		QVERIFY( selectAllGroups->isEnabled() );
		QVERIFY( !clearGroups->isEnabled() );
		QVERIFY( applyBtn->isEnabled() );

		const QList<AccessBlockApplyDialog::Target> legacyEntries{
			{QStringLiteral("id-2"), QString(), QStringLiteral("PC-02"), true, true},
		};
		AccessBlockApplyDialog legacyDialog( settings, {}, {}, legacyEntries, nullptr );
		QCOMPARE( legacyDialog.groupIds(), QStringList{QStringLiteral("ai")} );
		QCOMPARE( legacyDialog.groupName(), QStringLiteral("01 AI") );
	}

	void liveStateTransitionsUpdateLocationAndChildNodes()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("openai")} );
		const QList<AccessBlockApplyDialog::Target> entries{
			{QStringLiteral("id-1"), QStringLiteral("Lab A"), QStringLiteral("PC-01"), true, true},
			{QStringLiteral("id-2"), QStringLiteral("Lab B"), QStringLiteral("PC-02"), false, false},
		};

		AccessBlockApplyDialog dialog( settings, {}, {}, entries, nullptr );
		auto* tree = dialog.findChild<QTreeWidget*>( QStringLiteral("blockTargets") );
		auto* summary = dialog.findChild<QLabel*>( QStringLiteral("blockTargetSummary") );
		auto* applyBtn = dialog.findChild<QPushButton*>( QStringLiteral("applyBlockButton") );

		auto* labA = tree->topLevelItem( 0 );
		auto* labB = tree->topLevelItem( 1 );
		QCOMPARE( labA->checkState( 0 ), Qt::Checked );
		QVERIFY( !( labB->flags() & Qt::ItemIsEnabled ) );
		QVERIFY( labB->text( 0 ).contains( QStringLiteral("(offline)") ) );

		// Lab A's only PC goes offline -> Lab A parent becomes disabled & unchecked.
		dialog.setTargetState( 0, QStringLiteral("PC-01"), false );
		QVERIFY( dialog.checkedTargetRows().isEmpty() );
		QVERIFY( !( labA->flags() & Qt::ItemIsEnabled ) );
		QCOMPARE( labA->checkState( 0 ), Qt::Unchecked );
		QVERIFY( !applyBtn->isEnabled() );
		QCOMPARE( summary->text(), QStringLiteral("0 of 0 online computers selected") );

		// Lab B's PC comes online -> Lab B parent becomes enabled (0/1), checking Lab B checks PC-02.
		dialog.setTargetState( 1, QStringLiteral("PC-02"), true, QStringLiteral("Exam") );
		QVERIFY( labB->flags() & Qt::ItemIsEnabled );
		QCOMPARE( labB->text( 0 ), QStringLiteral("Lab B (0/1)") );
		QCOMPARE( labB->child( 0 )->text( 0 ), QStringLiteral("PC-02 — Exam") );
		labB->setCheckState( 0, Qt::Checked );
		QCOMPARE( dialog.checkedTargetRows(), (QList<int>{1}) );
		QVERIFY( applyBtn->isEnabled() );
		QCOMPARE( applyBtn->text(), QStringLiteral("Block (1)") );
	}

	void combinedGroupsOverflowAndUnknownService()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.groups.insert( QStringLiteral("g1"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("01 Search")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("google-search"), QStringLiteral("naver"), QStringLiteral("bing")}}
		} );
		settings.groups.insert( QStringLiteral("g2"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("02 AI")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("gemini"), QStringLiteral("openai"), QStringLiteral("claude")}}
		} );
		QJsonArray overflowUrls;
		for( int i = 0; i < 400; ++i )
		{
			overflowUrls.append( QStringLiteral("https://extra%1.example.com").arg( i ) );
		}
		settings.groups.insert( QStringLiteral("g3"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("03 Extra")},
			{QStringLiteral("urls"), overflowUrls}
		} );
		settings.groups.insert( QStringLiteral("g4"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("04 Unknown")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("missing-service")}}
		} );

		const QList<AccessBlockApplyDialog::Target> entries{
			{QStringLiteral("id-1"), QStringLiteral("Lab A"), QStringLiteral("PC-01"), true, true},
		};
		AccessBlockApplyDialog dialog( settings, {}, {}, entries, nullptr );
		auto* groups = dialog.findChild<QListWidget*>( QStringLiteral("blockGroups") );
		auto* applyBtn = dialog.findChild<QPushButton*>( QStringLiteral("applyBlockButton") );
		auto* unblockBtn = dialog.findChild<QPushButton*>( QStringLiteral("unblockAccessButton") );
		QVERIFY( groups && applyBtn && unblockBtn );

		QVERIFY( !applyBtn->isEnabled() );
		QVERIFY( unblockBtn->isEnabled() );

		groups->item( 1 )->setCheckState( Qt::Checked );
		groups->item( 2 )->setCheckState( Qt::Checked );
		QVERIFY( applyBtn->isEnabled() );

		groups->item( 3 )->setCheckState( Qt::Checked );
		QVERIFY( !applyBtn->isEnabled() );
		QVERIFY( unblockBtn->isEnabled() );

		groups->item( 3 )->setCheckState( Qt::Unchecked );
		QVERIFY( applyBtn->isEnabled() );

		groups->item( 4 )->setCheckState( Qt::Checked );
		QVERIFY( !applyBtn->isEnabled() );
	}
};

QTEST_MAIN( AccessBlockApplyDialogTest )
#include "AccessBlockApplyDialogTest.moc"
