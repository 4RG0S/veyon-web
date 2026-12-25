#pragma once

#include <QDialog>

#include "AccessBlockGroupSettings.h"

class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;

class AccessBlockGroupsDialog : public QDialog
{
	Q_OBJECT
public:
	AccessBlockGroupsDialog( const QJsonObject& settings, const QStringList& legacyUrls,
							 const QStringList& legacyApps, QWidget* parent );

	QJsonObject settings() const;

private:
	void selectGroup( QListWidgetItem* current, QListWidgetItem* previous );
	void storeRules( const QString& groupId );
	void addGroup();
	void renameGroup();
	void removeGroup();
	QString promptForGroupName( const QString& groupId );
	QString selectedGroupId() const;

	AccessBlockGroupSettings m_settings;
	const QStringList m_legacyUrls;
	const QStringList m_legacyApps;
	QListWidget* const m_groups;
	QListWidget* const m_services;
	QPlainTextEdit* const m_urls;
	QPlainTextEdit* const m_apps;
	QPushButton* const m_rename;
	QPushButton* const m_remove;
};
