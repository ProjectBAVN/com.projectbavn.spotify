#include "SpotifyBackend.h"
#include "SpotifyTls.h"
#include "QrCodeGen.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <cstdlib>
#include <syslog.h>

namespace {

constexpr quint16 kEventPort = 47105;
constexpr quint16 kOAuthPort = 47106;

QString findTool(const QString &name, const QString &fallback)
{
    if (QFileInfo::exists(fallback))
        return fallback;
    return name;
}

QString generateCodeVerifier()
{
    static const char kChars[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
    QString out;
    out.reserve(64);
    qsrand(static_cast<uint>(QDateTime::currentMSecsSinceEpoch() & 0xffffffffu));
    for (int i = 0; i < 64; ++i)
        out.append(QLatin1Char(kChars[qrand() % (sizeof(kChars) - 1)]));
    return out;
}

QString detectLanIpv4()
{
    const QList<QNetworkInterface> ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : ifaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) ||
            !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback())
                return ip.toString();
        }
    }
    return QStringLiteral("127.0.0.1");
}

QString pickBestImageUrl(const QJsonArray &images)
{
    if (images.isEmpty())
        return QString();
    if (images.size() >= 2)
        return images.at(1).toObject().value(QStringLiteral("url")).toString();
    return images.first().toObject().value(QStringLiteral("url")).toString();
}

QString joinArtists(const QJsonArray &artists)
{
    QStringList names;
    for (const QJsonValue &v : artists) {
        const QString n = v.toObject().value(QStringLiteral("name")).toString();
        if (!n.isEmpty())
            names.append(n);
    }
    return names.join(QStringLiteral(", "));
}

} // namespace

SpotifyBackend::SpotifyBackend(QObject *parent)
    : QObject(parent)
{
    m_network = new QNetworkAccessManager(this);
    logSpotifyTlsErrors(*m_network);

    m_hasAudioHw = !QDir(QStringLiteral("/dev/snd"))
                        .entryList(QStringList() << QStringLiteral("pcmC*D*p"), QDir::System)
                        .isEmpty();

    loadOAuthState();
    startEventServer();
    findAndStartDaemon();

    m_pollTimer.setInterval(5000);
    connect(&m_pollTimer, &QTimer::timeout, this, &SpotifyBackend::pollPlaybackState);

    m_progressTimer.setInterval(1000);
    connect(&m_progressTimer, &QTimer::timeout, this, [this]() {
        if (m_playing && m_durationSec > 0 && m_positionSec < m_durationSec) {
            ++m_positionSec;
            emit playbackChanged();
        }
    });
    m_progressTimer.start();

    if (authenticated()) {
        m_pollTimer.start();
        refreshAll();
    } else {
        setStatus(m_daemonRunning
                      ? QStringLiteral("Connect listo · Dispositivo: MediaNav")
                      : QStringLiteral("Sin sesión · Inicia con QR"));
    }
}

SpotifyBackend::~SpotifyBackend()
{
    releaseAudioFocus();
    if (m_daemonProcess && m_daemonProcess->state() != QProcess::NotRunning) {
        m_daemonProcess->terminate();
        m_daemonProcess->waitForFinished(800);
    }
}

QString SpotifyBackend::dataDir() const
{
    const QString candidates[] = {
        QStringLiteral("/rw_data/projectbavn/spotify"),
        QStringLiteral("/Data/projectbavn/spotify")
    };
    for (const QString &dirPath : candidates) {
        QDir d(dirPath);
        if (d.exists() || d.mkpath(QStringLiteral("."))) {
            QFile probe(dirPath + QStringLiteral("/.rw"));
            if (probe.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                probe.close();
                probe.remove();
                return dirPath;
            }
        }
    }
    const QString fallback = QStringLiteral("/tmp/projectbavn-spotify");
    QDir().mkpath(fallback);
    return fallback;
}

QString SpotifyBackend::oauthFilePath() const
{
    return dataDir() + QStringLiteral("/oauth.json");
}

QString SpotifyBackend::cacheDirPath() const
{
    const QString p = dataDir() + QStringLiteral("/cache");
    QDir().mkpath(p);
    return p;
}

void SpotifyBackend::setStatus(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void SpotifyBackend::loadOAuthState()
{
    QFile f(oauthFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
        m_clientId = obj.value(QStringLiteral("client_id")).toString().trimmed();
        m_accessToken = obj.value(QStringLiteral("access_token")).toString().trimmed();
        m_refreshToken = obj.value(QStringLiteral("refresh_token")).toString().trimmed();
        m_tokenExpiresAt = obj.value(QStringLiteral("expires_at")).toVariant().toLongLong();
        m_userName = obj.value(QStringLiteral("user_name")).toString();
        m_deviceId = obj.value(QStringLiteral("device_id")).toString();
    }
#ifdef SPOTIFY_DEFAULT_CLIENT_ID
    if (m_clientId.isEmpty())
        m_clientId = QStringLiteral(SPOTIFY_DEFAULT_CLIENT_ID);
#endif
    emit authChanged();
}

void SpotifyBackend::saveOAuthState()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("client_id"), m_clientId);
    obj.insert(QStringLiteral("access_token"), m_accessToken);
    obj.insert(QStringLiteral("refresh_token"), m_refreshToken);
    obj.insert(QStringLiteral("expires_at"), QJsonValue::fromVariant(m_tokenExpiresAt));
    obj.insert(QStringLiteral("user_name"), m_userName);
    obj.insert(QStringLiteral("device_id"), m_deviceId);

    QFile f(oauthFilePath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        f.close();
    }
}

void SpotifyBackend::startEventServer()
{
    m_eventServer = new QTcpServer(this);
    connect(m_eventServer, &QTcpServer::newConnection, this, [this]() {
        while (QTcpSocket *sock = m_eventServer->nextPendingConnection()) {
            connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
                sock->setProperty("buf", sock->property("buf").toByteArray() + sock->readAll());
            });
            connect(sock, &QTcpSocket::disconnected, this, [this, sock]() {
                const QByteArray payload = sock->property("buf").toByteArray().trimmed();
                if (!payload.isEmpty())
                    handleDaemonEvent(payload);
                sock->deleteLater();
            });
        }
    });
    m_eventServer->listen(QHostAddress::LocalHost, kEventPort);
}

void SpotifyBackend::findAndStartDaemon()
{
    const QStringList candidates = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/librespot"),
        QStringLiteral("/app/bin/com.projectbavn.spotify/librespot"),
        QStringLiteral("/usr/bin/librespot")
    };
    for (const QString &c : candidates) {
        if (QFileInfo(c).isExecutable()) {
            m_librespotPath = c;
            break;
        }
    }
    emit daemonChanged();
    if (m_librespotPath.isEmpty())
        return;

    const QString eventScript = QStringLiteral("/tmp/projectbavn-spotify-event.sh");
    QFile sf(eventScript);
    if (sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QByteArray script =
            "#!/bin/sh\n"
            "esc() { printf '%s' \"$1\" | sed 's/\\\\/\\\\\\\\/g; s/\"/\\\\\"/g'; }\n"
            "printf '{\"event\":\"%s\",\"title\":\"%s\",\"artist\":\"%s\",\"album\":\"%s\",\"cover\":\"%s\",\"duration_ms\":\"%s\",\"position_ms\":\"%s\"}\\n' "
            "\"$(esc \"$PLAYER_EVENT\")\" \"$(esc \"$NAME\")\" \"$(esc \"$ARTISTS\")\" \"$(esc \"$ALBUM\")\" "
            "\"$(esc \"$COVERS\")\" \"$(esc \"$DURATION_MS\")\" \"$(esc \"$POSITION_MS\")\" | nc 127.0.0.1 47105 >/dev/null 2>&1 || true\n";
        sf.write(script);
        sf.close();
        sf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                          QFileDevice::ReadGroup | QFileDevice::ExeGroup |
                          QFileDevice::ReadOther | QFileDevice::ExeOther);
    }

    m_daemonProcess = new QProcess(this);
    connect(m_daemonProcess, &QProcess::started, this, [this]() {
        m_daemonRunning = true;
        emit daemonChanged();
    });
    connect(m_daemonProcess,
            static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) {
        m_daemonRunning = false;
        emit daemonChanged();
    });

    QStringList args;
    args << QStringLiteral("--name") << QStringLiteral("MediaNav")
         << QStringLiteral("--device-type") << QStringLiteral("avr")
         << QStringLiteral("--bitrate") << QStringLiteral("160")
         << QStringLiteral("--cache") << cacheDirPath()
         << QStringLiteral("--disable-audio-cache")
         << QStringLiteral("--onevent") << eventScript;

    if (m_hasAudioHw) {
        args << QStringLiteral("--backend") << QStringLiteral("subprocess")
             << QStringLiteral("--device") << QStringLiteral("aplay -q -f S16_LE -r 44100 -c 2");
    } else {
        args << QStringLiteral("--backend") << QStringLiteral("pipe")
             << QStringLiteral("--device") << QStringLiteral("/dev/null");
    }

    m_daemonProcess->start(m_librespotPath, args);
}

void SpotifyBackend::handleDaemonEvent(const QByteArray &payload)
{
    const QJsonObject obj = QJsonDocument::fromJson(payload).object();
    const QString ev = obj.value(QStringLiteral("event")).toString();
    if (ev.isEmpty())
        return;

    m_connectActive = true;
    const QString title = obj.value(QStringLiteral("title")).toString();
    const QString artist = obj.value(QStringLiteral("artist")).toString();
    const QString album = obj.value(QStringLiteral("album")).toString();
    const QString cover = obj.value(QStringLiteral("cover")).toString().section(QLatin1Char('\n'), 0, 0).trimmed();

    if (!title.isEmpty())
        m_trackTitle = title;
    if (!artist.isEmpty())
        m_trackArtist = artist;
    if (!album.isEmpty())
        m_trackAlbum = album;
    if (!cover.isEmpty())
        m_coverUrl = cover;

    bool okDur = false;
    const int durMs = obj.value(QStringLiteral("duration_ms")).toString().toInt(&okDur);
    if (okDur && durMs > 0)
        m_durationSec = durMs / 1000;

    bool okPos = false;
    const int posMs = obj.value(QStringLiteral("position_ms")).toString().toInt(&okPos);
    if (okPos && posMs >= 0)
        m_positionSec = posMs / 1000;

    if (ev == QStringLiteral("playing") || ev == QStringLiteral("started")) {
        m_playing = true;
        acquireAudioFocus();
        setStatus(QStringLiteral("Reproduciendo en MediaNav"));
    } else if (ev == QStringLiteral("paused")) {
        m_playing = false;
        releaseAudioFocus();
        setStatus(QStringLiteral("En pausa"));
    } else if (ev == QStringLiteral("stopped")) {
        m_playing = false;
        releaseAudioFocus();
        setStatus(QStringLiteral("Connect listo · MediaNav"));
    } else if (ev == QStringLiteral("session_connected")) {
        setStatus(QStringLiteral("Connect activo · MediaNav"));
    }

    emit playbackChanged();
}

void SpotifyBackend::acquireAudioFocus()
{
    if (!m_hasAudioHw || m_audioConnId != 0)
        return;
    const QString dbusSend = findTool(QStringLiteral("dbus-send"), QStringLiteral("/usr/bin/dbus-send"));
    QProcess proc;
    proc.start(
        dbusSend,
        QStringList()
            << QStringLiteral("--system")
            << QStringLiteral("--print-reply")
            << QStringLiteral("--dest=org.genivi.audiomanager")
            << QStringLiteral("/org/genivi/audiomanager/commandinterface")
            << QStringLiteral("org.genivi.audiomanager.commandinterface.Connect")
            << QStringLiteral("uint16:15")
            << QStringLiteral("uint16:1"));
    if (!proc.waitForFinished(800)) {
        proc.kill();
        return;
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    for (const QString &line : out.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("uint16 "))) {
            bool ok = false;
            const uint val = trimmed.mid(7).trimmed().toUInt(&ok);
            if (ok && val > 0 && val <= 0xFFFFu) {
                m_audioConnId = static_cast<quint16>(val);
                break;
            }
        }
    }
}

void SpotifyBackend::releaseAudioFocus()
{
    if (m_audioConnId == 0)
        return;
    const quint16 connId = m_audioConnId;
    m_audioConnId = 0;
    const QString dbusSend = findTool(QStringLiteral("dbus-send"), QStringLiteral("/usr/bin/dbus-send"));
    QProcess::startDetached(
        dbusSend,
        QStringList()
            << QStringLiteral("--system")
            << QStringLiteral("--dest=org.genivi.audiomanager")
            << QStringLiteral("/org/genivi/audiomanager/commandinterface")
            << QStringLiteral("org.genivi.audiomanager.commandinterface.Disconnect")
            << QStringLiteral("uint16:%1").arg(connId));
}

void SpotifyBackend::saveClientId(const QString &clientId)
{
    m_clientId = clientId.trimmed();
    saveOAuthState();
    emit authChanged();
}

void SpotifyBackend::renderQrCode(const QString &text)
{
    m_qrImage = QrCodeGen::encodeToImage(text, 6, 3);
    ++m_qrRevision;
}

void SpotifyBackend::startQrLogin()
{
    if (m_clientId.isEmpty()) {
        setStatus(QStringLiteral("Inicio de sesión no disponible"));
        return;
    }

    cancelQrLogin();

    m_oauthServer = new QTcpServer(this);
    if (!m_oauthServer->listen(QHostAddress::AnyIPv4, kOAuthPort)) {
        setStatus(QStringLiteral("No se pudo iniciar el servicio de acceso"));
        m_oauthServer->deleteLater();
        m_oauthServer = nullptr;
        return;
    }

    connect(m_oauthServer, &QTcpServer::newConnection, this, [this]() {
        while (QTcpSocket *sock = m_oauthServer->nextPendingConnection()) {
            connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
                const QByteArray req = sock->readAll();
                const int lineEnd = req.indexOf('\n');
                const QByteArray firstLine = lineEnd > 0 ? req.left(lineEnd) : req;
                const QList<QByteArray> parts = firstLine.split(' ');
                const QString path = parts.size() >= 2 ? QString::fromUtf8(parts.at(1)) : QString();
                if (path.startsWith(QStringLiteral("/go"))) {
                    const QByteArray redir =
                        "HTTP/1.1 302 Found\r\nLocation: " + m_qrUrl.toUtf8() +
                        "\r\nConnection: close\r\n\r\n";
                    sock->write(redir);
                    sock->flush();
                    sock->disconnectFromHost();
                    return;
                }
                QString code;
                if (!path.isEmpty()) {
                    const QUrl url(QStringLiteral("http://localhost") + path);
                    const QUrlQuery q(url);
                    code = q.queryItemValue(QStringLiteral("code"));
                }

                const QByteArray body =
                    "<!doctype html><html><body style='background:#0b1017;color:#edf4f3;"
                    "font-family:sans-serif;text-align:center;padding:48px'>"
                    "<h2 style='color:#1db954'>Spotify conectado a MediaNav</h2>"
                    "<p>Ya puedes cerrar esta pestana y volver a la pantalla del auto.</p>"
                    "</body></html>";
                const QByteArray resp =
                    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                    "Connection: close\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body;
                sock->write(resp);
                sock->flush();
                sock->disconnectFromHost();

                if (!code.isEmpty())
                    exchangeAuthCode(code);
            });
            connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        }
    });

    m_codeVerifier = generateCodeVerifier();
    const QByteArray digest = QCryptographicHash::hash(m_codeVerifier.toUtf8(), QCryptographicHash::Sha256);
    const QString challenge = QString::fromLatin1(digest.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));

    const QString ip = detectLanIpv4();
    const QString localCallback = QStringLiteral("http://%1:%2/callback").arg(ip).arg(kOAuthPort);
    m_redirectUri = QStringLiteral("https://projectbavn.github.io/com.projectbavn.spotify/callback.html");

    QUrl authUrl(QStringLiteral("https://accounts.spotify.com/authorize"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("client_id"), m_clientId);
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("redirect_uri"), m_redirectUri);
    query.addQueryItem(QStringLiteral("state"), localCallback);
    query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    query.addQueryItem(QStringLiteral("code_challenge"), challenge);
    query.addQueryItem(
        QStringLiteral("scope"),
        QStringLiteral("user-read-playback-state user-modify-playback-state "
                       "user-read-currently-playing playlist-read-private user-library-read"));
    authUrl.setQuery(query);

    m_qrUrl = authUrl.toString(QUrl::FullyEncoded);
    renderQrCode(QStringLiteral("http://%1:%2/go").arg(ip).arg(kOAuthPort));
    m_qrActive = true;
    setStatus(QStringLiteral("Escanea el QR desde tu celular"));
    emit qrChanged();
}

void SpotifyBackend::cancelQrLogin()
{
    if (m_oauthServer) {
        m_oauthServer->close();
        m_oauthServer->deleteLater();
        m_oauthServer = nullptr;
    }
    if (m_qrActive) {
        m_qrActive = false;
        emit qrChanged();
    }
}

void SpotifyBackend::exchangeAuthCode(const QString &code)
{
    cancelQrLogin();
    setStatus(QStringLiteral("Validando sesión…"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    form.addQueryItem(QStringLiteral("code"), code);
    form.addQueryItem(QStringLiteral("redirect_uri"), m_redirectUri);
    form.addQueryItem(QStringLiteral("code_verifier"), m_codeVerifier);

    QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://accounts.spotify.com/api/token")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

    QNetworkReply *reply = m_network->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray raw = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            setStatus(QStringLiteral("Error al iniciar sesión"));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        const QString access = obj.value(QStringLiteral("access_token")).toString();
        const QString refresh = obj.value(QStringLiteral("refresh_token")).toString();
        const int expiresIn = obj.value(QStringLiteral("expires_in")).toInt(3600);
        if (access.isEmpty()) {
            setStatus(QStringLiteral("No se pudo completar el inicio de sesión"));
            return;
        }
        m_accessToken = access;
        if (!refresh.isEmpty())
            m_refreshToken = refresh;
        m_tokenExpiresAt = QDateTime::currentMSecsSinceEpoch() / 1000 + expiresIn - 60;
        saveOAuthState();
        emit authChanged();
        setStatus(QStringLiteral("Sesión iniciada"));
        m_pollTimer.start();
        refreshAll();
    });
}

void SpotifyBackend::logout()
{
    cancelQrLogin();
    m_pollTimer.stop();
    m_accessToken.clear();
    m_refreshToken.clear();
    m_tokenExpiresAt = 0;
    m_userName.clear();
    m_playlists.clear();
    m_tracks.clear();
    m_viewingPlaylistTracks = false;
    saveOAuthState();
    emit authChanged();
    emit playlistsChanged();
    emit tracksChanged();
    setStatus(QStringLiteral("Sesión cerrada"));
}

void SpotifyBackend::ensureValidToken(const std::function<void()> &onReady)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    if (!m_accessToken.isEmpty() && now < m_tokenExpiresAt) {
        onReady();
        return;
    }
    if (m_refreshToken.isEmpty() || m_clientId.isEmpty())
        return;
    refreshAccessToken(onReady);
}

void SpotifyBackend::refreshAccessToken(const std::function<void()> &onReady)
{
    m_pendingAuthCallbacks.append(onReady);
    if (m_refreshingToken)
        return;
    m_refreshingToken = true;

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    form.addQueryItem(QStringLiteral("refresh_token"), m_refreshToken);

    QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://accounts.spotify.com/api/token")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

    QNetworkReply *reply = m_network->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_refreshingToken = false;
        const QByteArray raw = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        const auto callbacks = m_pendingAuthCallbacks;
        m_pendingAuthCallbacks.clear();

        if (err != QNetworkReply::NoError) {
            setStatus(QStringLiteral("No se pudo renovar sesión"));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        const QString access = obj.value(QStringLiteral("access_token")).toString();
        const QString refresh = obj.value(QStringLiteral("refresh_token")).toString();
        const int expiresIn = obj.value(QStringLiteral("expires_in")).toInt(3600);
        if (access.isEmpty())
            return;

        m_accessToken = access;
        if (!refresh.isEmpty())
            m_refreshToken = refresh;
        m_tokenExpiresAt = QDateTime::currentMSecsSinceEpoch() / 1000 + expiresIn - 60;
        saveOAuthState();
        emit authChanged();
        for (const auto &cb : callbacks)
            cb();
    });
}

void SpotifyBackend::refreshAll()
{
    if (!authenticated())
        return;
    refreshProfile();
    loadPlaylists();
    pollPlaybackState();
}

void SpotifyBackend::notifySurfaceShown()
{
    ++m_repaintTick;
    emit repaintTickChanged();
    if (authenticated())
        pollPlaybackState();
}

void SpotifyBackend::refreshProfile()
{
    ensureValidToken([this]() {
        QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://api.spotify.com/v1/me")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const QByteArray raw = reply->readAll();
            const QNetworkReply::NetworkError err = reply->error();
            const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            reply->deleteLater();
            if (err != QNetworkReply::NoError) {
                setStatus(httpStatus == 403
                              ? QStringLiteral("Sesión activa · Usa Spotify Connect desde tu celular")
                              : QStringLiteral("Sesión iniciada"));
                return;
            }
            const QJsonObject obj = QJsonDocument::fromJson(raw).object();
            QString name = obj.value(QStringLiteral("display_name")).toString();
            if (name.isEmpty())
                name = obj.value(QStringLiteral("id")).toString();
            if (!name.isEmpty()) {
                m_userName = name;
                saveOAuthState();
                emit authChanged();
                setStatus(QStringLiteral("Conectado como ") + m_userName);
            } else {
                setStatus(QStringLiteral("Sesión iniciada"));
            }
        });
    });
}

void SpotifyBackend::loadPlaylists()
{
    if (!authenticated())
        return;
    ensureValidToken([this]() {
        QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://api.spotify.com/v1/me/playlists?limit=25")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const QByteArray raw = reply->readAll();
            const QNetworkReply::NetworkError err = reply->error();
            reply->deleteLater();
            if (err != QNetworkReply::NoError)
                return;

            QVariantList list;
            QVariantMap liked;
            liked.insert(QStringLiteral("id"), QStringLiteral("__liked__"));
            liked.insert(QStringLiteral("name"), QStringLiteral("Tus me gusta"));
            liked.insert(QStringLiteral("subtitle"), QStringLiteral("Canciones guardadas"));
            liked.insert(QStringLiteral("imageUrl"), QString());
            liked.insert(QStringLiteral("contextUri"), QString());
            list.append(liked);

            const QJsonArray items = QJsonDocument::fromJson(raw).object().value(QStringLiteral("items")).toArray();
            for (const QJsonValue &v : items) {
                const QJsonObject pl = v.toObject();
                const int total = pl.value(QStringLiteral("tracks")).toObject().value(QStringLiteral("total")).toInt();
                QVariantMap row;
                row.insert(QStringLiteral("id"), pl.value(QStringLiteral("id")).toString());
                row.insert(QStringLiteral("name"), pl.value(QStringLiteral("name")).toString());
                row.insert(QStringLiteral("subtitle"), QStringLiteral("%1 canciones").arg(total));
                row.insert(QStringLiteral("imageUrl"), pickBestImageUrl(pl.value(QStringLiteral("images")).toArray()));
                row.insert(QStringLiteral("contextUri"), pl.value(QStringLiteral("uri")).toString());
                list.append(row);
            }
            m_playlists = list;
            emit playlistsChanged();
        });
    });
}

void SpotifyBackend::openPlaylist(const QString &playlistId, const QString &title)
{
    m_currentPlaylistTitle = title;
    m_currentContextUri = (playlistId == QStringLiteral("__liked__"))
                              ? QString()
                              : QStringLiteral("spotify:playlist:") + playlistId;
    m_viewingPlaylistTracks = true;
    m_tracks.clear();
    emit tracksChanged();

    ensureValidToken([this, playlistId]() {
        const QString urlStr = (playlistId == QStringLiteral("__liked__"))
                                   ? QStringLiteral("https://api.spotify.com/v1/me/tracks?limit=40")
                                   : QStringLiteral("https://api.spotify.com/v1/playlists/%1/tracks?limit=40").arg(playlistId);
        QNetworkRequest req = spotifyHttpsRequest(QUrl(urlStr));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const QByteArray raw = reply->readAll();
            const QNetworkReply::NetworkError err = reply->error();
            reply->deleteLater();
            if (err != QNetworkReply::NoError)
                return;

            QVariantList list;
            const QJsonArray items = QJsonDocument::fromJson(raw).object().value(QStringLiteral("items")).toArray();
            for (const QJsonValue &v : items) {
                const QJsonObject tr = v.toObject().value(QStringLiteral("track")).toObject();
                if (tr.isEmpty())
                    continue;
                const QJsonObject album = tr.value(QStringLiteral("album")).toObject();
                QVariantMap row;
                row.insert(QStringLiteral("uri"), tr.value(QStringLiteral("uri")).toString());
                row.insert(QStringLiteral("title"), tr.value(QStringLiteral("name")).toString());
                row.insert(QStringLiteral("artist"), joinArtists(tr.value(QStringLiteral("artists")).toArray()));
                row.insert(QStringLiteral("album"), album.value(QStringLiteral("name")).toString());
                row.insert(QStringLiteral("imageUrl"), pickBestImageUrl(album.value(QStringLiteral("images")).toArray()));
                row.insert(QStringLiteral("durationSec"), tr.value(QStringLiteral("duration_ms")).toInt() / 1000);
                list.append(row);
            }
            m_tracks = list;
            emit tracksChanged();
        });
    });
}

void SpotifyBackend::closePlaylist()
{
    m_viewingPlaylistTracks = false;
    m_currentContextUri.clear();
    emit tracksChanged();
}

void SpotifyBackend::search(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty() || !authenticated())
        return;

    m_currentPlaylistTitle = QStringLiteral("Resultados: ") + trimmed;
    m_currentContextUri.clear();
    m_viewingPlaylistTracks = true;
    emit tracksChanged();

    ensureValidToken([this, trimmed]() {
        QUrl url(QStringLiteral("https://api.spotify.com/v1/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), trimmed);
        q.addQueryItem(QStringLiteral("type"), QStringLiteral("track"));
        q.addQueryItem(QStringLiteral("limit"), QStringLiteral("20"));
        url.setQuery(q);

        QNetworkRequest req = spotifyHttpsRequest(url);
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const QByteArray raw = reply->readAll();
            const QNetworkReply::NetworkError err = reply->error();
            reply->deleteLater();
            if (err != QNetworkReply::NoError)
                return;

            QVariantList list;
            const QJsonArray items = QJsonDocument::fromJson(raw)
                                         .object()
                                         .value(QStringLiteral("tracks"))
                                         .toObject()
                                         .value(QStringLiteral("items"))
                                         .toArray();
            for (const QJsonValue &v : items) {
                const QJsonObject tr = v.toObject();
                const QJsonObject album = tr.value(QStringLiteral("album")).toObject();
                QVariantMap row;
                row.insert(QStringLiteral("uri"), tr.value(QStringLiteral("uri")).toString());
                row.insert(QStringLiteral("title"), tr.value(QStringLiteral("name")).toString());
                row.insert(QStringLiteral("artist"), joinArtists(tr.value(QStringLiteral("artists")).toArray()));
                row.insert(QStringLiteral("album"), album.value(QStringLiteral("name")).toString());
                row.insert(QStringLiteral("imageUrl"), pickBestImageUrl(album.value(QStringLiteral("images")).toArray()));
                row.insert(QStringLiteral("durationSec"), tr.value(QStringLiteral("duration_ms")).toInt() / 1000);
                list.append(row);
            }
            m_tracks = list;
            emit tracksChanged();
        });
    });
}

void SpotifyBackend::playTrack(int index)
{
    if (index < 0 || index >= m_tracks.size())
        return;
    const QVariantMap row = m_tracks.at(index).toMap();
    const QString uri = row.value(QStringLiteral("uri")).toString();
    if (uri.isEmpty())
        return;

    m_trackTitle = row.value(QStringLiteral("title")).toString();
    m_trackArtist = row.value(QStringLiteral("artist")).toString();
    m_trackAlbum = row.value(QStringLiteral("album")).toString();
    m_coverUrl = row.value(QStringLiteral("imageUrl")).toString();
    m_durationSec = row.value(QStringLiteral("durationSec")).toInt();
    m_positionSec = 0;
    m_playing = true;
    emit playbackChanged();

    resolveDeviceAndPlay(uri, m_currentContextUri);
}

void SpotifyBackend::resolveDeviceAndPlay(const QString &trackUri, const QString &contextUri)
{
    ensureValidToken([this, trackUri, contextUri]() {
        QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://api.spotify.com/v1/me/player/devices")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, trackUri, contextUri]() {
            const QByteArray raw = reply->readAll();
            reply->deleteLater();

            QString pickedId = m_deviceId;
            const QJsonArray devices = QJsonDocument::fromJson(raw).object().value(QStringLiteral("devices")).toArray();
            for (const QJsonValue &v : devices) {
                const QJsonObject dev = v.toObject();
                const QString name = dev.value(QStringLiteral("name")).toString();
                const QString id = dev.value(QStringLiteral("id")).toString();
                if (name == QStringLiteral("MediaNav") && !id.isEmpty()) {
                    pickedId = id;
                    break;
                }
                if (pickedId.isEmpty() && dev.value(QStringLiteral("is_active")).toBool() && !id.isEmpty())
                    pickedId = id;
            }
            if (pickedId.isEmpty() && !devices.isEmpty())
                pickedId = devices.first().toObject().value(QStringLiteral("id")).toString();

            if (!pickedId.isEmpty() && pickedId != m_deviceId) {
                m_deviceId = pickedId;
                saveOAuthState();
            }
            sendPlaybackBody(trackUri, contextUri, pickedId);
        });
    });
}

void SpotifyBackend::sendPlaybackBody(const QString &trackUri, const QString &contextUri, const QString &deviceId)
{
    QString urlStr = QStringLiteral("https://api.spotify.com/v1/me/player/play");
    if (!deviceId.isEmpty())
        urlStr += QStringLiteral("?device_id=") + deviceId;

    QJsonObject body;
    if (!contextUri.isEmpty()) {
        body.insert(QStringLiteral("context_uri"), contextUri);
        QJsonObject offset;
        offset.insert(QStringLiteral("uri"), trackUri);
        body.insert(QStringLiteral("offset"), offset);
    } else {
        QJsonArray uris;
        uris.append(trackUri);
        body.insert(QStringLiteral("uris"), uris);
    }

    QNetworkRequest req = spotifyHttpsRequest(QUrl(urlStr));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QNetworkReply *reply = m_network->put(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();
        if (err != QNetworkReply::NoError) {
            setStatus(QStringLiteral("Abre Spotify o activa MediaNav (Premium)"));
            return;
        }
        QTimer::singleShot(600, this, &SpotifyBackend::pollPlaybackState);
    });
}

void SpotifyBackend::sendPlayerCommand(const QString &method, const QString &endpoint)
{
    if (!authenticated())
        return;
    ensureValidToken([this, method, endpoint]() {
        QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://api.spotify.com/v1/me/player") + endpoint));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = nullptr;
        if (method == QStringLiteral("POST"))
            reply = m_network->post(req, QByteArray());
        else
            reply = m_network->put(req, QByteArray());

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            QTimer::singleShot(450, this, &SpotifyBackend::pollPlaybackState);
        });
    });
}

void SpotifyBackend::togglePlayPause()
{
    const bool nextState = !m_playing;
    m_playing = nextState;
    emit playbackChanged();
    sendPlayerCommand(QStringLiteral("PUT"), nextState ? QStringLiteral("/play") : QStringLiteral("/pause"));
}

void SpotifyBackend::nextTrack()
{
    sendPlayerCommand(QStringLiteral("POST"), QStringLiteral("/next"));
}

void SpotifyBackend::previousTrack()
{
    sendPlayerCommand(QStringLiteral("POST"), QStringLiteral("/previous"));
}

void SpotifyBackend::toggleShuffle()
{
    const bool nextShuffle = !m_shuffleOn;
    m_shuffleOn = nextShuffle;
    emit playbackChanged();
    sendPlayerCommand(QStringLiteral("PUT"),
                      nextShuffle ? QStringLiteral("/shuffle?state=true")
                                  : QStringLiteral("/shuffle?state=false"));
}

void SpotifyBackend::pollPlaybackState()
{
    if (!authenticated())
        return;
    ensureValidToken([this]() {
        QNetworkRequest req = spotifyHttpsRequest(QUrl(QStringLiteral("https://api.spotify.com/v1/me/player")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_accessToken.toUtf8());
        QNetworkReply *reply = m_network->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray raw = reply->readAll();
            reply->deleteLater();
            if (statusCode == 204 || raw.isEmpty())
                return;

            const QJsonObject obj = QJsonDocument::fromJson(raw).object();
            const QJsonObject item = obj.value(QStringLiteral("item")).toObject();
            if (item.isEmpty())
                return;

            m_playing = obj.value(QStringLiteral("is_playing")).toBool();
            m_shuffleOn = obj.value(QStringLiteral("shuffle_state")).toBool();
            m_positionSec = obj.value(QStringLiteral("progress_ms")).toInt() / 1000;
            m_durationSec = item.value(QStringLiteral("duration_ms")).toInt() / 1000;
            m_trackTitle = item.value(QStringLiteral("name")).toString();
            m_trackArtist = joinArtists(item.value(QStringLiteral("artists")).toArray());
            const QJsonObject album = item.value(QStringLiteral("album")).toObject();
            m_trackAlbum = album.value(QStringLiteral("name")).toString();
            m_coverUrl = pickBestImageUrl(album.value(QStringLiteral("images")).toArray());
            emit playbackChanged();
        });
    });
}
