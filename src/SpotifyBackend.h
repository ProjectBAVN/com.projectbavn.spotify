#pragma once

#include <functional>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>

class QNetworkAccessManager;
class QTcpServer;

class SpotifyBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QString currentPlaylistTitle READ currentPlaylistTitle NOTIFY tracksChanged)
    Q_PROPERTY(bool viewingPlaylistTracks READ viewingPlaylistTracks NOTIFY tracksChanged)

    Q_PROPERTY(bool authenticated READ authenticated NOTIFY authChanged)
    Q_PROPERTY(bool hasClientId READ hasClientId NOTIFY authChanged)
    Q_PROPERTY(QString clientId READ clientId NOTIFY authChanged)
    Q_PROPERTY(QString userName READ userName NOTIFY authChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

    Q_PROPERTY(bool connectActive READ connectActive NOTIFY playbackChanged)
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY daemonChanged)
    Q_PROPERTY(bool daemonAvailable READ daemonAvailable NOTIFY daemonChanged)
    Q_PROPERTY(QString deviceName READ deviceName CONSTANT)

    Q_PROPERTY(bool playing READ playing NOTIFY playbackChanged)
    Q_PROPERTY(bool shuffleOn READ shuffleOn NOTIFY playbackChanged)
    Q_PROPERTY(QString trackTitle READ trackTitle NOTIFY playbackChanged)
    Q_PROPERTY(QString trackArtist READ trackArtist NOTIFY playbackChanged)
    Q_PROPERTY(QString trackAlbum READ trackAlbum NOTIFY playbackChanged)
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY playbackChanged)
    Q_PROPERTY(int durationSec READ durationSec NOTIFY playbackChanged)
    Q_PROPERTY(int positionSec READ positionSec NOTIFY playbackChanged)

    Q_PROPERTY(bool qrActive READ qrActive NOTIFY qrChanged)
    Q_PROPERTY(QString qrUrl READ qrUrl NOTIFY qrChanged)
    Q_PROPERTY(QString redirectUri READ redirectUri NOTIFY qrChanged)
    Q_PROPERTY(int qrRevision READ qrRevision NOTIFY qrChanged)
    Q_PROPERTY(int repaintTick READ repaintTick NOTIFY repaintTickChanged)

public:
    explicit SpotifyBackend(QObject *parent = 0);
    ~SpotifyBackend() override;

    QVariantList playlists() const { return m_playlists; }
    QVariantList tracks() const { return m_tracks; }
    QString currentPlaylistTitle() const { return m_currentPlaylistTitle; }
    bool viewingPlaylistTracks() const { return m_viewingPlaylistTracks; }

    bool authenticated() const { return !m_refreshToken.isEmpty() || !m_accessToken.isEmpty(); }
    bool hasClientId() const { return !m_clientId.isEmpty(); }
    QString clientId() const { return m_clientId; }
    QString userName() const { return m_userName; }
    QString statusText() const { return m_statusText; }

    bool connectActive() const { return m_connectActive; }
    bool daemonRunning() const { return m_daemonRunning; }
    bool daemonAvailable() const { return !m_librespotPath.isEmpty(); }
    QString deviceName() const { return QStringLiteral("MediaNav"); }

    bool playing() const { return m_playing; }
    bool shuffleOn() const { return m_shuffleOn; }
    QString trackTitle() const { return m_trackTitle; }
    QString trackArtist() const { return m_trackArtist; }
    QString trackAlbum() const { return m_trackAlbum; }
    QString coverUrl() const { return m_coverUrl; }
    int durationSec() const { return m_durationSec; }
    int positionSec() const { return m_positionSec; }

    bool qrActive() const { return m_qrActive; }
    QString qrUrl() const { return m_qrUrl; }
    QString redirectUri() const { return m_redirectUri; }
    int qrRevision() const { return m_qrRevision; }
    int repaintTick() const { return m_repaintTick; }

    QImage qrImage() const { return m_qrImage; }

    Q_INVOKABLE void startQrLogin();
    Q_INVOKABLE void cancelQrLogin();
    Q_INVOKABLE void logout();
    Q_INVOKABLE void saveClientId(const QString &clientId);

    Q_INVOKABLE void loadPlaylists();
    Q_INVOKABLE void openPlaylist(const QString &playlistId, const QString &title);
    Q_INVOKABLE void closePlaylist();
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void playTrack(int index);

    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void nextTrack();
    Q_INVOKABLE void previousTrack();
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void notifySurfaceShown();

signals:
    void playlistsChanged();
    void tracksChanged();
    void authChanged();
    void statusTextChanged();
    void daemonChanged();
    void playbackChanged();
    void qrChanged();
    void repaintTickChanged();

private:
    QString dataDir() const;
    QString oauthFilePath() const;
    QString cacheDirPath() const;
    void loadOAuthState();
    void saveOAuthState();
    void setStatus(const QString &text);

    void findAndStartDaemon();
    void startEventServer();
    void handleDaemonEvent(const QByteArray &payload);
    void acquireAudioFocus();
    void releaseAudioFocus();

    void ensureValidToken(const std::function<void()> &onReady);
    void refreshAccessToken(const std::function<void()> &onReady);
    void exchangeAuthCode(const QString &code);
    void refreshProfile();
    void pollPlaybackState();
    void resolveDeviceAndPlay(const QString &trackUri, const QString &contextUri);
    void sendPlayerCommand(const QString &method, const QString &endpoint);
    void sendPlaybackBody(const QString &trackUri, const QString &contextUri, const QString &deviceId);
    void renderQrCode(const QString &text);

    QNetworkAccessManager *m_network = nullptr;
    QTcpServer *m_eventServer = nullptr;
    QTcpServer *m_oauthServer = nullptr;
    QProcess *m_daemonProcess = nullptr;
    QTimer m_pollTimer;
    QTimer m_progressTimer;

    QString m_librespotPath;
    bool m_daemonRunning = false;
    bool m_connectActive = false;
    bool m_hasAudioHw = false;
    quint16 m_audioConnId = 0;

    QString m_clientId;
    QString m_accessToken;
    QString m_refreshToken;
    qint64 m_tokenExpiresAt = 0;
    QString m_userName;
    QString m_deviceId;
    QString m_statusText;

    QString m_codeVerifier;
    bool m_qrActive = false;
    QString m_qrUrl;
    QString m_redirectUri;
    QImage m_qrImage;
    int m_qrRevision = 0;
    int m_repaintTick = 0;

    QVariantList m_playlists;
    QVariantList m_tracks;
    QString m_currentPlaylistTitle;
    QString m_currentContextUri;
    bool m_viewingPlaylistTracks = false;

    bool m_playing = false;
    bool m_shuffleOn = false;
    QString m_trackTitle;
    QString m_trackArtist;
    QString m_trackAlbum;
    QString m_coverUrl;
    int m_durationSec = 0;
    int m_positionSec = 0;
    bool m_refreshingToken = false;
    QList<std::function<void()>> m_pendingAuthCallbacks;
};
