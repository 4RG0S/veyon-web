// SPDX-License-Identifier: GPL-2.0-or-later
#include "AccessBlockCatalog.h"
#include "AccessBlockGroupSettings.h"
#include "AccessBlockGroupsDialog.h"

#include <QDialogButtonBox>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTest>

class AccessBlockCatalogTest : public QObject
{
	Q_OBJECT
private Q_SLOTS:
	void bundledCatalog()
	{
		const auto& catalog = AccessBlockCatalog::instance();
		QVERIFY2( catalog.error().isEmpty(), qPrintable( catalog.error() ) );
		QVERIFY( catalog.services().size() >= 10 );
		QCOMPARE( catalog.revision().size(), 40 );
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
		const auto broad = catalog.urls( {QStringLiteral("ai-international")}, &error );
		const auto combined = catalog.urls( {QStringLiteral("ai-international"), QStringLiteral("openai"),
				QStringLiteral("claude"), QStringLiteral("gemini"), QStringLiteral("openai")}, &error );
		QCOMPARE( combined, broad );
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
		auto* services = dialog.findChild<QListWidget*>( QStringLiteral("blockServices") );
		QVERIFY( services );
		bool checked = false;
		for( int i = 0; i < services->count(); ++i )
		{
			auto* item = services->item( i );
			if( item->data( Qt::UserRole ).toString() == QStringLiteral("openai") )
			{
				item->setCheckState( Qt::Checked );
				checked = true;
			}
		}
		QVERIFY( checked );
		dialog.findChild<QDialogButtonBox*>()->button( QDialogButtonBox::Save )->click();
		QCOMPARE( dialog.result(), int( QDialog::Accepted ) );
		const AccessBlockGroupSettings saved( dialog.settings() );
		QVERIFY( saved.commonServices().contains( QStringLiteral("openai") ) );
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
		auto* services = dialog.findChild<QListWidget*>( QStringLiteral("blockServices") );
		for( auto* list : dialog.findChildren<QListWidget*>() )
		{
			if( list != services )
			{
				list->setCurrentRow( 1 );
			}
		}
		QStringList checked;
		for( int i = 0; i < services->count(); ++i )
		{
			const auto* item = services->item( i );
			if( item->checkState() == Qt::Checked )
			{
				checked.append( item->data( Qt::UserRole ).toString() );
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
