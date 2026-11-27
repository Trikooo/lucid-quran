#include "audioengine.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>

#include "backend.h"
#include "tafsirmanager.h"

namespace {

constexpr int kAudioTimeoutMs = 20000;
constexpr int kMaxBgDownloads = 2;

QNetworkRequest makeAudioRequest(const QUrl &url) {
    QNetworkRequest req(url);
    req.setTransferTimeout(kAudioTimeoutMs);
    req.setRawHeader("User-Agent", "QuranDesktopMushaf/1.0");
    return req;
}

} // namespace

AudioEngine::AudioEngine(Backend *backend, const QString &cacheRootDir, QObject *parent)
    : QObject(parent),
      m_backend(backend) {
    const QString baseDir = !cacheRootDir.isEmpty()
        ? cacheRootDir
        : (m_backend ? m_backend->stateDirectory() : QString());
    if (!baseDir.isEmpty())
        m_cacheDir = baseDir + QStringLiteral("/audio/minshawi-murattal");

    if (m_backend)
        m_playbackMode = qBound(0, m_backend->savedAudioMode(), 2);

    m_audioOut.setVolume(1.0f);
    m_player.setAudioOutput(&m_audioOut);

    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, &AudioEngine::onMediaStatusChanged);
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, &AudioEngine::onPlaybackStateChanged);
    connect(&m_player, &QMediaPlayer::positionChanged, this, [this](qint64 pos) {
        if (pos != m_positionMs) {
            m_positionMs = pos;
            emit progressChanged();
        }
    });
    connect(&m_player, &QMediaPlayer::durationChanged, this, [this](qint64 dur) {
        if (dur != m_durationMs) {
            m_durationMs = dur;
            emit progressChanged();
        }
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &msg) {
        if (m_active && !m_loading) {
            m_error = msg.isEmpty() ? tr("Audio playback error") : msg;
            m_playing = false;
            m_paused = false;
            emit stateChanged();
        }
    });

    refreshCacheStats();
}

AudioEngine::~AudioEngine() {
    abortPriorityReply();
    cancelSurahCaching();
    m_player.stop();
}

bool AudioEngine::parseVerseKey(const QString &key, int &surah, int &ayah) {
    const int colon = key.indexOf(QLatin1Char(':'));
    if (colon <= 0)
        return false;
    bool ok1 = false, ok2 = false;
    surah = key.left(colon).toInt(&ok1);
    ayah = key.mid(colon + 1).toInt(&ok2);
    return ok1 && ok2 && surah >= 1 && surah <= 114 && ayah >= 1;
}

QString AudioEngine::ayahFilePath(int surah, int ayah) const {
    return QStringLiteral("%1/%2/%3.mp3")
        .arg(m_cacheDir)
        .arg(surah, 3, 10, QLatin1Char('0'))
        .arg(ayah, 3, 10, QLatin1Char('0'));
}

QString AudioEngine::surahMarkerPath(int surah) const {
    return QStringLiteral("%1/%2/.complete")
        .arg(m_cacheDir)
        .arg(surah, 3, 10, QLatin1Char('0'));
}

QUrl AudioEngine::primaryUrl(int surah, int ayah) const {
    // Official Quran Foundation CDN: Muhammad Siddiq al-Minshawi — Murattal (Hafs 'an 'Asim).
    return QUrl(QStringLiteral("https://verses.quran.foundation/Minshawi/Murattal/mp3/%1%2.mp3")
                    .arg(surah, 3, 10, QLatin1Char('0'))
                    .arg(ayah, 3, 10, QLatin1Char('0')));
}

QUrl AudioEngine::fallbackUrl(int surah, int ayah) const {
    // Official EveryAyah mirror (same Sheikh Al-Minshawi Murattal 128kbps Hafs recitation).
    return QUrl(QStringLiteral("https://everyayah.com/data/Minshawy_Murattal_128kbps/%1%2.mp3")
                    .arg(surah, 3, 10, QLatin1Char('0'))
                    .arg(ayah, 3, 10, QLatin1Char('0')));
}

QString AudioEngine::currentReference() const {
    if (m_currentKey.isEmpty())
        return {};
    return m_backend ? m_backend->referenceForKey(m_currentKey) : m_currentKey;
}

QString AudioEngine::playbackModeLabel() const {
    switch (m_playbackMode) {
    case Continuous: return tr("Continuous");
    case RepeatAyah: return tr("Repeat");
    default:         return tr("Single Ayah");
    }
}

bool AudioEngine::isVerseCached(const QString &key) const {
    int s = 0, a = 0;
    if (m_cacheDir.isEmpty() || !parseVerseKey(key, s, a))
        return false;
    const QFileInfo fi(ayahFilePath(s, a));
    return fi.exists() && fi.size() > 1024;
}

void AudioEngine::abortPriorityReply() {
    if (m_priorityReply) {
        QNetworkReply *r = m_priorityReply;
        m_priorityReply = nullptr;
        r->abort();
        r->deleteLater();
    }
}

void AudioEngine::cancelSurahCaching() {
    m_bgQueue.clear();
    m_bgInFlight.clear();
    for (QPointer<QNetworkReply> &rp : m_bgReplies) {
        if (rp) {
            rp->abort();
            rp->deleteLater();
        }
    }
    m_bgReplies.clear();
    if (m_cachingSurah != 0) {
        m_cachingSurah = 0;
        m_cachingDone = 0;
        m_cachingTotal = 0;
        m_cachingSurahName.clear();
        emit surahCacheChanged();
    }
}

void AudioEngine::playVerse(const QString &key) {
    int surah = 0, ayah = 0;
    if (!parseVerseKey(key, surah, ayah))
        return;

    abortPriorityReply();
    m_player.stop();
    m_currentKey = key;
    m_active = true;
    m_error.clear();
    m_positionMs = 0;
    m_durationMs = 0;
    emit progressChanged();

    // Always kick off on-demand Surah caching in the background (pivots cleanly if Surah changed!).
    startSurahCaching(surah, ayah);

    const QString localPath = ayahFilePath(surah, ayah);
    const QFileInfo fi(localPath);
    if (!m_cacheDir.isEmpty() && fi.exists() && fi.size() > 1024) {
        m_loading = false;
        startLocalPlayback(key, localPath);
        return;
    }

    // Priority-0 immediate fetch of the selected ayah so playback begins in ~200 ms!
    m_loading = true;
    m_playing = false;
    m_paused = false;
    emit stateChanged();
    fetchPriorityAyah(key, surah, ayah, false);
}

void AudioEngine::togglePlayPause(const QString &selectedKey) {
    // If user clicked Play on a DIFFERENT highlighted ayah than the currently loaded one, switch to it!
    if (!selectedKey.isEmpty() && selectedKey != m_currentKey) {
        playVerse(selectedKey);
        return;
    }

    if (m_active && m_playing) {
        pause();
        return;
    }
    if (m_active && m_paused && !m_loading) {
        m_player.play();
        return;
    }

    // Idle or finished: play the highlighted ayah, or resume currentKey, or auto-select first visible ayah.
    QString target = !selectedKey.isEmpty() ? selectedKey : m_currentKey;
    if (target.isEmpty() && m_backend)
        target = m_backend->firstVisibleVerseKey();
    if (!target.isEmpty())
        playVerse(target);
}

void AudioEngine::pause() {
    if (m_player.playbackState() == QMediaPlayer::PlayingState)
        m_player.pause();
}

void AudioEngine::stop() {
    abortPriorityReply();
    cancelSurahCaching();
    m_player.stop();
    m_active = false;
    m_playing = false;
    m_paused = false;
    m_loading = false;
    m_positionMs = 0;
    m_durationMs = 0;
    m_error.clear();
    emit progressChanged();
    emit stateChanged();
}

void AudioEngine::playNextAyah() {
    if (!m_backend || m_currentKey.isEmpty())
        return;
    const QString next = m_backend->nextVerseKey(m_currentKey);
    if (!next.isEmpty())
        playVerse(next);
}

void AudioEngine::playPreviousAyah() {
    if (!m_backend || m_currentKey.isEmpty())
        return;
    const QString prev = m_backend->previousVerseKey(m_currentKey);
    if (!prev.isEmpty())
        playVerse(prev);
}

void AudioEngine::setPlaybackMode(int mode) {
    const int clamped = qBound(0, mode, 2);
    if (clamped == m_playbackMode)
        return;
    m_playbackMode = clamped;
    if (m_backend)
        m_backend->saveAudioMode(m_playbackMode);
    emit modeChanged();
}

void AudioEngine::cyclePlaybackMode() {
    setPlaybackMode((m_playbackMode + 1) % 3);
}

void AudioEngine::seekFraction(qreal fraction) {
    if (m_durationMs <= 0)
        return;
    const qint64 target = qRound64(qBound(0.0, fraction, 1.0) * qreal(m_durationMs));
    m_player.setPosition(target);
}

void AudioEngine::startLocalPlayback(const QString &key, const QString &filePath) {
    m_player.setSource(QUrl::fromLocalFile(filePath));
    m_player.play();
    m_playing = true;
    m_paused = false;
    emit stateChanged();
    emit versePlaybackStarted(key);
}

void AudioEngine::fetchPriorityAyah(const QString &key, int surah, int ayah, bool useFallback) {
    const QUrl url = useFallback ? fallbackUrl(surah, ayah) : primaryUrl(surah, ayah);
    QNetworkReply *reply = m_nam.get(makeAudioRequest(url));
    m_priorityReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, key, surah, ayah, useFallback]() {
        const bool isCurrent = (m_priorityReply == reply);
        if (isCurrent)
            m_priorityReply = nullptr;

        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray bytes = (netErr == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (!isCurrent || !m_active || m_currentKey != key)
            return;

        if (netErr != QNetworkReply::NoError || bytes.size() < 1024) {
            if (!useFallback) {
                fetchPriorityAyah(key, surah, ayah, true);
                return;
            }
            m_loading = false;
            m_playing = false;
            m_paused = false;
            m_error = tr("Could not download recitation. Check your connection and try again.");
            emit stateChanged();
            return;
        }

        const QString dest = ayahFilePath(surah, ayah);
        QDir().mkpath(QFileInfo(dest).absolutePath());
        QSaveFile f(dest);
        if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit()) {
            refreshCacheStats();
            if (m_cachingSurah == surah) {
                // Update Surah caching counter cleanly.
                m_cachingDone = qMin(m_cachingTotal, m_cachingDone + 1);
                emit surahCacheChanged();
            }
            m_loading = false;
            startLocalPlayback(key, dest);
        } else {
            m_loading = false;
            m_error = tr("Could not save audio file to local cache.");
            emit stateChanged();
        }
    });
}

void AudioEngine::startSurahCaching(int surah, int pivotAyah) {
    if (m_cacheDir.isEmpty() || !m_backend)
        return;
    if (QFile::exists(surahMarkerPath(surah))) {
        if (m_cachingSurah != 0)
            cancelSurahCaching();
        return;
    }
    if (m_cachingSurah == surah)
        return;

    cancelSurahCaching();
    const int total = m_backend->surahAyahCount(surah);
    if (total <= 0)
        return;

    m_cachingSurah = surah;
    m_cachingTotal = total;
    m_cachingDone = 0;
    const QVariantMap vd = m_backend->verseData(QStringLiteral("%1:1").arg(surah));
    m_cachingSurahName = vd.value("surahName").toString();

    // Order download queue forward from pivotAyah+1..total first so continuous play is 100% gapless,
    // then wrap around 1..pivotAyah-1 to complete the Surah cache on disk!
    QList<int> order;
    order.reserve(total);
    for (int a = pivotAyah + 1; a <= total; ++a)
        order.append(a);
    for (int a = 1; a < pivotAyah; ++a)
        order.append(a);

    // Count already-cached ayahs (including pivotAyah if already on disk).
    if (QFileInfo(ayahFilePath(surah, pivotAyah)).size() > 1024)
        m_cachingDone++;

    for (const int a : order) {
        const QFileInfo fi(ayahFilePath(surah, a));
        if (fi.exists() && fi.size() > 1024)
            m_cachingDone++;
        else
            m_bgQueue.enqueue(a);
    }

    if (m_bgQueue.isEmpty() && m_cachingDone >= m_cachingTotal) {
        QDir().mkpath(QFileInfo(surahMarkerPath(surah)).absolutePath());
        QFile marker(surahMarkerPath(surah));
        if (marker.open(QIODevice::WriteOnly))
            marker.write("ok");
        m_cachingSurah = 0;
        m_cachingDone = 0;
        m_cachingTotal = 0;
        m_cachingSurahName.clear();
        emit surahCacheChanged();
        return;
    }

    emit surahCacheChanged();
    pumpSurahQueue();
}

void AudioEngine::pumpSurahQueue() {
    if (m_cachingSurah <= 0)
        return;
    while (m_bgInFlight.size() < kMaxBgDownloads && !m_bgQueue.isEmpty()) {
        const int ayah = m_bgQueue.dequeue();
        if (m_bgInFlight.contains(ayah))
            continue;
        const QFileInfo fi(ayahFilePath(m_cachingSurah, ayah));
        if (fi.exists() && fi.size() > 1024)
            continue;
        m_bgInFlight.insert(ayah);
        downloadSurahAyah(m_cachingSurah, ayah, false);
    }

    if (m_bgQueue.isEmpty() && m_bgInFlight.isEmpty() && m_cachingSurah > 0) {
        // Check if every ayah of the surah is now present on disk.
        bool allPresent = true;
        for (int a = 1; a <= m_cachingTotal; ++a) {
            if (QFileInfo(ayahFilePath(m_cachingSurah, a)).size() <= 1024) {
                allPresent = false;
                break;
            }
        }
        if (allPresent) {
            QDir().mkpath(QFileInfo(surahMarkerPath(m_cachingSurah)).absolutePath());
            QFile marker(surahMarkerPath(m_cachingSurah));
            if (marker.open(QIODevice::WriteOnly))
                marker.write("ok");
            m_cachingDone = m_cachingTotal;
            m_cachingSurah = 0;
            emit surahCacheChanged();
            refreshCacheStats();
        }
    }
}

void AudioEngine::downloadSurahAyah(int surah, int ayah, bool useFallback) {
    const QUrl url = useFallback ? fallbackUrl(surah, ayah) : primaryUrl(surah, ayah);
    QNetworkReply *reply = m_nam.get(makeAudioRequest(url));
    m_bgReplies.append(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply, surah, ayah, useFallback]() {
        m_bgReplies.removeAll(reply);
        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray bytes = (netErr == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (m_cachingSurah != surah)
            return;

        if (netErr != QNetworkReply::NoError || bytes.size() < 1024) {
            if (!useFallback) {
                downloadSurahAyah(surah, ayah, true);
                return;
            }
            m_bgInFlight.remove(ayah);
            pumpSurahQueue();
            return;
        }

        const QString dest = ayahFilePath(surah, ayah);
        QDir().mkpath(QFileInfo(dest).absolutePath());
        QSaveFile f(dest);
        if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit()) {
            m_cachingDone = qMin(m_cachingTotal, m_cachingDone + 1);
            emit surahCacheChanged();
        }
        m_bgInFlight.remove(ayah);
        pumpSurahQueue();
    });
}

void AudioEngine::onPlaybackStateChanged(QMediaPlayer::PlaybackState state) {
    const bool nowPlaying = (state == QMediaPlayer::PlayingState);
    const bool nowPaused = (state == QMediaPlayer::PausedState);
    if (nowPlaying != m_playing || nowPaused != m_paused) {
        m_playing = nowPlaying;
        m_paused = nowPaused;
        emit stateChanged();
    }
}

void AudioEngine::onMediaStatusChanged(QMediaPlayer::MediaStatus status) {
    if (status != QMediaPlayer::EndOfMedia || !m_active || m_loading)
        return;

    if (m_playbackMode == RepeatAyah) {
        m_player.setPosition(0);
        m_player.play();
        return;
    }

    if (m_playbackMode == Continuous && m_backend) {
        const QString next = m_backend->nextVerseKey(m_currentKey);
        if (!next.isEmpty()) {
            playVerse(next);
            return;
        }
    }

    // SingleAyah (default) or end of Quran: finish cleanly while keeping mini-player paused/ready for replay!
    m_playing = false;
    m_paused = false;
    m_positionMs = m_durationMs;
    emit progressChanged();
    emit stateChanged();
}

void AudioEngine::clearCache() {
    stop();
    if (m_cacheDir.isEmpty())
        return;
    QDir dir(m_cacheDir);
    if (dir.exists())
        dir.removeRecursively();
    refreshCacheStats();
}

void AudioEngine::refreshCacheStats() {
    qint64 total = 0;
    if (!m_cacheDir.isEmpty() && QDir(m_cacheDir).exists()) {
        QDirIterator it(m_cacheDir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
    }
    if (total != m_cacheBytes) {
        m_cacheBytes = total;
        emit cacheChanged();
    }
}

QString AudioEngine::cacheSummary() const {
    return TafsirManager::formatSize(m_cacheBytes);
}
