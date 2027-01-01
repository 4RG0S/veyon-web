// SPDX-License-Identifier: GPL-2.0-or-later
#include "AccessBlockCatalog.h"
#include "AccessBlockGroupSettings.h"
#include "AccessBlockGroupsDialog.h"

#include <QDialogButtonBox>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTest>
#include <QTreeWidget>

class AccessBlockCatalogTest : public QObject
{
	Q_OBJECT
private Q_SLOTS:
	void bundledCatalog()
	{
		const auto& catalog = AccessBlockCatalog::instance();
		QVERIFY2( catalog.error().isEmpty(), qPrintable( catalog.error() ) );
		QCOMPARE( catalog.services().size(), 10 );
		QCOMPARE( catalog.revision().size(), 40 );

		// Selecting every bundled service fits within the 1,000 URL rule budget.
		QStringList allIds;
		for( const auto& value : catalog.services() )
		{
			allIds.append( value.toObject().value( QStringLiteral("id") ).toString() );
		}
		QString error;
		const auto allUrls = catalog.urls( allIds, &error );
		QVERIFY2( error.isEmpty(), qPrintable( error ) );
		QVERIFY2( allUrls.size() <= AccessBlockCatalog::MaximumUrls,
				  qPrintable( QStringLiteral("All services produced %1 rules").arg( allUrls.size() ) ) );
	}

	void countryDomainsAndExactHosts()
	{
		QString error;
		const auto& catalog = AccessBlockCatalog::instance();
		const auto google = catalog.urls( {QStringLiteral("google-search")}, &error );
		QVERIFY( error.isEmpty() );
		QVERIFY( google.contains( QStringLiteral("https://google.co.kr") ) );
		QVERIFY( google.contains( QStringLiteral("http://google.com") ) );
		QVERIFY( !google.contains( QStringLiteral("https://co.kr") ) );
		const auto openai = catalog.urls( {QStringLiteral("openai")}, &error );
		QVERIFY( openai.contains( QStringLiteral("https://chatgpt.com") ) );
		QVERIFY( openai.contains( QStringLiteral("https://.openaiapi-site.azureedge.net") ) );
		QVERIFY( !openai.contains( QStringLiteral("https://openaiapi-site.azureedge.net") ) );
	}

	void overlappingServiceSelections()
	{
		QString error;
		const auto& catalog = AccessBlockCatalog::instance();
		const auto single = catalog.urls( {QStringLiteral("openai"), QStringLiteral("claude")}, &error );
		const auto duplicated = catalog.urls( {QStringLiteral("openai"), QStringLiteral("claude"), QStringLiteral("openai")}, &error );
		QVERIFY( error.isEmpty() );
		QCOMPARE( duplicated, single );
		const auto google = catalog.urls( {QStringLiteral("google-search"), QStringLiteral("gemini")}, &error );
		QVERIFY( !google.contains( QStringLiteral("https://gemini.google.com") ) );
		QVERIFY( google.contains( QStringLiteral("https://google.com") ) );
	}

	void directServiceEndpoints()
	{
		QString error;
		const auto& catalog = AccessBlockCatalog::instance();
		const auto google = catalog.urls( {QStringLiteral("google-search")}, &error );
		for( const auto& domain : {"google.com", "google.co.kr", "google.co.jp", "google.co.uk"} )
		{
			QVERIFY( google.contains( QStringLiteral("https://") + QString::fromLatin1( domain ) ) );
		}
		const auto claude = catalog.urls( {QStringLiteral("claude")}, &error );
		QVERIFY( claude.contains( QStringLiteral("https://claude.ai") ) );
		QVERIFY( claude.contains( QStringLiteral("https://claude.com") ) );
		QVERIFY( claude.contains( QStringLiteral("https://anthropic.com") ) );
		const auto openai = catalog.urls( {QStringLiteral("openai")}, &error );
		QVERIFY( openai.contains( QStringLiteral("https://openai.com") ) );
		QVERIFY( openai.contains( QStringLiteral("https://chatgpt.com") ) );
		QVERIFY( error.isEmpty() );
	}

	void manualRulesAndUnknownIds()
	{
		QString error;
		const auto& catalog = AccessBlockCatalog::instance();
		const QStringList manual{QStringLiteral("8.8.8.8"), QStringLiteral("https://chatgpt.com"), QStringLiteral("example.org")};
		const auto urls = catalog.effectiveUrls( manual, {QStringLiteral("openai")}, &error );
		QVERIFY( error.isEmpty() );
		QCOMPARE( urls.count( QStringLiteral("https://chatgpt.com") ), 1 );
		QVERIFY( urls.contains( QStringLiteral("8.8.8.8") ) );
		QCOMPARE( catalog.effectiveUrls( manual, {}, &error ), manual );
		QVERIFY( catalog.effectiveUrls( manual, {QStringLiteral("openai"), QStringLiteral("missing")}, &error ).isEmpty() );
		QVERIFY( error.contains( QStringLiteral("missing") ) );
	}

	void retiredServicesMigrateWithoutBlockingExistingGroups()
	{
		QString error;
		const auto& catalog = AccessBlockCatalog::instance();
		// Common rule had retired "duckduckgo", group has "openai" -> still succeeds cleanly.
		const auto combined = catalog.urls( {QStringLiteral("duckduckgo"), QStringLiteral("openai")}, &error );
		QVERIFY2( error.isEmpty(), qPrintable( error ) );
		QCOMPARE( combined, catalog.urls( {QStringLiteral("openai")}, &error ) );
		// Retired broad AI bundles expand to the retained individual AI services.
		const auto aiIntl = catalog.urls( {QStringLiteral("ai-international")}, &error );
		QVERIFY2( error.isEmpty(), qPrintable( error ) );
		QVERIFY( aiIntl.contains( QStringLiteral("https://chatgpt.com") ) );
		QVERIFY( aiIntl.contains( QStringLiteral("https://claude.ai") ) );
		const auto aiCn = catalog.urls( {QStringLiteral("ai-cn")}, &error );
		QVERIFY2( error.isEmpty(), qPrintable( error ) );
		QCOMPARE( aiCn, catalog.urls( {QStringLiteral("deepseek")}, &error ) );
		// Dialog cleans up retired IDs without displaying them as unavailable services.
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("duckduckgo"), QStringLiteral("ai-cn")} );
		AccessBlockGroupsDialog dialog( settings.toJson(), {}, {}, nullptr );
		dialog.findChild<QDialogButtonBox*>()->button( QDialogButtonBox::Save )->click();
		const AccessBlockGroupSettings saved( dialog.settings() );
		QCOMPARE( saved.commonServices(), QStringList{QStringLiteral("deepseek")} );
	}

	void limits()
	{
		QStringList rules;
		for( int i = 0; i < 1000; ++i )
		{
			rules.append( QStringLiteral("https://host%1.example.com").arg( i ) );
		}
		QVERIFY( AccessBlockCatalog::limitError( rules, {} ).isEmpty() );
		rules.append( QStringLiteral("https://overflow.example.com") );
		QVERIFY( !AccessBlockCatalog::limitError( rules, {} ).isEmpty() );
		while( rules.size() < 1024 )
		{
			rules.append( QString::number( rules.size() ) );
		}
		QVERIFY( AccessBlockCatalog::limitError( {}, rules ).isEmpty() );
		rules.append( QStringLiteral("overflow.exe") );
		QVERIFY( !AccessBlockCatalog::limitError( {}, rules ).isEmpty() );
	}

	void nullErrorPointers()
	{
		const auto& catalog = AccessBlockCatalog::instance();
		QVERIFY( !catalog.urls( {QStringLiteral("openai")}, nullptr ).isEmpty() );
		QVERIFY( catalog.urls( {QStringLiteral("missing")}, nullptr ).isEmpty() );
		const QStringList manual{QStringLiteral("example.com")};
		QCOMPARE( catalog.effectiveUrls( manual, {}, nullptr ), manual );
		QVERIFY( catalog.effectiveUrls( manual, {QStringLiteral("missing")}, nullptr ).isEmpty() );
	}

	void legacySettingsAndServicePersistence()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		const QStringList legacy{QStringLiteral("example.com")};
		QCOMPARE( settings.commonUrls( legacy ), legacy );
		QVERIFY( settings.commonServices().isEmpty() );
		settings.setCommonServices( {QStringLiteral("openai")} );
		settings.setCommonRules( {}, {} );
		AccessBlockGroupSettings saved( settings.toJson() );
		QVERIFY( saved.commonUrls( legacy ).isEmpty() );
		QCOMPARE( saved.commonServices(), QStringList{QStringLiteral("openai")} );
	}

	void dialogSavesSelectionAndPreservesUnknownIds()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("future-service")} );
		const QStringList legacy{QStringLiteral("example.com")};
		AccessBlockGroupsDialog dialog( settings.toJson(), legacy, {}, nullptr );
		auto* services = dialog.findChild<QTreeWidget*>( QStringLiteral("blockServices") );
		QVERIFY( services );
		bool checked = false;
		for( int c = 0; c < services->topLevelItemCount(); ++c )
		{
			auto* category = services->topLevelItem( c );
			for( int i = 0; i < category->childCount(); ++i )
			{
				auto* item = category->child( i );
				if( item->data( 0, Qt::UserRole ).toString() == QStringLiteral("openai") )
				{
					item->setCheckState( 0, Qt::Checked );
					QCOMPARE( category->checkState( 0 ), Qt::PartiallyChecked );
					checked = true;
				}
			}
		}
		QVERIFY( checked );
		// Checking Search and portals category toggles all its children at once.
		auto* searchCategory = services->topLevelItem( 0 );
		searchCategory->setCheckState( 0, Qt::Checked );
		QCOMPARE( searchCategory->childCount(), 3 );
		for( int i = 0; i < searchCategory->childCount(); ++i )
		{
			QCOMPARE( searchCategory->child( i )->checkState( 0 ), Qt::Checked );
		}
		dialog.findChild<QDialogButtonBox*>()->button( QDialogButtonBox::Save )->click();
		QCOMPARE( dialog.result(), int( QDialog::Accepted ) );
		const AccessBlockGroupSettings saved( dialog.settings() );
		QVERIFY( saved.commonServices().contains( QStringLiteral("openai") ) );
		QVERIFY( saved.commonServices().contains( QStringLiteral("google-search") ) );
		QVERIFY( saved.commonServices().contains( QStringLiteral("naver") ) );
		QVERIFY( saved.commonServices().contains( QStringLiteral("bing") ) );
		QVERIFY( saved.commonServices().contains( QStringLiteral("future-service") ) );
		QCOMPARE( saved.commonUrls( legacy ), legacy );
	}

	void dialogSwitchesGroupWithoutLeakingSelection()
	{
		AccessBlockGroupSettings settings( QJsonObject{} );
		settings.setCommonServices( {QStringLiteral("google-search")} );
		settings.groups.insert( QStringLiteral("group1"), QJsonObject{
			{QStringLiteral("name"), QStringLiteral("Group 1")},
			{QStringLiteral("services"), QJsonArray{QStringLiteral("claude")}}} );
		AccessBlockGroupsDialog dialog( settings.toJson(), {}, {}, nullptr );
		auto* services = dialog.findChild<QTreeWidget*>( QStringLiteral("blockServices") );
		auto* groupsList = dialog.findChild<QListWidget*>();
		QVERIFY( services && groupsList );
		groupsList->setCurrentRow( 1 );
		QStringList checked;
		for( int c = 0; c < services->topLevelItemCount(); ++c )
		{
			const auto* category = services->topLevelItem( c );
			for( int i = 0; i < category->childCount(); ++i )
			{
				const auto* item = category->child( i );
				if( item->checkState( 0 ) == Qt::Checked )
				{
					checked.append( item->data( 0, Qt::UserRole ).toString() );
				}
			}
		}
		QCOMPARE( checked, QStringList{QStringLiteral("claude")} );
		dialog.findChild<QDialogButtonBox*>()->button( QDialogButtonBox::Save )->click();
		const AccessBlockGroupSettings saved( dialog.settings() );
		QCOMPARE( saved.selectedServices( QStringLiteral("group1") ),
				(QStringList{QStringLiteral("google-search"), QStringLiteral("claude")}) );
	}
};

QTEST_MAIN( AccessBlockCatalogTest )
#include "AccessBlockCatalogTest.moc"
