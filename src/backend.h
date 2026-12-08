#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "booklighting.h"
#include "search_engine.h"

// Owns the 604-page Madinah mushaf data, reading state, jump history,
// bookmarks, surah index, and omni-search. QML owns only presentation and animation.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap spread READ spread NOTIFY changed)
    Q_PROPERTY(QString pageLabel READ pageLabel NOTIFY changed)
    Q_PROPERTY(QString surahName READ surahName NOTIFY changed)
    Q_PROPERTY(QString surahArabic READ surahArabic NOTIFY changed)
    Q_PROPERTY(int juz READ juz NOTIFY changed)
    Q_PROPERTY(int page READ page NOTIFY changed)
    Q_PROPERTY(int totalPages READ totalPages CONSTANT)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(bool singlePage READ singlePage WRITE setSinglePage NOTIFY viewModeChanged)
    Q_PROPERTY(bool userSinglePage READ userSinglePage NOTIFY viewModeChanged)
    Q_PROPERTY(bool compactViewport READ compactViewport WRITE setCompactViewport NOTIFY viewModeChanged)
    Q_PROPERTY(bool tajweed READ tajweed WRITE setTajweed NOTIFY tajweedChanged)
    Q_PROPERTY(bool tajweedLegend READ tajweedLegend WRITE setTajweedLegend NOTIFY tajweedLegendChanged)
    Q_PROPERTY(bool paperTexture READ paperTexture WRITE setPaperTexture NOTIFY paperTextureChanged)
    Q_PROPERTY(double paperTextureIntensity READ paperTextureIntensity WRITE setPaperTextureIntensity NOTIFY paperTextureChanged)
    Q_PROPERTY(int lightDirection READ lightDirection WRITE setLightDirection NOTIFY lightingChanged)
    Q_PROPERTY(double lightAzimuth READ lightAzimuth WRITE setLightAzimuth NOTIFY lightingChanged)
    Q_PROPERTY(double lightElevation READ lightElevation WRITE setLightElevation NOTIFY lightingChanged)
    Q_PROPERTY(double lightTemperature READ lightTemperature WRITE setLightTemperature NOTIFY lightingChanged)
    Q_PROPERTY(double directIntensity READ directIntensity WRITE setDirectIntensity NOTIFY lightingChanged)
    Q_PROPERTY(double ambientFill READ ambientFill WRITE setAmbientFill NOTIFY lightingChanged)
    Q_PROPERTY(double shadowSoftness READ shadowSoftness WRITE setShadowSoftness NOTIFY lightingChanged)
    Q_PROPERTY(double shadowWarmth READ shadowWarmth WRITE setShadowWarmth NOTIFY lightingChanged)
    Q_PROPERTY(double spineDepth READ spineDepth WRITE setSpineDepth NOTIFY lightingChanged)
    Q_PROPERTY(double creaseDarkness READ creaseDarkness WRITE setCreaseDarkness NOTIFY lightingChanged)
    Q_PROPERTY(double interPageBounce READ interPageBounce WRITE setInterPageBounce NOTIFY lightingChanged)
    Q_PROPERTY(bool chiaroscuro READ chiaroscuro WRITE setChiaroscuro NOTIFY lightingChanged)
    Q_PROPERTY(double beamContrast READ beamContrast WRITE setBeamContrast NOTIFY lightingChanged)
    Q_PROPERTY(double beamWidth READ beamWidth WRITE setBeamWidth NOTIFY lightingChanged)
    Q_PROPERTY(double beamSoftness READ beamSoftness WRITE setBeamSoftness NOTIFY lightingChanged)
    Q_PROPERTY(double beamOffset READ beamOffset WRITE setBeamOffset NOTIFY lightingChanged)
    Q_PROPERTY(double paperSheen READ paperSheen WRITE setPaperSheen NOTIFY lightingChanged)
    Q_PROPERTY(int savedPaperMode READ savedPaperMode CONSTANT)
    Q_PROPERTY(QString selectedKey READ selectedKey NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectedVerse READ selectedVerse NOTIFY selectionChanged)
    Q_PROPERTY(QStringList bookmarkKeys READ bookmarkKeys NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantList bookmarkedPages READ bookmarkedPages NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantList surahs READ surahs CONSTANT)
    Q_PROPERTY(bool canJumpBack READ canJumpBack NOTIFY historyChanged)
    Q_PROPERTY(bool canJumpForward READ canJumpForward NOTIFY historyChanged)
    Q_PROPERTY(QString error READ error CONSTANT)

public:
    explicit Backend(const QString &dataPath = ":/data/mushaf.json",
                     const QString &stateDirectory = {}, QObject *parent = nullptr);
    ~Backend() override;

    QVariantMap spread() const;
    QString pageLabel() const;
    QString surahName() const;
    QString surahArabic() const;
    int juz() const;
    int page() const { return m_page; }
    int totalPages() const { return m_pages.size(); }
    double progress() const { return m_pages.isEmpty() ? 0.0 : double(m_page) / double(m_pages.size()); }
    bool singlePage() const { return m_singlePage || m_compactViewport; }
    bool userSinglePage() const { return m_singlePage; }
    bool compactViewport() const { return m_compactViewport; }
    void setSinglePage(bool single);
    void setCompactViewport(bool compact);
    bool tajweed() const { return m_tajweed; }
    void setTajweed(bool enabled);
    Q_INVOKABLE void toggleTajweed();
    bool tajweedLegend() const { return m_tajweedLegend; }
    void setTajweedLegend(bool enabled);
    Q_INVOKABLE void toggleTajweedLegend();
    bool paperTexture() const { return m_lighting.paperGrain > 0.005f; }
    void setPaperTexture(bool enabled);
    Q_INVOKABLE void togglePaperTexture();
    double paperTextureIntensity() const { return double(m_lighting.paperGrain); }
    void setPaperTextureIntensity(double intensity);
    int lightDirection() const { return m_lighting.direction; }
    void setLightDirection(int direction);
    double lightAzimuth() const { return double(m_lighting.azimuthDeg); }
    void setLightAzimuth(double deg);
    double lightElevation() const { return double(m_lighting.elevationDeg); }
    void setLightElevation(double deg);
    Q_INVOKABLE void setLightAngles(double azimuthDeg, double elevationDeg);
    double lightTemperature() const { return double(m_lighting.temperatureK); }
    void setLightTemperature(double kelvin);
    double directIntensity() const { return double(m_lighting.directIntensity); }
    void setDirectIntensity(double v);
    double ambientFill() const { return double(m_lighting.ambientFill); }
    void setAmbientFill(double v);
    double shadowSoftness() const { return double(m_lighting.shadowSoftness); }
    void setShadowSoftness(double v);
    double shadowWarmth() const { return double(m_lighting.shadowWarmth); }
    void setShadowWarmth(double v);
    double spineDepth() const { return double(m_lighting.spineDepth); }
    void setSpineDepth(double v);
    double creaseDarkness() const { return double(m_lighting.creaseDarkness); }
    void setCreaseDarkness(double v);
    double interPageBounce() const { return double(m_lighting.interPageBounce); }
    void setInterPageBounce(double v);
    bool chiaroscuro() const { return m_lighting.chiaroscuro; }
    void setChiaroscuro(bool enabled);
    Q_INVOKABLE void toggleChiaroscuro();
    double beamContrast() const { return double(m_lighting.beamContrast); }
    void setBeamContrast(double v);
    double beamWidth() const { return double(m_lighting.beamWidth); }
    void setBeamWidth(double v);
    double beamSoftness() const { return double(m_lighting.beamSoftness); }
    void setBeamSoftness(double v);
    double beamOffset() const { return double(m_lighting.beamOffset); }
    void setBeamOffset(double v);
    double paperSheen() const { return double(m_lighting.paperSheen); }
    void setPaperSheen(double v);
    Q_INVOKABLE void resetLightingDefaults();
    Q_INVOKABLE bool copyLightingPresetJson() const;
    const BookLighting::Config &lightingConfig() const { return m_lighting; }
    int savedPaperMode() const { return m_savedPaperMode; }
    Q_INVOKABLE void savePaperMode(int mode);
    QString stateDirectory() const { return m_stateDirectory; }
    QString savedTafsirSlug() const { return m_savedTafsirSlug; }
    int savedTafsirFontSize() const { return m_savedTafsirFontSize; }
    int savedAudioMode() const { return m_savedAudioMode; }
    QVariantMap savedShortcuts() const { return m_savedShortcuts; }
    QString savedLanguage() const { return m_savedLanguage; }
    void saveTafsirPrefs(const QString &slug, int fontSize);
    void saveAudioMode(int mode);
    void saveShortcuts(const QVariantMap &shortcuts);
    void saveLanguage(const QString &language);

    QString selectedKey() const { return m_selectedKey; }
    QVariantMap selectedVerse() const;
    Q_INVOKABLE QVariantMap verseData(const QString &key) const;
    Q_INVOKABLE int surahAyahCount(int surah) const;
    Q_INVOKABLE QString nextVerseKey(const QString &key) const;
    Q_INVOKABLE QString previousVerseKey(const QString &key) const;
    Q_INVOKABLE QString firstVisibleVerseKey() const;
    Q_INVOKABLE bool selectFirstVisibleVerse();
    QStringList bookmarkKeys() const { return m_bookmarkKeys; }
    QVariantList bookmarkedPages() const;
    QVariantList bookmarks() const;
    QVariantList surahs() const;
    bool canJumpBack() const { return m_jumpCursor > 0; }
    bool canJumpForward() const { return m_jumpCursor >= 0 && m_jumpCursor + 1 < m_jumpHistory.size(); }
    QString error() const { return m_error; }

    Q_INVOKABLE QVariantMap pageData(int page) const;
    Q_INVOKABLE int spreadStartFor(int page) const;
    Q_INVOKABLE void toggleViewMode();
    Q_INVOKABLE bool nextTurn();
    Q_INVOKABLE bool previousTurn();
    Q_INVOKABLE bool nextSurah();
    Q_INVOKABLE bool previousSurah();
    Q_INVOKABLE bool nextJuz();
    Q_INVOKABLE bool previousJuz();
    Q_INVOKABLE bool goToPage(int page, bool recordJump = true);
    Q_INVOKABLE bool goToSurah(int number);
    Q_INVOKABLE bool goToJuz(int juz);
    Q_INVOKABLE bool goToVerse(const QString &key);
    Q_INVOKABLE bool jumpBack();
    Q_INVOKABLE bool jumpForward();

    Q_INVOKABLE bool selectVerse(const QString &key);
    Q_INVOKABLE void selectNextVerse();
    Q_INVOKABLE void selectPreviousVerse();
    Q_INVOKABLE void clearSelection();

    Q_INVOKABLE bool toggleBookmark(const QString &key);
    Q_INVOKABLE bool isBookmarked(const QString &key) const;
    Q_INVOKABLE bool togglePageBookmark(int page);
    Q_INVOKABLE bool isPageBookmarked(int page) const;
    Q_INVOKABLE bool copyVerse(const QString &key);
    Q_INVOKABLE bool copyPage(int page);
    Q_INVOKABLE QString referenceForKey(const QString &key) const;
    Q_INVOKABLE QString arabicReferenceForKey(const QString &key) const;
    Q_INVOKABLE QVariantList search(const QString &query) const;
    Q_INVOKABLE QVariantList filterSurahs(const QString &query) const;
    Q_INVOKABLE QVariantList tajweedLegend(int paperMode) const;

signals:
    void changed();
    void turned(int fromPage, int toPage, int direction);
    void viewModeChanged();
    void tajweedChanged();
    void tajweedLegendChanged();
    void paperTextureChanged();
    void lightingChanged();
    void selectionChanged();
    void bookmarksChanged();
    void historyChanged();

private:
    struct Word {
        QString text;
        QString glyph;
        QString key;
        bool end = false;
    };
    struct Line {
        QString kind;
        QString text;
        int surah = 0;
        QVector<Word> words;
    };
    struct Page {
        int number = 0;
        int juz = 1;
        int surah = 0;
        QVector<Line> lines;
    };
    struct Surah {
        int number = 0;
        QString name;
        QString arabic;
        QString meaning;
        QString revelation;
        int ayahs = 0;
        int page = 1;
    };
    struct Verse {
        QString key;
        QString text;
        QString norm;
        QVector<int> map;
        int surah = 0;
        int ayah = 0;
        int page = 1;
        int juz = 1;
    };

    void load();
    void loadState();
    void saveNow();
    void scheduleSave();
    bool navigateTo(int targetPage, bool clearSelection, bool recordJump);
    void recordJumpPoint(int fromPage, int toPage);
    void setSelection(const QString &key);
    bool inVisibleView(int page) const;
    int firstPageOfJuz(int juz) const;
    QVariantMap pageMap(int number) const;
    QVariantMap verseMap(const Verse &verse) const;
    QVariantMap surahMap(const Surah &surah) const;
    QVariantMap surahResult(const Surah &surah) const;
    QVariantMap pageResult(int page) const;
    QVariantMap juzResult(int juz) const;
    QString snippetFor(const Verse &verse, int matchOrigPos = -1) const;
    const Surah &surahFor(int number) const;
    const Verse *verseFor(const QString &key) const;

    QString m_dataPath;
    QString m_stateDirectory;
    QVector<Page> m_pages;
    QVector<Surah> m_surahs;
    QVector<Verse> m_verses;
    QHash<QString, int> m_verseIndex;
    QVector<int> m_juzStartPages;
    QuranSearchEngine m_searchEngine;

    QString m_selectedKey;
    QStringList m_bookmarkKeys;
    QSet<QString> m_bookmarkSet;
    QList<int> m_bookmarkedPages;
    QSet<int> m_bookmarkedPageSet;

    QVector<int> m_jumpHistory;
    int m_jumpCursor = -1;

    QString m_error;
    int m_page = 1;
    bool m_singlePage = false;
    bool m_compactViewport = false;
    bool m_tajweed = false;
    bool m_tajweedLegend = false;
    bool m_tajweedLegendPreferred = true;
    BookLighting::Config m_lighting;
    int m_savedPaperMode = 0;
    QString m_savedTafsirSlug = QStringLiteral("ar-tafsir-muyassar");
    int m_savedTafsirFontSize = 18;
    int m_savedAudioMode = 0;
    QVariantMap m_savedShortcuts;
    QString m_savedLanguage;
    QTimer m_saveTimer;
};
