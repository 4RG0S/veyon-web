#include <QByteArray>
#include <QtEndian>

#include <array>

#include "AuthenticationCredentials.h"
#include "ComputerDiscoveryProbe.h"
#include "RfbVeyonAuth.h"
#include "VariantArrayMessage.h"
#include "rfb/rfbproto.h"

ComputerDiscoveryProbe::ComputerDiscoveryProbe(const AuthenticationCredentials& credentials,
											   const QString& username, Completion completion, QObject* parent) :
	QObject(parent),
	m_credentials(credentials),
	m_username(username),
	m_completion(std::move(completion))
{
	constexpr int ReadBufferSize = 8192;
	m_socket.setReadBufferSize(ReadBufferSize);
	m_timeout.setSingleShot(true);
	connect(&m_timeout, &QTimer::timeout, this, [this] { finish(m_failure); });
	connect(&m_socket, &QTcpSocket::connected, this, [this] {
		constexpr int HandshakeTimeout = 2500;
		m_timeout.start(HandshakeTimeout);
	});
	connect(&m_socket, &QTcpSocket::readyRead, this, &ComputerDiscoveryProbe::readAvailable);
	connect(&m_socket, &QTcpSocket::errorOccurred, this, [this] { finish(m_failure); });
	connect(&m_socket, &QTcpSocket::disconnected, this, [this] { finish(m_failure); });
}

void ComputerDiscoveryProbe::start(const QHostAddress& address, quint16 port)
{
	constexpr int ConnectTimeout = 800;
	m_timeout.start(ConnectTimeout);
	m_socket.connectToHost(address, port);
}

void ComputerDiscoveryProbe::cancel()
{
	m_step = Step::Done;
	m_timeout.stop();
	m_socket.abort();
}

void ComputerDiscoveryProbe::readAvailable()
{
	while (m_step != Step::Done && advance())
	{
	}
}

bool ComputerDiscoveryProbe::advance()
{
	switch (m_step)
	{
	case Step::Version:
	{
		if (m_socket.bytesAvailable() < sz_rfbProtocolVersionMsg)
		{
			return false;
		}
		auto version = m_socket.read(sz_rfbProtocolVersionMsg);
		// Existing Veyon servers can terminate the greeting with NUL.
		if (version.endsWith('\0'))
		{
			version[version.size() - 1] = '\n';
		}
		if (version != "RFB 003.008\n" && version != "RFB 003.007\n")
		{
			finish(m_failure);
			return false;
		}
		m_step = Step::SecurityTypes;
		return send(version);
	}
	case Step::SecurityTypes:
	{
		const auto countByte = m_socket.peek(1);
		if (countByte.isEmpty())
		{
			return false;
		}
		const auto count = static_cast<quint8>(countByte.at(0));
		if (m_socket.bytesAvailable() < 1 + count)
		{
			return false;
		}
		if (!m_socket.read(1 + count).mid(1).contains(rfbSecTypeVeyon))
		{
			finish(m_failure);
			return false;
		}
		m_failure = Result::AuthenticationFailed;
		m_step = Step::AuthenticationTypes;
		return send(QByteArray(1, rfbSecTypeVeyon));
	}
	case Step::AuthenticationTypes:
	{
		VariantArrayMessage methods(&m_socket);
		if (!readVariantMessage(methods))
		{
			return false;
		}
		const int count = methods.read().toInt();
		constexpr int MaximumAuthTypes = 32;
		bool keyFileOffered = false;
		for (int index = 0; index < qBound(0, count, MaximumAuthTypes); ++index)
		{
			keyFileOffered |= methods.read().value<RfbVeyonAuth::Type>() == RfbVeyonAuth::KeyFile;
		}
		if (!keyFileOffered || count > MaximumAuthTypes)
		{
			finish(m_failure);
			return false;
		}
		m_step = Step::AuthenticationAck;
		if (!VariantArrayMessage(&m_socket).write(RfbVeyonAuth::KeyFile).write(m_username).send())
		{
			finish(m_failure);
			return false;
		}
		return true;
	}
	case Step::AuthenticationAck:
	{
		VariantArrayMessage ack(&m_socket);
		if (!readVariantMessage(ack))
		{
			return false;
		}
		m_step = Step::Challenge;
		return true;
	}
	case Step::Challenge:
	{
		VariantArrayMessage message(&m_socket);
		if (!readVariantMessage(message))
		{
			return false;
		}
		const auto challenge = message.read().toByteArray();
		if (challenge.size() != CryptoCore::ChallengeSize)
		{
			finish(m_failure);
			return false;
		}
		auto key = m_credentials.privateKey();
		const auto signature = key.signMessage(challenge, CryptoCore::DefaultSignatureAlgorithm);
		m_step = Step::AuthenticationResult;
		if (signature.isEmpty() ||
			!VariantArrayMessage(&m_socket).write(m_credentials.authenticationKeyName()).write(signature).send())
		{
			finish(m_failure);
			return false;
		}
		return true;
	}
	case Step::AuthenticationResult:
	{
		if (m_socket.bytesAvailable() < qsizetype(sizeof(quint32)))
		{
			return false;
		}
		quint32 result;
		if (m_socket.read(reinterpret_cast<char*>(&result), sizeof(result)) != sizeof(result) ||
			qFromBigEndian(result) != rfbVncAuthOK)
		{
			finish(m_failure);
			return false;
		}
		m_failure = Result::AccessUnconfirmed;
		m_step = Step::ServerInit;
		return send(QByteArray(1, '\x01')); // Shared session, as in Master.
	}
	case Step::ServerInit:
	{
		if (m_socket.bytesAvailable() < sz_rfbServerInitMsg)
		{
			return false;
		}
		std::array<char, sz_rfbServerInitMsg> init;
		if (m_socket.read(init.data(), init.size()) != qsizetype(init.size()))
		{
			finish(m_failure);
			return false;
		}
		const auto width = qFromBigEndian<quint16>(init.data());
		const auto height = qFromBigEndian<quint16>(init.data() + sizeof(quint16));
		// Veyon sends an empty ServerInit when access is denied.
		finish(width && height ? Result::Accessible : Result::AccessUnconfirmed);
		return false;
	}
	case Step::Done:
		return false;
	}
	return false;
}

bool ComputerDiscoveryProbe::readVariantMessage(VariantArrayMessage& message)
{
	using Size = VariantArrayMessage::MessageSize;
	Size length;
	if (m_socket.peek(reinterpret_cast<char*>(&length), sizeof(length)) != sizeof(length))
	{
		return false;
	}
	constexpr quint32 MaxAuthenticationFrameSize = 4096;
	if (qFromBigEndian(length) > MaxAuthenticationFrameSize)
	{
		finish(m_failure);
		return false;
	}
	if (!message.isReadyForReceive())
	{
		return false;
	}
	if (!message.receive())
	{
		finish(m_failure);
		return false;
	}
	return true;
}

bool ComputerDiscoveryProbe::send(const QByteArray& bytes)
{
	if (m_socket.write(bytes) == bytes.size())
	{
		return true;
	}
	finish(m_failure);
	return false;
}

void ComputerDiscoveryProbe::finish(Result result)
{
	if (m_step == Step::Done)
	{
		return;
	}
	cancel();
	m_completion(result);
}
