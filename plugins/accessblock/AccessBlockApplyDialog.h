#pragma once

#include <QDialog>

#include "AccessBlockGroupSettings.h"
#include "ComputerControlInterface.h"

class QComboBox;

class AccessBlockApplyDialog : public QDialog
{
	Q_OBJECT
public:
	enum Result { Unblock = QDialog::Accepted + 1 };

	AccessBlockApplyDialog( const AccessBlockGroupSettings& settings, const QStringList& commonUrls,
							const QStringList& commonApps, const ComputerControlInterfaceList& computers, QWidget* parent );

	QString groupId() const;
	QString groupName() const;
	QStringList urls( QString* error = nullptr ) const;
	QStringList apps() const;

private:
	const AccessBlockGroupSettings& m_settings;
	const QStringList m_commonUrls;
	const QStringList m_commonApps;
	QComboBox* const m_group;
};
