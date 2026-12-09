#ifndef RELEASEUPDATER_H
#define RELEASEUPDATER_H

#include <QCryptographicHash>
#include <QObject>
#include <QString>
#include <QUrl>

#include <memory>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;
class QSaveFile;

enum class UpdatePackage {
    Unsupported,
    WindowsInstaller,
    WindowsPortable,
    Mac,
    Linux
};

struct UpdateAsset {
    QString name;
    QUrl url;
    qint64 size = 0;
    QByteArray sha256;
};

struct UpdateRelease {
    QString version;
    QString notes;
    QUrl page;
    bool newer = false;
    std::optional<UpdateAsset> asset;
};

class ReleaseUpdater final : public QObject
{
    Q_OBJECT

public:
    explicit ReleaseUpdater(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    ~ReleaseUpdater() override;

    void check(const QString &currentVersion, UpdatePackage package);
    void download(const UpdateAsset &asset, const QString &destination);
    void cancel();

    static bool verifyFile(const QString &path, const UpdateAsset &asset);

signals:
    void checked(const UpdateRelease &release);
    void progress(qint64 received, qint64 total);
    void downloaded();
    void failed(const QString &message);

private:
    void startRequest(const QUrl &url);
    void readReply();
    void finishReply();
    void fail(const QString &message);

    QNetworkAccessManager *m_network;
    QNetworkReply *m_reply = nullptr;
    QString m_currentVersion;
    UpdatePackage m_package = UpdatePackage::Unsupported;
    QByteArray m_releaseJson;
    UpdateAsset m_asset;
    std::unique_ptr<QSaveFile> m_output;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
    int m_redirects = 0;
};

#endif
