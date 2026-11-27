#pragma once

#include <QAudioOutput>
#include <QElapsedTimer>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>

class QNetworkReply;
class Backend;

// On-demand per-ayah audio recitation engine backed by official Quran Foundation CDN
// (verses.quran.foundation) with EveryAyah fallback mirror.
// Base reciter: Sheikh Muhammad Siddiq Al-Minshawi — Murattal (Hafs 'an 'Asim).
// Plays the selected ayah immediately (~200 ms) while caching the entire Surah in the
// background under <stateDir>/audio/minshawi-murattal/<SSS>/<AAA>.mp3 for instant offline replay.
class AudioEngine : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString currentKey READ currentKey NOTIFY stateChanged)
    Q_PROPERTY(QString currentReference READ currentReference NOTIFY stateChanged)
    Q_PROPERTY(QString currentArabicReference READ currentArabicReference NOTIFY stateChanged)
    Q_PROPERTY(QString reciterName READ reciterName NOTIFY stateChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY progressChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY progressChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(int playbackMode READ playbackMode WRITE setPlaybackMode NOTIFY modeChanged)
    Q_PROPERTY(QString playbackModeLabel READ playbackModeLabel NOTIFY modeChanged)
    Q_PROPERTY(bool cachingSurah READ cachingSurah NOTIFY surahCacheChanged)
    Q_PROPERTY(int cachingDone READ cachingDone NOTIFY surahCacheChanged)
    Q_PROPERTY(int cachingTotal READ cachingTotal NOTIFY surahCacheChanged)
    Q_PROPERTY(QString cachingSurahName READ cachingSurahName NOTIFY surahCacheChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(qint64 cacheBytes READ cacheBytes NOTIFY cacheChanged)
    Q_PROPERTY(QString cacheSummary READ cacheSummary NOTIFY cacheChanged)

public:
    enum PlaybackMode {
        SingleAyah = 0, // Play selected ayah once and stop (default)
        Continuous = 1, // Advance ayah-by-ayah seamlessly across pages
        RepeatAyah = 2  // Loop selected ayah for Hifz / Tajweed listening
    };
    Q_ENUM(PlaybackMode)

    explicit AudioEngine(Backend *backend, const QString &cacheRootDir = {}, QObject *parent = nullptr);
    ~AudioEngine() override;

    bool active() const { return m_active; }
    bool playing() const { return m_playing; }
    bool paused() const { return m_paused; }
    bool loading() const { return m_loading; }
    QString currentKey() const { return m_currentKey; }
    QString currentReference() const;
    QString currentArabicReference() const;
    QString reciterName() const { return tr("Al-Minshawi · Murattal"); }
    qint64 positionMs() const { return m_positionMs; }
    qint64 durationMs() const { return m_durationMs; }
    qreal progress() const { return (m_durationMs > 0) ? qBound(0.0, qreal(m_positionMs) / qreal(m_durationMs), 1.0) : 0.0; }
    int playbackMode() const { return m_playbackMode; }
    QString playbackModeLabel() const;
    bool cachingSurah() const { return m_cachingSurah > 0 && m_cachingDone < m_cachingTotal; }
    int cachingDone() const { return m_cachingDone; }
    int cachingTotal() const { return m_cachingTotal; }
    QString cachingSurahName() const { return m_cachingSurahName; }
    QString error() const { return m_error; }
    qint64 cacheBytes() const { return m_cacheBytes; }
    QString cacheSummary() const;

    Q_INVOKABLE void playVerse(const QString &key);
    Q_INVOKABLE void togglePlayPause(const QString &selectedKey = {});
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void playNextAyah();
    Q_INVOKABLE void playPreviousAyah();
    Q_INVOKABLE void setPlaybackMode(int mode);
    Q_INVOKABLE void cyclePlaybackMode();
    Q_INVOKABLE void seekFraction(qreal fraction);
    Q_INVOKABLE bool isVerseCached(const QString &key) const;
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void refreshCacheStats();

signals:
    void stateChanged();
    void progressChanged();
    void modeChanged();
    void surahCacheChanged();
    void cacheChanged();
    void versePlaybackStarted(const QString &key);

private:
    static bool parseVerseKey(const QString &key, int &surah, int &ayah);
    static qint64 estimateMp3DurationMs(const QString &filePath);
    QString ayahFilePath(int surah, int ayah) const;
    QString surahMarkerPath(int surah) const;
    QUrl primaryUrl(int surah, int ayah) const;
    QUrl fallbackUrl(int surah, int ayah) const;

    void startLocalPlayback(const QString &key, const QString &filePath);
    void fetchPriorityAyah(const QString &key, int surah, int ayah, bool useFallback);
    void startSurahCaching(int surah, int pivotAyah);
    void pumpSurahQueue();
    void downloadSurahAyah(int surah, int ayah, bool useFallback);
    void cancelSurahCaching();
    void abortPriorityReply();
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onPlaybackStateChanged(QMediaPlayer::PlaybackState state);
    void syncPlaybackProgress();

    Backend *m_backend = nullptr;
    QString m_cacheDir;
    QMediaPlayer m_player;
    QAudioOutput m_audioOut;
    QTimer m_progressTimer;
    QElapsedTimer m_wallClock;
    qint64 m_wallBaseMs = 0;
    QNetworkAccessManager m_nam;

    QPointer<QNetworkReply> m_priorityReply;
    QList<QPointer<QNetworkReply>> m_bgReplies;
    QQueue<int> m_bgQueue;
    QSet<int> m_bgInFlight;

    bool m_active = false;
    bool m_playing = false;
    bool m_paused = false;
    bool m_loading = false;
    QString m_currentKey;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    int m_playbackMode = SingleAyah;

    int m_cachingSurah = 0;
    int m_cachingDone = 0;
    int m_cachingTotal = 0;
    QString m_cachingSurahName;
    QString m_error;
    qint64 m_cacheBytes = 0;
};
