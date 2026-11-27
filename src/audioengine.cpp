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
constexpr int kMaxBulkAudio = 8;
constexpr qint64 kEstimatedFullAudioBytes = 1630LL * 1024LL * 1024LL; // ~1.6 GB (Al-Minshawi Murattal 128kbps, 6236 ayahs)

QNetworkRequest makeAudioRequest(const QUrl &url) {
    QNetworkRequest req(url);
    req.setTransferTimeout(kAudioTimeoutMs);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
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
        const qint64 d = m_player.duration();
        bool changed = false;
        if (d > 0 && d != m_durationMs) {
            m_durationMs = d;
            changed = true;
        }
        if (pos != m_positionMs) {
            m_positionMs = pos;
            changed = true;
        }
        if (changed)
            emit progressChanged();
    });
    connect(&m_player, &QMediaPlayer::durationChanged, this, [this](qint64 dur) {
        if (dur > 0 && dur != m_durationMs) {
            m_durationMs = dur;
            emit progressChanged();
        }
    });
    m_progressTimer.setInterval(50);
    connect(&m_progressTimer, &QTimer::timeout, this, &AudioEngine::syncPlaybackProgress);
    m_dlSpeedTimer.setInterval(250);
    connect(&m_dlSpeedTimer, &QTimer::timeout, this, &AudioEngine::updateBulkSpeedTick);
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
    cancelOfflineDownload();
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

qint64 AudioEngine::estimateMp3DurationMs(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const qint64 fileSize = f.size();
    if (fileSize <= 0)
        return 0;

    // Skip optional ID3v2 header to inspect the first MPEG audio frame for bitrate.
    qint64 offset = 0;
    const QByteArray head = f.read(qMin<qint64>(fileSize, 4096));
    if (head.size() >= 10 && head[0] == 'I' && head[1] == 'D' && head[2] == '3') {
        const qint64 tagSize = ((qint64(uchar(head[6])) & 0x7F) << 21)
                             | ((qint64(uchar(head[7])) & 0x7F) << 14)
                             | ((qint64(uchar(head[8])) & 0x7F) << 7)
                             |  (qint64(uchar(head[9])) & 0x7F);
        offset = 10 + tagSize;
    }

    int bitrateKbps = 128; // Minshawi Murattal default CBR bitrate
    QByteArray probe;
    if (offset < fileSize && f.seek(offset))
        probe = f.read(qMin<qint64>(fileSize - offset, 2048));
    static constexpr int kBitratesMpeg1L3[16] = {
        0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0
    };
    static constexpr int kBitratesMpeg2L3[16] = {
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0
    };
    for (int i = 0; i + 4 <= probe.size(); ++i) {
        const uchar b0 = uchar(probe[i]);
        const uchar b1 = uchar(probe[i + 1]);
        const uchar b2 = uchar(probe[i + 2]);
        if (b0 == 0xFF && (b1 & 0xE0) == 0xE0) {
            const int version = (b1 >> 3) & 0x03;
            const int layer = (b1 >> 1) & 0x03;
            const int brIdx = (b2 >> 4) & 0x0F;
            if (layer == 1 && brIdx > 0 && brIdx < 15) {
                const int br = (version == 3) ? kBitratesMpeg1L3[brIdx] : kBitratesMpeg2L3[brIdx];
                if (br > 0) {
                    bitrateKbps = br;
                    break;
                }
            }
        }
    }

    const qint64 audioBytes = qMax<qint64>(0, fileSize - offset);
    return (audioBytes * 8) / qMax(1, bitrateKbps);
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

QString AudioEngine::currentArabicReference() const {
    if (m_currentKey.isEmpty())
        return {};
    return m_backend ? m_backend->arabicReferenceForKey(m_currentKey) : m_currentKey;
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
        m_wallBaseMs = m_positionMs;
        m_wallClock.restart();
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
    m_progressTimer.stop();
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
    m_wallBaseMs = target;
    m_wallClock.restart();
    m_positionMs = target;
    m_player.setPosition(target);
    emit progressChanged();
}

void AudioEngine::startLocalPlayback(const QString &key, const QString &filePath) {
    const QUrl url = QUrl::fromLocalFile(filePath);
    // Reset source cleanly if replaying the exact same file so Qt Multimedia resets position & signals.
    if (m_player.source() == url)
        m_player.setSource(QUrl());
    m_player.setSource(url);
    m_positionMs = 0;
    m_wallBaseMs = 0;
    m_wallClock.restart();
    m_durationMs = estimateMp3DurationMs(filePath);
    if (m_player.duration() > 0)
        m_durationMs = m_player.duration();
    m_player.play();
    m_playing = true;
    m_paused = false;
    m_progressTimer.start();
    emit progressChanged();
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

void AudioEngine::syncPlaybackProgress() {
    if (!m_active) {
        m_progressTimer.stop();
        return;
    }
    const qint64 d = m_player.duration();
    qint64 p = m_player.position();
    bool changed = false;
    if (d > 0 && d != m_durationMs) {
        m_durationMs = d;
        changed = true;
    }
    // If the audio backend hasn't emitted a non-zero position yet while actively playing,
    // advance smoothly using wall-clock time synchronized to play/pause/seek.
    if (p <= 0 && m_playing && m_durationMs > 0 && m_wallClock.isValid()) {
        p = qMin(m_durationMs, m_wallBaseMs + m_wallClock.elapsed());
    } else if (p > 0) {
        m_wallBaseMs = p;
        m_wallClock.restart();
    }
    if (p >= 0 && p != m_positionMs) {
        m_positionMs = p;
        changed = true;
    }
    if (changed)
        emit progressChanged();
}

void AudioEngine::onPlaybackStateChanged(QMediaPlayer::PlaybackState state) {
    const bool nowPlaying = (state == QMediaPlayer::PlayingState);
    const bool nowPaused = (state == QMediaPlayer::PausedState);
    if (nowPlaying) {
        m_wallBaseMs = m_positionMs;
        m_wallClock.restart();
        if (!m_progressTimer.isActive())
            m_progressTimer.start();
        syncPlaybackProgress();
    } else {
        m_wallBaseMs = m_positionMs;
        m_progressTimer.stop();
    }
    if (nowPlaying != m_playing || nowPaused != m_paused) {
        m_playing = nowPlaying;
        m_paused = nowPaused;
        emit stateChanged();
    }
}

void AudioEngine::onMediaStatusChanged(QMediaPlayer::MediaStatus status) {
    if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
        syncPlaybackProgress();
        return;
    }
    if (status != QMediaPlayer::EndOfMedia || !m_active || m_loading)
        return;

    if (m_playbackMode == RepeatAyah) {
        m_wallBaseMs = 0;
        m_wallClock.restart();
        m_positionMs = 0;
        m_player.setPosition(0);
        m_player.play();
        emit progressChanged();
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
    cancelOfflineDownload();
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
    int ayahs = 0;
    if (!m_cacheDir.isEmpty() && QDir(m_cacheDir).exists()) {
        QDirIterator it(m_cacheDir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            total += fi.size();
            if (fi.fileName().endsWith(QLatin1String(".mp3")) && fi.size() > 1024)
                ayahs++;
        }
    }
    if (total != m_cacheBytes || ayahs != m_cachedAyahCount) {
        m_cacheBytes = total;
        m_cachedAyahCount = qMin(6236, ayahs);
        emit cacheChanged();
    }
}

QString AudioEngine::cacheSummary() const {
    return TafsirManager::formatSize(m_cacheBytes);
}

QString AudioEngine::estimatedOfflineSize() const {
    if (offlineComplete())
        return cacheSummary();
    const qint64 rem = qMax<qint64>(1024 * 1024, (kEstimatedFullAudioBytes * (6236 - m_cachedAyahCount)) / 6236);
    return QStringLiteral("~%1").arg(TafsirManager::formatSize(rem));
}

QString AudioEngine::bulkSpeedLabel() const {
    return TafsirManager::formatSpeed(m_dlSpeedBps);
}

QString AudioEngine::bulkEtaLabel() const {
    return TafsirManager::formatEta(m_dlEtaSec);
}

void AudioEngine::downloadAllOffline() {
    if (m_dlActive || m_cacheDir.isEmpty() || !m_backend)
        return;

    m_dlQueue.clear();
    m_dlError.clear();
    m_dlFailures = 0;
    m_dlTotal = 6236;
    m_dlDone = 0;
    m_dlBytesReceived = 0;
    m_dlWindowBytes = 0;
    m_dlSpeedBps = 0.0;
    m_dlEtaSec = -1;

    // Resume-friendly: skip every ayah already cached on disk!
    for (int s = 1; s <= 114; ++s) {
        const int count = m_backend->surahAyahCount(s);
        for (int a = 1; a <= count; ++a) {
            const QFileInfo fi(ayahFilePath(s, a));
            if (fi.exists() && fi.size() > 1024)
                m_dlDone++;
            else
                m_dlQueue.enqueue({s, a});
        }
    }

    if (m_dlQueue.isEmpty()) {
        refreshCacheStats();
        emit bulkDownloadChanged();
        return;
    }

    m_dlActive = true;
    m_dlSpeedClock.restart();
    m_dlSpeedTimer.start();
    emit bulkDownloadChanged();
    pumpBulkQueue();
}

void AudioEngine::cancelOfflineDownload() {
    m_dlSpeedTimer.stop();
    m_dlQueue.clear();
    const QList<QPointer<QNetworkReply>> replies = m_dlReplies;
    m_dlReplies.clear();
    m_dlReplyLastBytes.clear();
    for (const QPointer<QNetworkReply> &rp : replies) {
        if (rp) {
            rp->abort();
            rp->deleteLater();
        }
    }
    const bool wasActive = m_dlActive;
    m_dlActive = false;
    m_dlSpeedBps = 0.0;
    m_dlEtaSec = -1;
    if (wasActive) {
        refreshCacheStats();
        emit bulkDownloadChanged();
    }
}

void AudioEngine::pumpBulkQueue() {
    if (!m_dlActive)
        return;
    while (m_dlReplies.size() < kMaxBulkAudio && !m_dlQueue.isEmpty()) {
        const auto next = m_dlQueue.dequeue();
        downloadBulkAyah(next.first, next.second, false);
    }
    if (m_dlReplies.isEmpty() && m_dlQueue.isEmpty()) {
        m_dlActive = false;
        m_dlSpeedTimer.stop();
        m_dlSpeedBps = 0.0;
        m_dlEtaSec = 0;
        refreshCacheStats();
        emit bulkDownloadChanged();
    }
}

void AudioEngine::downloadBulkAyah(int surah, int ayah, bool useFallback) {
    const QUrl url = useFallback ? fallbackUrl(surah, ayah) : primaryUrl(surah, ayah);
    QNetworkReply *reply = m_nam.get(makeAudioRequest(url));
    m_dlReplies.append(reply);
    m_dlReplyLastBytes.insert(reply, 0);

    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64) {
        if (!m_dlActive || !m_dlReplyLastBytes.contains(reply))
            return;
        const qint64 prev = m_dlReplyLastBytes.value(reply, 0);
        const qint64 delta = qMax<qint64>(0, received - prev);
        m_dlReplyLastBytes.insert(reply, received);
        m_dlBytesReceived += delta;
        m_dlWindowBytes += delta;
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, surah, ayah, useFallback]() {
        m_dlReplies.removeAll(reply);
        const qint64 lastTracked = m_dlReplyLastBytes.take(reply);
        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray bytes = (netErr == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (!m_dlActive)
            return;

        if (bytes.size() > lastTracked) {
            const qint64 delta = bytes.size() - lastTracked;
            m_dlBytesReceived += delta;
            m_dlWindowBytes += delta;
        }

        if (netErr != QNetworkReply::NoError || bytes.size() < 1024) {
            if (!useFallback) {
                downloadBulkAyah(surah, ayah, true);
                return;
            }
            m_dlFailures++;
            if (m_dlFailures >= 8) {
                m_dlError = tr("Download paused — check your connection and resume.");
                cancelOfflineDownload();
                return;
            }
            pumpBulkQueue();
            return;
        }

        m_dlFailures = 0;
        const QString dest = ayahFilePath(surah, ayah);
        QDir().mkpath(QFileInfo(dest).absolutePath());
        QSaveFile f(dest);
        if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit()) {
            m_dlDone = qMin(m_dlTotal, m_dlDone + 1);
            m_cachedAyahCount = qMax(m_cachedAyahCount, m_dlDone);
            m_cacheBytes += bytes.size();
            if ((m_dlDone % 25) == 0)
                emit cacheChanged();
        }
        emit bulkDownloadChanged();
        pumpBulkQueue();
    });
}

void AudioEngine::updateBulkSpeedTick() {
    if (!m_dlActive)
        return;
    const qint64 elapsedMs = qMax<qint64>(50, m_dlSpeedClock.restart());
    const double instBps = (double(m_dlWindowBytes) * 1000.0) / double(elapsedMs);
    m_dlWindowBytes = 0;
    m_dlSpeedBps = (m_dlSpeedBps <= 1.0) ? instBps : (m_dlSpeedBps * 0.65 + instBps * 0.35);

    if (m_dlSpeedBps > 1024.0 && m_dlTotal > m_dlDone) {
        const double avgPerAyah = double(kEstimatedFullAudioBytes) / 6236.0;
        const double remBytes = avgPerAyah * double(m_dlTotal - m_dlDone);
        m_dlEtaSec = qMax(1, qRound(remBytes / m_dlSpeedBps));
    } else {
        m_dlEtaSec = -1;
    }
    emit bulkDownloadChanged();
}
