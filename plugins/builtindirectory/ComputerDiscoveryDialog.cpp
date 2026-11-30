#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "ComputerDiscoveryDialog.h"
#include "Filesystem.h"
#include "HostAddress.h"
#include "PlatformUserFunctions.h"
#include "VeyonConfiguration.h"

namespace
{
constexpr int MinimumSearchPrefix = 16;
constexpr int MaximumConcurrentProbes = 24;
constexpr int HostLookupTimeout = 3000;
constexpr int AddressRole = Qt::UserRole;
constexpr int EndpointRole = Qt::UserRole + 1;
}

ComputerDiscoveryDialog::ComputerDiscoveryDialog(const NetworkObject& location, const QJsonArray& networkObjects,
												 QWidget* parent) :
	QDialog(parent),
	m_subnet(new QComboBox(this)),
	m_key(new QComboBox(this)),
	m_search(new QPushButton(tr("Search"), this)),
	m_add(new QPushButton(tr("Add selected computers"), this)),
	m_results(new QTableWidget(0, 3, this)),
	m_summary(new QLabel(this)),
	m_progress(new QProgressBar(this)),
	m_username(VeyonCore::platform().userFunctions().queryCurrentUserProperty(PlatformUserFunctions::UserProperty::LoginName)),
	m_locationUid(location.uid()),
	m_port(VeyonCore::config().veyonServerPort())
{
	setWindowTitle(tr("Find computers"));
	resize(650, 440);

	auto* layout = new QVBoxLayout(this);
	auto* form = new QFormLayout;
	auto* locationLabel = new QLabel(location.name(), this);
	locationLabel->setTextFormat(Qt::PlainText);
	form->addRow(tr("Location"), locationLabel);
	m_subnet->setEditable(true);
	auto* searchRow = new QHBoxLayout;
	searchRow->addWidget(m_subnet, 1);
	searchRow->addWidget(m_search);
	form->addRow(tr("IPv4 subnet"), searchRow);
	form->addRow(tr("Authentication key"), m_key);
	layout->addLayout(form);

	m_results->setHorizontalHeaderLabels({tr("Computer"), tr("IP address"), tr("Status")});
	m_results->verticalHeader()->hide();
	m_results->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_results->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_results->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_results->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_results->setSelectionMode(QAbstractItemView::NoSelection);
	layout->addWidget(m_results, 1);

	m_progress->hide();
	layout->addWidget(m_progress);
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	buttons->addButton(m_add, QDialogButtonBox::AcceptRole);
	layout->addWidget(buttons);
	m_search->setAutoDefault(false);
	m_add->setAutoDefault(false);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_add, &QPushButton::clicked, this, &QDialog::accept);
	connect(m_search, &QPushButton::clicked, this, [this] {
		if (m_scanning)
		{
			stopScan();
			m_summary->setText(tr("Search stopped. %1").arg(m_summary->text()));
		}
		else
		{
			startScan();
		}
	});
	connect(m_results, &QTableWidget::itemChanged, this, &ComputerDiscoveryDialog::updateActions);

	loadNetworks();
	loadKeys();
	loadRegisteredComputers(networkObjects);
	if (m_key->count() == 0)
	{
		m_summary->setText(tr("No readable private key was found. Check the authentication keys and their permissions."));
	}
	else if (m_localNetworks.isEmpty())
	{
		m_summary->setText(tr("No active IPv4 network was found."));
	}
	updateActions();
}

ComputerDiscoveryDialog::~ComputerDiscoveryDialog()
{
	stopScan();
}

void ComputerDiscoveryDialog::loadNetworks()
{
	QSet<QString> subnets;
	const auto interfaces = QNetworkInterface::allInterfaces();
	for (const auto& networkInterface : interfaces)
	{
		const auto flags = networkInterface.flags();
		if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
			flags.testFlag(QNetworkInterface::IsLoopBack))
		{
			continue;
		}
		for (const auto& entry : networkInterface.addressEntries())
		{
			const auto ip = entry.ip();
			const auto prefix = entry.prefixLength();
			if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal() || ip.isLoopback() ||
				prefix < 1 || prefix > 32)
			{
				continue;
			}
			const auto subnet = QHostAddress::parseSubnet(ip.toString() + QLatin1Char('/') + QString::number(prefix));
			m_localNetworks.append(subnet);

			const auto searchPrefix = qMax(prefix, MinimumSearchPrefix);
			const auto searchSubnet = QHostAddress::parseSubnet(ip.toString() + QLatin1Char('/') + QString::number(searchPrefix));
			const auto label = searchSubnet.first.toString() + QLatin1Char('/') + QString::number(searchPrefix);
			if (!subnets.contains(label))
			{
				subnets.insert(label);
				m_subnet->addItem(label);
				m_subnet->setItemData(m_subnet->count() - 1, networkInterface.humanReadableName(), Qt::ToolTipRole);
			}
		}
	}
}

void ComputerDiscoveryDialog::loadKeys()
{
	const auto keyRoot = VeyonCore::filesystem().expandPath(VeyonCore::config().privateKeyBaseDir());
	const auto keyNames = QDir(keyRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	for (const auto& name : keyNames)
	{
		if (VeyonCore::isAuthenticationKeyNameValid(name) &&
			QFileInfo(VeyonCore::filesystem().privateKeyPath(name)).isReadable())
		{
			m_key->addItem(name);
		}
	}
	const auto configuredKey = QProcessEnvironment::systemEnvironment().value(QStringLiteral("VEYON_AUTH_KEY_NAME"));
	const auto index = m_key->findText(configuredKey);
	if (index >= 0)
	{
		m_key->setCurrentIndex(index);
	}
}

void ComputerDiscoveryDialog::loadRegisteredComputers(const QJsonArray& networkObjects)
{
	QHash<NetworkObject::Uid, QString> locations;
	for (const auto& value : networkObjects)
	{
		const NetworkObject object(value.toObject());
		if (object.type() == NetworkObject::Type::Location)
		{
			locations.insert(object.uid(), object.name());
		}
	}
	for (const auto& value : networkObjects)
	{
		const NetworkObject object(value.toObject());
		if (object.type() != NetworkObject::Type::Host)
		{
			continue;
		}
		const auto port = HostAddress::parsePortNumber(object.hostAddress());
		const auto host = HostAddress::parseHost(object.hostAddress());
		if (host.isEmpty() || (port != -1 && port != m_port))
		{
			continue;
		}
		const auto location = locations.value(object.parentUid(), tr("Unknown location"));
		const QHostAddress address(host);
		if (address.protocol() == QAbstractSocket::IPv4Protocol)
		{
			m_registeredAddresses.insert(address.toIPv4Address(), location);
		}
		else if (address.isNull())
		{
			++m_pendingRegisteredLookups;
			QHostInfo::lookupHost(host, this, [this, location](const QHostInfo& info) {
				for (const auto& resolvedAddress : info.addresses())
				{
					if (resolvedAddress.protocol() == QAbstractSocket::IPv4Protocol)
					{
						const auto ipv4 = resolvedAddress.toIPv4Address();
						m_registeredAddresses.insert(ipv4, location);
						markRegistered(ipv4, location);
					}
				}
				--m_pendingRegisteredLookups;
				updateActions();
			});
		}
	}
}

void ComputerDiscoveryDialog::startScan()
{
	const auto subnet = QHostAddress::parseSubnet(m_subnet->currentText().trimmed());
	const QPair<QHostAddress, int>* localNetwork = nullptr;
	for (const auto& candidate : std::as_const(m_localNetworks))
	{
		if (subnet.second >= candidate.second && subnet.first.isInSubnet(candidate) &&
			(!localNetwork || candidate.second > localNetwork->second))
		{
			localNetwork = &candidate;
		}
	}
	if (subnet.first.protocol() != QAbstractSocket::IPv4Protocol || subnet.second < MinimumSearchPrefix ||
		subnet.second > 32 || !localNetwork)
	{
		QMessageBox::warning(this, windowTitle(),
			tr("Enter an IPv4 subnet within a connected network, with a prefix from /16 to /32."));
		return;
	}

	const auto first = quint64(subnet.first.toIPv4Address());
	const auto last = first + (quint64(1) << (32 - subnet.second)) - 1;
	const auto localFirst = quint64(localNetwork->first.toIPv4Address());
	const auto localLast = localFirst + (quint64(1) << (32 - localNetwork->second)) - 1;
	// Only the connected subnet has a network and broadcast address.
	const auto reserved = quint64(localNetwork->second <= 30);
	m_nextAddress = qMax(first, localFirst + reserved);
	m_lastAddress = qMin(last, localLast - reserved);
	if (m_nextAddress > m_lastAddress)
	{
		QMessageBox::warning(this, windowTitle(), tr("The search range contains no host addresses."));
		return;
	}

	m_credentials = AuthenticationCredentials();
	const auto key = m_key->currentText();
	if (!m_credentials.loadPrivateKey(VeyonCore::filesystem().privateKeyPath(key)))
	{
		QMessageBox::warning(this, windowTitle(), tr("Cannot read the private key \"%1\".").arg(key));
		return;
	}
	m_credentials.setAuthenticationKeyName(key);

	++m_generation;
	m_rows.clear();
	m_results->setRowCount(0);
	m_authenticationFailures = 0;
	m_accessUnconfirmed = 0;
	m_progress->setRange(0, int(m_lastAddress - m_nextAddress + 1));
	m_progress->setValue(0);
	m_progress->show();
	m_scanning = true;
	updateActions();
	updateSummary();
	startPendingProbes();
}

void ComputerDiscoveryDialog::stopScan()
{
	if (!m_scanning)
	{
		return;
	}
	m_scanning = false;
	for (auto* probe : std::as_const(m_probes))
	{
		probe->cancel();
		probe->deleteLater();
	}
	m_probes.clear();
	m_credentials = AuthenticationCredentials();
	updateActions();
}

void ComputerDiscoveryDialog::startPendingProbes()
{
	if (!m_scanning)
	{
		return;
	}
	const auto slotsAvailable = MaximumConcurrentProbes - m_probes.size();
	for (int slot = 0; slot < slotsAvailable && m_nextAddress <= m_lastAddress; ++slot)
	{
		const auto address = quint32(m_nextAddress++);
		auto* probe = new ComputerDiscoveryProbe(m_credentials, m_username, [this, address](auto result) {
			probeFinished(address, result);
		}, this);
		m_probes.insert(address, probe);
		probe->start(QHostAddress(address), quint16(m_port));
	}
	if (m_probes.isEmpty() && m_nextAddress > m_lastAddress)
	{
		stopScan();
	}
}

void ComputerDiscoveryDialog::probeFinished(quint32 address, ComputerDiscoveryProbe::Result result)
{
	auto* probe = m_probes.take(address);
	probe->deleteLater();
	switch (result)
	{
	case ComputerDiscoveryProbe::Result::Accessible:
		addResult(address);
		break;
	case ComputerDiscoveryProbe::Result::AuthenticationFailed:
		++m_authenticationFailures;
		break;
	case ComputerDiscoveryProbe::Result::AccessUnconfirmed:
		++m_accessUnconfirmed;
		break;
	case ComputerDiscoveryProbe::Result::NoVeyonResponse:
		break;
	}
	m_progress->setValue(m_progress->value() + 1);
	updateSummary();
	QTimer::singleShot(0, this, &ComputerDiscoveryDialog::startPendingProbes);
}

void ComputerDiscoveryDialog::addResult(quint32 address)
{
	const int row = m_results->rowCount();
	m_rows.insert(address, row);
	m_results->insertRow(row);
	const auto ip = QHostAddress(address).toString();
	auto* name = new QTableWidgetItem(ip);
	name->setData(AddressRole, address);
	name->setFlags(name->flags() & ~Qt::ItemIsUserCheckable);
	m_results->setItem(row, 0, name);
	m_results->setItem(row, 1, new QTableWidgetItem(ip));
	m_results->setItem(row, 2, new QTableWidgetItem(tr("Checking host name")));
	if (m_registeredAddresses.contains(address))
	{
		markRegistered(address, m_registeredAddresses.value(address));
		return;
	}

	const auto generation = m_generation;
	QTimer::singleShot(HostLookupTimeout, this, [this, address, generation] {
		finishHostLookup(address, generation);
	});
	QHostInfo::lookupHost(ip, this, [this, generation, address](const QHostInfo& reverse) {
		if (generation != m_generation)
		{
			return;
		}
		const auto hostname = HostAddress::parseHost(reverse.hostName());
		if (reverse.error() != QHostInfo::NoError || hostname.isEmpty() || !QHostAddress(hostname).isNull())
		{
			finishHostLookup(address, generation);
			return;
		}
		QHostInfo::lookupHost(hostname, this, [this, generation, address, hostname](const QHostInfo& forward) {
			const auto addresses = forward.addresses();
			// A round-robin name could connect Master to an endpoint the scan did not check.
			const bool confirmed = forward.error() == QHostInfo::NoError && !addresses.isEmpty() &&
				std::all_of(addresses.cbegin(), addresses.cend(), [address](const QHostAddress& resolved) {
					bool isIpv4 = false;
					return resolved.toIPv4Address(&isIpv4) == address && isIpv4;
				});
			finishHostLookup(address, generation, confirmed ? hostname : QString());
		});
	});
}

void ComputerDiscoveryDialog::finishHostLookup(quint32 address, int generation, const QString& hostname)
{
	if (generation != m_generation || m_registeredAddresses.contains(address))
	{
		return;
	}
	const auto row = m_rows.value(address, -1);
	if (row < 0)
	{
		return;
	}
	auto* item = m_results->item(row, 0);
	if (!item->data(EndpointRole).toString().isEmpty())
	{
		return;
	}

	const auto endpoint = hostname.isEmpty() ? QHostAddress(address).toString() : hostname;
	item->setText(endpoint);
	item->setData(EndpointRole, endpoint);
	item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
	item->setCheckState(Qt::Unchecked);
	auto* status = m_results->item(row, 2);
	status->setText(hostname.isEmpty() ? tr("Ready to add by IP") : tr("Ready to add"));
	if (hostname.isEmpty())
	{
		status->setToolTip(tr("Use a fixed address or update this entry when the address changes."));
	}
}

void ComputerDiscoveryDialog::markRegistered(quint32 address, const QString& location)
{
	const auto row = m_rows.value(address, -1);
	if (row >= 0)
	{
		auto* item = m_results->item(row, 0);
		item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Unchecked);
		m_results->item(row, 2)->setText(tr("Registered (%1)").arg(location));
	}
}

void ComputerDiscoveryDialog::updateActions()
{
	m_subnet->setEnabled(!m_scanning);
	m_key->setEnabled(!m_scanning);
	m_search->setText(m_scanning ? tr("Stop search") : tr("Search"));
	m_search->setEnabled(m_scanning || (!m_localNetworks.isEmpty() && m_key->count() > 0 && m_port > 0 && m_port <= 65535));
	bool canAdd = false;
	if (!m_scanning && m_pendingRegisteredLookups == 0)
	{
		for (int row = 0; row < m_results->rowCount(); ++row)
		{
			const auto* item = m_results->item(row, 0);
			if (item && item->checkState() == Qt::Checked &&
				!m_registeredAddresses.contains(item->data(AddressRole).toUInt()))
			{
				canAdd = true;
				break;
			}
		}
	}
	m_add->setEnabled(canAdd);
}

void ComputerDiscoveryDialog::updateSummary()
{
	m_summary->setText(tr("Accessible: %1 · Authentication failed: %2 · Access unconfirmed: %3")
		.arg(m_results->rowCount()).arg(m_authenticationFailures).arg(m_accessUnconfirmed));
}

QList<NetworkObject> ComputerDiscoveryDialog::selectedComputers() const
{
	QList<NetworkObject> computers;
	for (int row = 0; row < m_results->rowCount(); ++row)
	{
		const auto* item = m_results->item(row, 0);
		if (item && item->checkState() == Qt::Checked && !m_registeredAddresses.contains(item->data(AddressRole).toUInt()))
		{
			computers.append(NetworkObject(NetworkObject::Type::Host, item->text(), item->data(EndpointRole).toString(),
										   {}, {}, QUuid::createUuid(), m_locationUid));
		}
	}
	return computers;
}
