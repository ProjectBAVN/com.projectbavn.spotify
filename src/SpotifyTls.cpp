#include <QtCore/qglobal.h>

// The SDK build headers disable SSL. The firmware QtNetwork exports these APIs.
#undef QT_NO_SSL

#include "SpotifyTls.h"

#include <QDebug>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslError>
#include <syslog.h>

namespace {

QList<QSslCertificate> spotifyAuthorities()
{
    auto certificates = QSslConfiguration::systemCaCertificates();
    QFile file(QStringLiteral(":/certificates/spotify-roots.pem"));
    if (file.open(QIODevice::ReadOnly))
        certificates.append(QSslCertificate::fromData(file.readAll()));
    return certificates;
}

} // namespace

QNetworkRequest spotifyHttpsRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, true);

    const QString host = url.host();
    if (host == QStringLiteral("accounts.spotify.com") ||
        host == QStringLiteral("api.spotify.com") ||
        host == QStringLiteral("i.scdn.co") ||
        host.endsWith(QStringLiteral(".scdn.co"))) {
        static const auto roots = spotifyAuthorities();
        QSslConfiguration tls = request.sslConfiguration();
        tls.setCaCertificates(roots);
        request.setSslConfiguration(tls);
    }

    return request;
}

void logSpotifyTlsErrors(QNetworkAccessManager &network)
{
    QObject::connect(&network, &QNetworkAccessManager::sslErrors, &network,
                     [](QNetworkReply *reply, const QList<QSslError> &errors) {
                         const QString url = reply ? reply->url().toString() : QStringLiteral("<unknown>");
                         for (const QSslError &err : errors) {
                             qWarning() << "Spotify TLS error" << url << err.errorString();
                             syslog(LOG_WARNING, "Spotify TLS error for %s: %s",
                                    url.toUtf8().constData(),
                                    err.errorString().toUtf8().constData());
                         }
                     });
}
