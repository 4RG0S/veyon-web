#pragma once

#include <QDialog>
#include <QHash>
#include <QHostAddress>

#include "AuthenticationCredentials.h"
#include "ComputerDiscoveryProbe.h"
#include "NetworkObject.h"

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTableWidget;

class ComputerDiscoveryDialog : public QDialog
{
	Q_OBJECT
public:
	ComputerDiscoveryDialog(const NetworkObject& location, const QJsonArray& networkObjects, QWidget* parent);
	~ComputerDiscoveryDialog() override;

	QList<NetworkObject> selectedComputers() const;

private:
	void loadNetworks();
	void loadKeys();
	void loadRegisteredComputers(const QJsonArray& networkObjects);
	void startScan();
	void stopScan();
	void startPendingProbes();
	void probeFinished(quint32 address, ComputerDiscoveryProbe::Result result);
	void addResult(quint32 address);
	void finishHostLookup(quint32 address, int generation, const QString& hostname = {});
	void markRegistered(quint32 address, const QString& location);
	void updateActions();
	void updateSummary();

	QComboBox* m_subnet;
	QComboBox* m_key;
	QPushButton* m_search;
	QPushButton* m_add;
	QTableWidget* m_results;
	QLabel* m_summary;
	QProgressBar* m_progress;
	QList<QPair<QHostAddress, int>> m_localNetworks;
	QHash<quint32, QString> m_registeredAddresses;
	QHash<quint32, int> m_rows;
	QHash<quint32, ComputerDiscoveryProbe*> m_probes;
	AuthenticationCredentials m_credentials;
	QString m_username;
	NetworkObject::Uid m_locationUid;
	quint64 m_nextAddress{0};
	quint64 m_lastAddress{0};
	int m_generation{0};
	int m_port{0};
	int m_pendingRegisteredLookups{0};
	int m_authenticationFailures{0};
	int m_accessUnconfirmed{0};
	bool m_scanning{false};
};
