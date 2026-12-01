#ifndef SSHASKPASS_H
#define SSHASKPASS_H

#include <QProcessEnvironment>
#include <QString>

#include <atomic>
#include <memory>

class QThread;

/**
 * @brief Cross-platform SSH_ASKPASS helper and ephemeral local-socket server.
 *
 * When OpenSSH needs a password or private-key passphrase, it invokes the
 * executable specified in SSH_ASKPASS. ImageCompare re-invokes itself in
 * headless askpass mode (detected in main() before QApplication is created),
 * connects over a user-restricted QLocalSocket with a one-time nonce token,
 * and prints the secret to stdout. No passwords are placed in command-line
 * arguments, environment variables, or temporary files.
 */
namespace SshAskPass
{

bool isAskPassInvocation();
int runAskPassHelper(int argc, char *argv[]);
QString helperExecutablePath();

} // namespace SshAskPass

class SshAskPassServer
{
public:
    explicit SshAskPassServer(const QString &secret);
    ~SshAskPassServer();

    SshAskPassServer(const SshAskPassServer &) = delete;
    SshAskPassServer &operator=(const SshAskPassServer &) = delete;

    /**
     * @brief Start listening on a fresh user-only local socket in a dedicated thread.
     */
    bool start();

    /**
     * @brief Stop the listener thread and remove the local socket.
     */
    void stop();

    /**
     * @brief Inject SSH_ASKPASS / DISPLAY / socket / token variables into env.
     */
    void applyToEnvironment(QProcessEnvironment &env,
                            const QString &helperPathOverride = QString()) const;

    bool passwordWasRequested() const;
    bool secondAttemptRejected() const;
    QString lastPrompt() const;

    QString socketName() const { return m_socketName; }
    QString token() const { return m_token; }

private:
    class ListenerThread;

    QString m_secret;
    QString m_socketName;
    QString m_token;
    std::unique_ptr<ListenerThread> m_thread;
};

#endif // SSHASKPASS_H
