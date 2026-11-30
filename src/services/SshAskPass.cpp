#include "SshAskPass.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QThread>
#include <QWaitCondition>

#include <cstdio>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
const QString kEnvAskPassMode = QStringLiteral("IMAGECOMPARE_SSH_ASKPASS_MODE");
const QString kEnvAskPassSocket = QStringLiteral("IMAGECOMPARE_SSH_ASKPASS_SOCKET");
const QString kEnvAskPassToken = QStringLiteral("IMAGECOMPARE_SSH_ASKPASS_TOKEN");

QString generateRandomHex(int byteCount)
{
    QByteArray raw(byteCount, Qt::Uninitialized);
    auto *rng = QRandomGenerator::system();
    for (int i = 0; i < raw.size(); i += 4) {
        const quint32 v = rng->generate();
        raw[i] = static_cast<char>((v >> 24) & 0xFF);
        if (i + 1 < raw.size()) raw[i + 1] = static_cast<char>((v >> 16) & 0xFF);
        if (i + 2 < raw.size()) raw[i + 2] = static_cast<char>((v >> 8) & 0xFF);
        if (i + 3 < raw.size()) raw[i + 3] = static_cast<char>(v & 0xFF);
    }
    return QString::fromLatin1(raw.toHex());
}

QString generateRandomToken()
{
    return generateRandomHex(32);
}

QString generateSocketName()
{
    const QString shortName = QStringLiteral("ic-ap-%1").arg(generateRandomHex(8));
#ifdef Q_OS_UNIX
    // macOS / BSD cap sockaddr_un::sun_path at 104 bytes, and QDir::tempPath()
    // can already use 50+ bytes (/var/folders/.../T). Keep the full socket path
    // compact and fall back to /tmp if TMPDIR is unusually long.
    const QString candidate = QDir(QDir::tempPath()).filePath(shortName);
    if (candidate.toUtf8().size() >= 96) {
        return QStringLiteral("/tmp/") + shortName;
    }
    return candidate;
#else
    return shortName;
#endif
}

bool isHostKeyPrompt(const QString &prompt)
{
    const QString lower = prompt.toLower();
    return lower.contains(QStringLiteral("continue connecting")) ||
           lower.contains(QStringLiteral("(yes/no"));
}
} // namespace

namespace SshAskPass
{

bool isAskPassInvocation()
{
    return qEnvironmentVariable(kEnvAskPassMode.toLatin1().constData()) == QStringLiteral("1");
}

int runAskPassHelper(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QString socketName = qEnvironmentVariable(kEnvAskPassSocket.toLatin1().constData());
    const QString token = qEnvironmentVariable(kEnvAskPassToken.toLatin1().constData());
    if (socketName.isEmpty() || token.isEmpty()) {
        return 1;
    }

    QString prompt;
    if (argc > 1 && argv[1]) {
        prompt = QString::fromLocal8Bit(argv[1]);
    }
    prompt.replace(QLatin1Char('\n'), QLatin1Char(' '));
    prompt.replace(QLatin1Char('\r'), QLatin1Char(' '));

    QLocalSocket socket;
    socket.connectToServer(socketName, QIODevice::ReadWrite);
    if (!socket.waitForConnected(5000)) {
        return 1;
    }

    const QByteArray request = (token + QLatin1Char('\n') + prompt + QLatin1Char('\n')).toUtf8();
    if (socket.write(request) != request.size() || !socket.waitForBytesWritten(3000)) {
        return 1;
    }

    QByteArray response;
    while (response.indexOf('\n') < 0) {
        if (!socket.waitForReadyRead(10000)) {
            if (socket.bytesAvailable() <= 0) {
                break;
            }
        }
        response.append(socket.readAll());
        if (response.size() > 65536) {
            return 1;
        }
    }

    const int newlineIdx = response.indexOf('\n');
    if (newlineIdx < 0) {
        return 1;
    }

    const QByteArray statusLine = response.left(newlineIdx);
    if (statusLine != "OK") {
        return 1;
    }

    QByteArray secretLine = response.mid(newlineIdx + 1);
    const int endIdx = secretLine.indexOf('\n');
    if (endIdx >= 0) {
        secretLine = secretLine.left(endIdx);
    }
    secretLine.append('\n');

#ifdef Q_OS_WIN
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && hOut != nullptr) {
        DWORD totalWritten = 0;
        const DWORD totalSize = static_cast<DWORD>(secretLine.size());
        while (totalWritten < totalSize) {
            DWORD written = 0;
            if (!WriteFile(hOut,
                           secretLine.constData() + totalWritten,
                           totalSize - totalWritten,
                           &written,
                           nullptr) || written == 0) {
                return 1;
            }
            totalWritten += written;
        }
        return 0;
    }
#endif
    std::fwrite(secretLine.constData(), 1, static_cast<size_t>(secretLine.size()), stdout);
    std::fflush(stdout);
    return 0;
}

QString helperExecutablePath()
{
    const QString appPath = QCoreApplication::applicationFilePath();
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(appPath);
    if (native.contains(QLatin1Char(' '))) {
        const std::wstring wide = native.toStdWString();
        const DWORD needed = GetShortPathNameW(wide.c_str(), nullptr, 0);
        if (needed > 0) {
            std::wstring shortBuf(needed, L'\0');
            const DWORD written = GetShortPathNameW(wide.c_str(), shortBuf.data(), needed);
            if (written > 0 && written < needed) {
                shortBuf.resize(written);
                return QString::fromStdWString(shortBuf);
            }
        }
    }
    return native;
#else
    return appPath;
#endif
}

} // namespace SshAskPass

class SshAskPassServer::ListenerThread final : public QThread
{
public:
    ListenerThread(QString socketName, QString token, QString secret)
        : m_socketName(std::move(socketName))
        , m_token(std::move(token))
        , m_secret(std::move(secret))
    {
    }

    bool startAndWaitReady()
    {
        start();
        QMutexLocker locker(&m_readyMutex);
        while (!m_readyDone) {
            m_readyCond.wait(&m_readyMutex);
        }
        return m_listening;
    }

    void requestStop()
    {
        m_stop.store(true, std::memory_order_release);
    }

    bool passwordWasRequested() const
    {
        return m_passwordRequested.load(std::memory_order_acquire);
    }

    bool secondAttemptRejected() const
    {
        return m_secondAttemptRejected.load(std::memory_order_acquire);
    }

    QString lastPrompt() const
    {
        QMutexLocker locker(&m_stateMutex);
        return m_lastPrompt;
    }

protected:
    void run() override
    {
        QLocalServer::removeServer(m_socketName);
        QLocalServer server;
        server.setSocketOptions(QLocalServer::UserAccessOption);
        const bool ok = server.listen(m_socketName);
        {
            QMutexLocker locker(&m_readyMutex);
            m_listening = ok;
            m_readyDone = true;
            m_readyCond.wakeAll();
        }
        if (!ok) {
            return;
        }

        int secretAttempts = 0;
        while (!m_stop.load(std::memory_order_acquire)) {
            if (!server.waitForNewConnection(100)) {
                continue;
            }
            while (QLocalSocket *client = server.nextPendingConnection()) {
                handleClient(client, secretAttempts);
                client->disconnectFromServer();
                delete client;
            }
        }

        server.close();
        QLocalServer::removeServer(m_socketName);
    }

private:
    void handleClient(QLocalSocket *client, int &secretAttempts)
    {
        QByteArray data;
        while (data.count('\n') < 2 && data.size() < 8192) {
            if (!client->waitForReadyRead(2000)) {
                if (client->bytesAvailable() <= 0) {
                    break;
                }
            }
            data.append(client->readAll());
        }

        const QList<QByteArray> lines = data.split('\n');
        if (lines.size() < 2) {
            client->write("DENY\n");
            client->waitForBytesWritten(1000);
            return;
        }

        const QString receivedToken = QString::fromUtf8(lines.at(0)).trimmed();
        const QString prompt = QString::fromUtf8(lines.at(1)).trimmed();
        if (receivedToken != m_token) {
            client->write("DENY\n");
            client->waitForBytesWritten(1000);
            return;
        }

        {
            QMutexLocker locker(&m_stateMutex);
            m_lastPrompt = prompt;
        }

        // Never silently accept changed host keys; OpenSSH StrictHostKeyChecking=accept-new
        // already handles first-time host keys automatically.
        if (isHostKeyPrompt(prompt)) {
            client->write("DENY\n");
            client->waitForBytesWritten(1000);
            return;
        }

        m_passwordRequested.store(true, std::memory_order_release);
        if (m_secret.isEmpty() || secretAttempts >= 1) {
            if (secretAttempts >= 1) {
                m_secondAttemptRejected.store(true, std::memory_order_release);
            }
            client->write("DENY\n");
            client->waitForBytesWritten(1000);
            return;
        }

        ++secretAttempts;
        const QByteArray reply = QByteArray("OK\n") + m_secret.toUtf8() + QByteArray("\n");
        client->write(reply);
        client->waitForBytesWritten(2000);
    }

    QString m_socketName;
    QString m_token;
    QString m_secret;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_passwordRequested{false};
    std::atomic<bool> m_secondAttemptRejected{false};

    mutable QMutex m_stateMutex;
    QString m_lastPrompt;

    QMutex m_readyMutex;
    QWaitCondition m_readyCond;
    bool m_readyDone = false;
    bool m_listening = false;
};

SshAskPassServer::SshAskPassServer(const QString &secret)
    : m_secret(secret)
    , m_socketName(generateSocketName())
    , m_token(generateRandomToken())
{
}

SshAskPassServer::~SshAskPassServer()
{
    stop();
}

bool SshAskPassServer::start()
{
    stop();
    m_thread = std::make_unique<ListenerThread>(m_socketName, m_token, m_secret);
    if (!m_thread->startAndWaitReady()) {
        stop();
        return false;
    }
    return true;
}

void SshAskPassServer::stop()
{
    if (!m_thread) {
        return;
    }
    m_thread->requestStop();
    m_thread->wait(3000);
    m_thread.reset();
}

void SshAskPassServer::applyToEnvironment(QProcessEnvironment &env,
                                          const QString &helperPathOverride) const
{
    const QString helperPath = helperPathOverride.isEmpty()
        ? SshAskPass::helperExecutablePath()
        : helperPathOverride;
    env.insert(QStringLiteral("SSH_ASKPASS"), helperPath);
    env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
    if (!env.contains(QStringLiteral("DISPLAY")) ||
        env.value(QStringLiteral("DISPLAY")).isEmpty()) {
        env.insert(QStringLiteral("DISPLAY"), QStringLiteral("imagecompare:0"));
    }
    env.insert(kEnvAskPassMode, QStringLiteral("1"));
    env.insert(kEnvAskPassSocket, m_socketName);
    env.insert(kEnvAskPassToken, m_token);
}

bool SshAskPassServer::passwordWasRequested() const
{
    return m_thread && m_thread->passwordWasRequested();
}

bool SshAskPassServer::secondAttemptRejected() const
{
    return m_thread && m_thread->secondAttemptRejected();
}

QString SshAskPassServer::lastPrompt() const
{
    return m_thread ? m_thread->lastPrompt() : QString();
}
