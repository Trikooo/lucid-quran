#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;
class Backend;

// On-demand Tafsir engine backed strictly by official verified sources:
// - Quran Foundation / Quran.com API v4 (api.qurancdn.com)
// - QuranEnc / Tafsir Center API v1 (quranenc.com)
// Never downloads anything at startup or bakes data into the app; caches
// downloaded chapters/ayahs atomically under <stateDir>/tafsir/ for instant offline reuse.
class TafsirManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList editions READ editions CONSTANT)
    Q_PROPERTY(QString activeSlug READ activeSlug WRITE selectEdition NOTIFY editionChanged)
    Q_PROPERTY(QVariantMap activeEdition READ activeEdition NOTIFY editionChanged)
    Q_PROPERTY(QString activeVerseKey READ activeVerseKey NOTIFY contentChanged)
    Q_PROPERTY(QString verseRangeLabel READ verseRangeLabel NOTIFY contentChanged)
    Q_PROPERTY(QString rawHtml READ rawHtml NOTIFY contentChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY contentChanged)
    Q_PROPERTY(QString error READ error NOTIFY contentChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY prefsChanged)
    Q_PROPERTY(qint64 cacheBytes READ cacheBytes NOTIFY cacheChanged)
    Q_PROPERTY(QString cacheSummary READ cacheSummary NOTIFY cacheChanged)

public:
    struct Edition {
        QString slug;
        int quranComId = 0;        // > 0 for Quran.com API v4
        QString quranEncKey;       // non-empty for QuranEnc API v1
        QString shortName;
        QString fullName;
        QString author;
        QString sourceLabel;
        bool rtl = true;
        bool perChapter = true;    // true for concise tafasir; false for encyclopedic (by_ayah + lookahead)
    };

    explicit TafsirManager(Backend *backend, const QString &cacheRootDir = {}, QObject *parent = nullptr);
    ~TafsirManager() override;

    QVariantList editions() const;
    QString activeSlug() const { return m_activeSlug; }
    QVariantMap activeEdition() const;
    QString activeVerseKey() const { return m_activeVerseKey; }
    QString verseRangeLabel() const { return m_verseRangeLabel; }
    QString rawHtml() const { return m_rawHtml; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    int fontSize() const { return m_fontSize; }
    qint64 cacheBytes() const { return m_cacheBytes; }
    QString cacheSummary() const;

    Q_INVOKABLE void loadForVerse(const QString &verseKey);
    Q_INVOKABLE void selectEdition(const QString &slug);
    Q_INVOKABLE void selectEditionByIndex(int index);
    Q_INVOKABLE void cycleEdition(int delta);
    Q_INVOKABLE void setFontSize(int px);
    Q_INVOKABLE void adjustFontSize(int delta);
    Q_INVOKABLE void retry();
    Q_INVOKABLE QString formattedHtml(bool isDark, int paperMode) const;
    Q_INVOKABLE bool copyCurrent(const QString &verseReference, const QString &verseArabic) const;
    Q_INVOKABLE bool isCachedForVerse(const QString &slug, const QString &verseKey) const;
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void refreshCacheStats();

    static QString formatSize(qint64 bytes);

signals:
    void editionChanged();
    void contentChanged();
    void prefsChanged();
    void cacheChanged();

private:
    struct CachedEntry {
        QString html;
        QString rangeLabel;
    };

    const Edition *editionForSlug(const QString &slug) const;
    QString chapterCachePath(const QString &slug, int surah) const;
    QString ayahCachePath(const QString &slug, const QString &verseKey) const;
    bool readChapterCache(const Edition &ed, int surah, const QString &verseKey, CachedEntry &out) const;
    bool readAyahCache(const Edition &ed, const QString &verseKey, CachedEntry &out) const;
    void saveChapterCache(const QString &slug, int surah, const QHash<QString, CachedEntry> &entries);
    void saveAyahCache(const QString &slug, const QString &verseKey, const CachedEntry &entry);

    void fetchChapter(const Edition &ed, int surah, const QString &targetVerseKey);
    void fetchAyah(const Edition &ed, const QString &verseKey, bool isPrefetch);
    void scheduleLookahead(const Edition &ed, const QString &verseKey);
    void abortActiveReply();

    static QString makeRangeLabel(const QStringList &verseKeys, bool rtl);
    static QString stripHtmlToPlain(const QString &html);
    static bool parseVerseKey(const QString &key, int &surah, int &ayah);

    Backend *m_backend = nullptr;
    QString m_cacheDir;
    QVector<Edition> m_editions;
    QString m_activeSlug;
    QString m_activeVerseKey;
    QString m_verseRangeLabel;
    QString m_rawHtml;
    bool m_loading = false;
    QString m_error;
    int m_fontSize = 18;
    qint64 m_cacheBytes = 0;

    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    QSet<QString> m_inFlightPrefetch;
};
