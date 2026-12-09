#include "ReleaseUpdater.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QVersionNumber>

namespace
{
const QString releaseRoot = QStringLiteral("https://github.com/yqwu905/EplayerPlusPlus/releases/");
constexpr qint64 maxReleaseJson = 256 * 1024;
constexpr qint64 maxPackageBytes = 512LL * 1024 * 1024;
const QRegularExpression versionPattern(QStringLiteral(R"(\A[0-9]+\.[0-9]+\.[0-9]+\z)"));
const QRegularExpression digestPattern(QStringLiteral(R"(\Asha256:[0-9a-fA-F]{64}\z)"));

QStringList assetNames(UpdatePackage package)
{
    switch (package) {
    case UpdatePackage::WindowsInstaller:
        return {QStringLiteral("ImageCompare-windows-x64-installer.exe")};
    case UpdatePackage::WindowsPortable:
        return {QStringLiteral("ImageCompare-windows-x64.zip")};
    case UpdatePackage::Mac:
        return {QStringLiteral("ImageCompare-macos-x64.dmg"), QStringLiteral("ImageCompare-macos-x64.zip")};
    case UpdatePackage::Linux:
        return {QStringLiteral("ImageCompare-linux-x64.AppImage"), QStringLiteral("ImageCompare-linux-x64.tar.gz")};
    case UpdatePackage::Unsupported:
        return {};
    }
    return {};
}

bool secureUrl(const QUrl &url)
{
    return url.isValid() && url.scheme() == QStringLiteral("https") && url.userInfo().isEmpty() && url.port(443) == 443;
}

bool trustedReleaseDownload(const QUrl &url, const QString &name)
{
    static const QRegularExpression downloadPath(
        QStringLiteral(R"(\A/yqwu905/EplayerPlusPlus/releases/download/v[0-9]+\.[0-9]+\.[0-9]+/([^/]+)\z)"));
    const auto match = downloadPath.match(url.path());
    return secureUrl(url) && url.host() == QStringLiteral("github.com") && !url.hasQuery() &&
           !url.hasFragment() && match.hasMatch() && match.captured(1) == name;
}

std::optional<UpdateRelease> parseRelease(const QByteArray &json, const QString &currentVersion, UpdatePackage package)
{
    const auto document = QJsonDocument::fromJson(json);
    const auto data = document.object();
    const QString tag = data.value(QStringLiteral("tag_name")).toString();
    if (!document.isObject() || !tag.startsWith(QLatin1Char('v')) ||
        !versionPattern.match(tag.mid(1)).hasMatch() ||
        data.value(QStringLiteral("draft")) != QJsonValue(false) ||
        data.value(QStringLiteral("prerelease")) != QJsonValue(false)) {
        return std::nullopt;
    }

    const QString version = tag.mid(1);
    const auto remote = QVersionNumber::fromString(version);
    const auto current = QVersionNumber::fromString(currentVersion);
    if (remote.segmentCount() != 3 || current.segmentCount() != 3 ||
        !versionPattern.match(currentVersion).hasMatch()) {
        return std::nullopt;
    }

    UpdateRelease release{version, data.value(QStringLiteral("body")).toString().left(48 * 1024),
                          QUrl(releaseRoot + QStringLiteral("tag/") + tag),
                          remote > current, std::nullopt};
    if (!release.newer) {
        return release;
    }

    const auto assets = data.value(QStringLiteral("assets")).toArray();
    for (const auto &name : assetNames(package)) {
        const QUrl expected(releaseRoot + QStringLiteral("download/") + tag + QLatin1Char('/') + name);
        for (const auto &entry : assets) {
            const auto asset = entry.toObject();
            const QString digest = asset.value(QStringLiteral("digest")).toString();
            const qint64 size = asset.value(QStringLiteral("size")).toInteger();
            if (asset.value(QStringLiteral("name")).toString() == name &&
                asset.value(QStringLiteral("state")).toString() == QStringLiteral("uploaded") &&
                QUrl(asset.value(QStringLiteral("browser_download_url")).toString()) == expected &&
                size > 0 && size <= maxPackageBytes && digestPattern.match(digest).hasMatch()) {
                release.asset = UpdateAsset{name, expected, size, QByteArray::fromHex(digest.mid(7).toLatin1())};
                return release;
            }
        }
    }
    return release;
}
}

ReleaseUpdater::ReleaseUpdater(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent)
    , m_network(network ? network : new QNetworkAccessManager(this))
{
}

ReleaseUpdater::~ReleaseUpdater()
{
    cancel();
}

void ReleaseUpdater::check(const QString &currentVersion, UpdatePackage package)
{
    cancel();
    m_currentVersion = currentVersion;
    m_package = package;
    m_releaseJson.clear();
    startRequest(QUrl(QStringLiteral("https://api.github.com/repos/yqwu905/EplayerPlusPlus/releases/latest")));
}

void ReleaseUpdater::download(const UpdateAsset &asset, const QString &destination)
{
    cancel();
    if (!trustedReleaseDownload(asset.url, asset.name) ||
        asset.size <= 0 || asset.size > maxPackageBytes || asset.sha256.size() != 32) {
        emit failed(tr("下载信息无效。"));
        return;
    }
    m_asset = asset;
    m_output = std::make_unique<QSaveFile>(destination);
    if (!m_output->open(QIODevice::WriteOnly)) {
        fail(tr("无法写入下载文件：%1").arg(m_output->errorString()));
        return;
    }
    m_hash.reset();
    m_received = 0;
    m_redirects = 0;
    startRequest(asset.url);
}

void ReleaseUpdater::cancel()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_output.reset();
}

void ReleaseUpdater::startRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    request.setRawHeader("User-Agent", "ImageCompare-Updater");
    if (!m_output) {
        request.setRawHeader("Accept", "application/vnd.github+json");
    }
    m_reply = m_network->get(request);
    m_reply->setReadBufferSize(1024 * 1024);
    connect(m_reply, &QIODevice::readyRead, this, &ReleaseUpdater::readReply);
    connect(m_reply, &QNetworkReply::finished, this, &ReleaseUpdater::finishReply);
}

void ReleaseUpdater::readReply()
{
    const QByteArray bytes = m_reply->readAll();
    if (bytes.isEmpty() || m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
        return;
    }
    if (!m_output) {
        if (m_releaseJson.size() + bytes.size() > maxReleaseJson) {
            fail(tr("发布信息超过大小限制。"));
        } else {
            m_releaseJson.append(bytes);
        }
        return;
    }
    if (bytes.size() > m_asset.size - m_received) {
        fail(tr("下载大小与发布信息不匹配。"));
    } else if (m_output->write(bytes) != bytes.size()) {
        fail(tr("写入下载文件失败：%1").arg(m_output->errorString()));
    } else {
        m_hash.addData(bytes);
        m_received += bytes.size();
        emit progress(m_received, m_asset.size);
    }
}

void ReleaseUpdater::finishReply()
{
    const QVariant redirect = m_reply->attribute(QNetworkRequest::RedirectionTargetAttribute);
    if (m_reply->error() == QNetworkReply::NoError && m_output && redirect.isValid()) {
        const QUrl next = m_reply->url().resolved(redirect.toUrl());
        if (++m_redirects > 5 || !secureUrl(next) ||
            next.host() != QStringLiteral("release-assets.githubusercontent.com")) {
            fail(tr("下载地址重定向到不受信任的位置。"));
            return;
        }
        m_reply->deleteLater();
        startRequest(next);
        return;
    }
    if (m_reply->error() != QNetworkReply::NoError ||
        m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        fail(status > 0 ? tr("请求 GitHub 失败（HTTP %1）。").arg(status)
                        : tr("无法连接 GitHub，请检查网络连接后重试。"));
        return;
    }

    auto *completedReply = m_reply;
    readReply();
    if (m_reply != completedReply) {
        return;
    }
    m_reply->deleteLater();
    m_reply = nullptr;
    if (!m_output) {
        const auto release = parseRelease(m_releaseJson, m_currentVersion, m_package);
        if (release) {
            emit checked(*release);
        } else {
            emit failed(tr("无法读取 GitHub 正式发布信息。"));
        }
        return;
    }
    if (m_received != m_asset.size || m_hash.result() != m_asset.sha256) {
        fail(tr("下载文件校验失败，请重新下载。"));
    } else if (!m_output->commit()) {
        fail(tr("保存下载文件失败：%1").arg(m_output->errorString()));
    } else {
        m_output.reset();
        emit downloaded();
    }
}

void ReleaseUpdater::fail(const QString &message)
{
    cancel();
    emit failed(message);
}

bool ReleaseUpdater::verifyFile(const QString &path, const UpdateAsset &asset)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && file.size() == asset.size &&
           hash.addData(&file) && hash.result() == asset.sha256;
}
