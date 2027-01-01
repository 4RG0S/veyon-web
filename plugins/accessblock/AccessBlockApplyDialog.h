#pragma once

#include <QDialog>

#include "AccessBlockGroupSettings.h"
#include "ComputerControlInterface.h"

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

class AccessBlockApplyDialog : public QDialog
{
	Q_OBJECT
public:
	enum Result { Unblock = QDialog::Accepted + 1 };

	struct Target
	{
		QString id;
		QString location;
		QString name;
		bool online = false;
		bool preselected = false;
		QString statusText;
		QString locationKey;
	};

	static QString formatBlockStatus( bool connected, bool showStatus,
									  const ComputerControlInterface::AccessBlockStatus& status,
									  const QString& confirmedGroup,
									  const ComputerControlInterface::AccessBlockRequest& request );

	AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
							const QStringList& commonApps, const ComputerControlInterfaceList& computers,
							QWidget* parent, const ComputerControlInterfaceList& preselectedComputers = {} );
	AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
							const QStringList& commonApps, const QList<Target>& targets, QWidget* parent );

	QStringList groupIds() const;
	QString groupName() const;
	QStringList urls( QString* error = nullptr ) const;
	QStringList apps() const;
	QList<int> checkedTargetRows() const;
	ComputerControlInterfaceList targetComputers() const;
	void setTargetState( int row, const QString& name, bool online, const QString& statusText = {} );

private:
	void handleTargetItemChanged( QTreeWidgetItem* item, int column );
	void updatePreview();
	void setAllTargetsChecked( bool checked );
	void setAllGroupsChecked( bool checked );

	const AccessBlockGroupSettings& m_settings;
	const QStringList m_commonUrls;
	const QStringList m_commonApps;
	ComputerControlInterfaceList m_computers;
	QList<Target> m_targetEntries;
	QTreeWidget* const m_targets;
	QList<QTreeWidgetItem*> m_targetItems;
	QList<QTreeWidgetItem*> m_locationItems;
	QListWidget* const m_groups;
	QLabel* m_targetSummary = nullptr;
	QPushButton* m_selectAllTargets = nullptr;
	QPushButton* m_clearTargets = nullptr;
	QLabel* m_groupSummary = nullptr;
	QPushButton* m_selectAllGroups = nullptr;
	QPushButton* m_clearGroups = nullptr;
	QPlainTextEdit* m_urlPreview = nullptr;
	QPlainTextEdit* m_appPreview = nullptr;
	QLabel* m_ruleStatus = nullptr;
	QPushButton* m_apply = nullptr;
	QPushButton* m_unblock = nullptr;
};
