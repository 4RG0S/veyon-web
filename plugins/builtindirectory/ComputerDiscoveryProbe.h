#pragma once

#include <QTcpSocket>
#include <QTimer>

#include <functional>

#include "AuthenticationCredentials.h"

class VariantArrayMessage;

class ComputerDiscoveryProbe : public QObject
{
public:
	enum class Result
	{
		NoVeyonResponse,
		AuthenticationFailed,
		AccessUnconfirmed,
		Accessible
	};

	using Completion = std::function<void(Result)>;

	ComputerDiscoveryProbe(const AuthenticationCredentials& credentials, const QString& username,
						   Completion completion, QObject* parent);

	void start(const QHostAddress& address, quint16 port);
	void cancel();

private:
	enum class Step
	{
		Version,
		SecurityTypes,
		AuthenticationTypes,
		AuthenticationAck,
		Challenge,
		AuthenticationResult,
		ServerInit,
		Done
	};

	void readAvailable();
	bool advance();
	bool readVariantMessage(VariantArrayMessage& message);
	bool send(const QByteArray& bytes);
	void finish(Result result);

	AuthenticationCredentials m_credentials;
	QString m_username;
	Completion m_completion;
	QTcpSocket m_socket;
	QTimer m_timeout;
	Step m_step{Step::Version};
	Result m_failure{Result::NoVeyonResponse};
};
