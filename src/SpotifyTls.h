#pragma once

#include <QNetworkRequest>

class QNetworkAccessManager;

QNetworkRequest spotifyHttpsRequest(const QUrl &url);
void logSpotifyTlsErrors(QNetworkAccessManager &network);
