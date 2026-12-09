#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "audioengine.h"
#include "backend.h"
#include "bookcurlitem.h"
#include "keyrouter.h"
#include "tafsirmanager.h"
#include "theme.h"
#include "translator.h"
#include "updatemanager.h"

class QuranTests : public QObject {
    Q_OBJECT

private slots:
    void dataIntegrity();
    void spreadAndSingleNavigation();
    void surahAndJuzNavigation();
    void jumpHistory();
    void omniSearch();
    void surahFilter();
    void pageAndVerseBookmarksPersist();
    void tajweedLegendPersistence();
    void tafsirAndAudioOfflineCache();
    void selectionNavigation();
    void themeAndPaperPalettes();
    void themeFollowsHyprlandRounding();
    void translatorFollowsLanguage();
    void customShortcutsPersistenceAndCapture();
    void updaterVersionAndReleaseParsing();
    void qmlKeyboardFlipping();

private:
    static void writeFile(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }
};

void QuranTests::dataIntegrity()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());
    QCOMPARE(backend.error(), QString());
    QCOMPARE(backend.totalPages(), 604);
    QCOMPARE(backend.surahs().size(), 114);

    int headings = 0, basmalas = 0;
    QSet<QString> verseKeys;
    for (int p = 1; p <= 604; ++p) {
        const QVariantMap page = backend.pageData(p);
        QCOMPARE(page.value("number").toInt(), p);
        const QVariantList lines = page.value("lines").toList();
        QCOMPARE(lines.size(), 15);
        for (const QVariant &lv : lines) {
            const QVariantMap line = lv.toMap();
            const QString kind = line.value("kind").toString();
            if (kind == "heading") ++headings;
            else if (kind == "basmala") ++basmalas;
            else if (kind == "text") {
                for (const QVariant &wv : line.value("words").toList())
                    verseKeys.insert(wv.toMap().value("key").toString());
            }
        }
    }
    QCOMPARE(headings, 114);
    QCOMPARE(basmalas, 112);
    QCOMPARE(verseKeys.size(), 6236);
}

void QuranTests::spreadAndSingleNavigation()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());
    QSignalSpy turnedSpy(&backend, &Backend::turned);

    QCOMPARE(backend.page(), 1);
    QCOMPARE(backend.spread().value("pageLabel").toString(), QString("1–2"));
    QVERIFY(!backend.previousTurn());

    QVERIFY(backend.nextTurn());
    QCOMPARE(backend.page(), 3);
    QCOMPARE(turnedSpy.count(), 1);
    QCOMPARE(turnedSpy.last().at(2).toInt(), 1);

    QVERIFY(backend.previousTurn());
    QCOMPARE(backend.page(), 1);
    QCOMPARE(turnedSpy.last().at(2).toInt(), -1);

    // Single-page mode turns 1 page at a time.
    backend.toggleViewMode();
    QVERIFY(backend.singlePage());
    QCOMPARE(backend.spread().value("pageLabel").toString(), QString("1"));
    QVERIFY(backend.nextTurn());
    QCOMPARE(backend.page(), 2);
    QVERIFY(backend.nextTurn());
    QCOMPARE(backend.page(), 3);
    QVERIFY(backend.previousTurn());
    QCOMPARE(backend.page(), 2);
}

void QuranTests::surahAndJuzNavigation()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());

    QVERIFY(backend.goToSurah(18));
    QCOMPARE(backend.page(), 293);

    QVERIFY(backend.nextSurah());
    QCOMPARE(backend.page(), 305); // Surah 19 (Maryam)

    QVERIFY(backend.previousSurah());
    QCOMPARE(backend.page(), 293); // Back to Surah 18 (Al-Kahf)

    QVERIFY(backend.goToJuz(3));
    QCOMPARE(backend.page(), 42);
    QVERIFY(backend.nextJuz());
    QCOMPARE(backend.page(), 62); // Juz 4 starts on page 62
    QVERIFY(backend.previousJuz());
    QCOMPARE(backend.page(), 42); // Back to Juz 3
}

void QuranTests::jumpHistory()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());

    QVERIFY(!backend.canJumpBack());
    QVERIFY(backend.goToPage(42));
    QVERIFY(backend.goToSurah(18));
    QCOMPARE(backend.page(), 293);
    QVERIFY(backend.canJumpBack());

    QVERIFY(backend.jumpBack());
    QCOMPARE(backend.page(), 42);
    QVERIFY(backend.canJumpForward());

    QVERIFY(backend.jumpBack());
    QCOMPARE(backend.page(), 1);
    QVERIFY(!backend.canJumpBack());

    QVERIFY(backend.jumpForward());
    QCOMPARE(backend.page(), 42);
    QVERIFY(backend.jumpForward());
    QCOMPARE(backend.page(), 293);
    QVERIFY(!backend.canJumpForward());
}

void QuranTests::omniSearch()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());

    // Bare number jumps to page first, plus surah/juz if in range.
    const QVariantList bare = backend.search("18");
    QVERIFY(bare.size() >= 3);
    QCOMPARE(bare.at(0).toMap().value("kind").toString(), QString("page"));
    QCOMPARE(bare.at(0).toMap().value("page").toInt(), 18);
    QCOMPARE(bare.at(1).toMap().value("kind").toString(), QString("surah"));
    QCOMPARE(bare.at(2).toMap().value("kind").toString(), QString("juz"));

    // Shorthand jumps.
    QCOMPARE(backend.search("j3").first().toMap().value("page").toInt(), 42);
    QCOMPARE(backend.search("juz 30").first().toMap().value("kind").toString(), QString("juz"));
    QCOMPARE(backend.search("p42").first().toMap().value("page").toInt(), 42);
    QCOMPARE(backend.search("s18").first().toMap().value("page").toInt(), 293);

    // Verse reference & Arabic diacritic-insensitive search.
    const QVariantList ref = backend.search("2:255");
    QCOMPARE(ref.size(), 1);
    QCOMPARE(ref.first().toMap().value("page").toInt(), 42);

    const QVariantList ar = backend.search("الرحمن الرحيم");
    QVERIFY(ar.size() >= 2);
    // 1:3 ("ٱلرَّحْمَـٰنِ ٱلرَّحِيمِ") is an exact full-verse match, followed immediately by 1:1!
    QCOMPARE(ar.at(0).toMap().value("key").toString(), QString("1:3"));
    QCOMPARE(ar.at(1).toMap().value("key").toString(), QString("1:1"));

    const QVariantList scoped = backend.search("الله s:2 p:42");
    QVERIFY(!scoped.isEmpty());
    for (const QVariant &v : scoped)
        QCOMPARE(v.toMap().value("page").toInt(), 42);

    // Uthmani/Imla'i dual-orthography search: "بلاغ" MUST find Al-Ahqaf 46:35 ("بَلَٰغٌ")!
    const QVariantList balagh = backend.search(QStringLiteral("بلاغ"));
    QVERIFY(!balagh.isEmpty());
    bool found4635 = false;
    for (const QVariant &v : balagh) {
        if (v.toMap().value("key").toString() == QLatin1String("46:35"))
            found4635 = true;
    }
    QVERIFY(found4635);

    // Modern Imla'i spellings for dagger-alif Uthmani words: الصلاة, الكتاب, ابراهيم.
    QVERIFY(!backend.search(QStringLiteral("الصلاة")).isEmpty());
    QVERIFY(!backend.search(QStringLiteral("الكتاب")).isEmpty());
    QVERIFY(!backend.search(QStringLiteral("ابراهيم")).isEmpty());

    // Typo-tolerant Kite-style fuzzy verse search ("بلاخ" -> "بَلَٰغٌ", "ابراهم" -> "إِبْرَٰهِيمَ").
    QVERIFY(!backend.search(QStringLiteral("بلاخ")).isEmpty());
    QVERIFY(!backend.search(QStringLiteral("ابراهم")).isEmpty());

    // Arabic-Indic digit jump ("٢:٢٥٥" -> Ayat al-Kursi on page 42).
    const QVariantList arRef = backend.search(QStringLiteral("٢:٢٥٥"));
    QCOMPARE(arRef.size(), 1);
    QCOMPARE(arRef.first().toMap().value("key").toString(), QStringLiteral("2:255"));

    // Fuzzy surah matching with typos ("baqra" -> Al-Baqarah #2).
    const QVariantList fuzzySurah = backend.filterSurahs(QStringLiteral("baqra"));
    QVERIFY(!fuzzySurah.isEmpty());
    QCOMPARE(fuzzySurah.first().toMap().value("number").toInt(), 2);
}

void QuranTests::surahFilter()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());

    QCOMPARE(backend.filterSurahs("").size(), 114);
    const QVariantList kahf = backend.filterSurahs("kahf");
    QVERIFY(!kahf.isEmpty());
    QCOMPARE(kahf.first().toMap().value("number").toInt(), 18);

    const QVariantList arabic = backend.filterSurahs("يوسف");
    QVERIFY(!arabic.isEmpty());
    QCOMPARE(arabic.first().toMap().value("number").toInt(), 12);

    const QVariantList byNum = backend.filterSurahs("114");
    QCOMPARE(byNum.size(), 1);
    QCOMPARE(byNum.first().toMap().value("number").toInt(), 114);

    // Arabizi / Algerian / Maghrebi & Latin dialect variants in BOTH S (filterSurahs) and Ctrl+K (search)!
    const struct { const char *query; int expectedSurah; } kDialectCases[] = {
        { "fati7a",      1 },
        { "fati7ah",     1 },
        { "fatiha",      1 },
        { "fatihah",     1 },
        { "el fati7a",   1 },
        { "ba9ara",      2 },
        { "el ba9arah",  2 },
        { "3imran",      3 },
        { "ali 3imran",  3 },
        { "ma2ida",      5 },
        { "an3am",       6 },
        { "a3raf",       7 },
        { "ra3d",       13 },
        { "na7l",       16 },
        { "2isra",      17 },
        { "7aj",        22 },
        { "mu2minun",   23 },
        { "fur9an",     25 },
        { "cho3ara",    26 },
        { "3ankabout",  29 },
        { "lo9mane",    31 },
        { "yassine",    36 },
        { "zu5ruf",     43 },
        { "du5an",      44 },
        { "a79af",      46 },
        { "mo7amed",    47 },
        { "9af",        50 },
        { "ra7man",     55 },
        { "el ra7mane", 55 },
        { "wa9i3a",     56 },
        { "7adid",      57 },
        { "jomo3a",     62 },
        { "7a99a",      69 },
        { "nu7",        71 },
        { "3abasa",     80 },
        { "tari9",      86 },
        { "a3la",       87 },
        { "el chams",   91 },
        { "do7a",       93 },
        { "char7",      94 },
        { "3ala9",      96 },
        { "9adr",       97 },
        { "9ari3a",    101 },
        { "3asr",      103 },
        { "al 3asr",   103 },
        { "9oraych",   106 },
        { "ma3oun",    107 },
        { "ma3un",     107 },
        { "maun",      107 },
        { "tauba",       9 },
        { "kauthar",   108 },
        { "i5las",     112 },
        { "2i5las",    112 },
        { "fala9",     113 },
        { "el nas",    114 },
    };

    for (const auto &tc : kDialectCases) {
        const QString q = QString::fromUtf8(tc.query);
        const QVariantList sRes = backend.filterSurahs(q);
        QVERIFY2(!sRes.isEmpty(), qPrintable("filterSurahs empty for: " + q));
        QCOMPARE(sRes.first().toMap().value("number").toInt(), tc.expectedSurah);

        const QVariantList oRes = backend.search(q);
        QVERIFY2(!oRes.isEmpty(), qPrintable("omni search empty for: " + q));
        QCOMPARE(oRes.first().toMap().value("kind").toString(), QStringLiteral("surah"));
        QCOMPARE(oRes.first().toMap().value("surah").toInt(), tc.expectedSurah);
    }
}

void QuranTests::pageAndVerseBookmarksPersist()
{
    QTemporaryDir state;
    {
        Backend backend(":/data/mushaf.json", state.path());
        backend.goToPage(42);
        backend.setSinglePage(true);
        backend.savePaperMode(Theme::Night);
        QVERIFY(backend.togglePageBookmark(42));
        QVERIFY(backend.toggleBookmark("2:255"));
        QVERIFY(backend.isPageBookmarked(42));
        QVERIFY(backend.isBookmarked("2:255"));
        QCOMPARE(backend.bookmarks().size(), 2);
    }

    {
        Backend backend(":/data/mushaf.json", state.path());
        QCOMPARE(backend.page(), 42);
        QVERIFY(backend.singlePage());
        QCOMPARE(backend.savedPaperMode(), int(Theme::Night));
        QVERIFY(backend.isPageBookmarked(42));
        QVERIFY(backend.isBookmarked("2:255"));
        QCOMPARE(backend.bookmarks().size(), 2);
    }
}

void QuranTests::tafsirAndAudioOfflineCache()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());
    TafsirManager tafsir(&backend);
    AudioEngine audio(&backend);

    // Zero pre-downloaded data at startup!
    QCOMPARE(tafsir.cacheBytes(), qint64(0));
    QCOMPARE(audio.cacheBytes(), qint64(0));
    QCOMPARE(tafsir.editions().size(), 10);
    QCOMPARE(tafsir.activeSlug(), QStringLiteral("ar-tafsir-muyassar"));
    QCOMPARE(audio.playbackMode(), int(AudioEngine::SingleAyah));
    QVERIFY(audio.reciterName().contains(QStringLiteral("Minshawi")));

    // Seed an offline cached chapter for Al-Muyassar and verify instant cache hit + semantic HTML formatting.
    QVERIFY(QDir(state.path()).mkpath("tafsir/ar-tafsir-muyassar"));
    writeFile(state.path() + "/tafsir/ar-tafsir-muyassar/s001.json",
              R"({"slug":"ar-tafsir-muyassar","surah":1,"entries":{"1:1":{"html":"<p><span class=\"green\">(الله)</span> اسم جليل.</p>"}}})");
    tafsir.refreshCacheStats();
    QVERIFY(tafsir.cacheBytes() > 0);
    QVERIFY(tafsir.isCachedForVerse("ar-tafsir-muyassar", "1:1"));

    tafsir.loadForVerse("1:1");
    QVERIFY(!tafsir.loading());
    QCOMPARE(tafsir.error(), QString());
    QVERIFY(tafsir.rawHtml().contains(QStringLiteral("اسم جليل")));
    const QString styledLight = tafsir.formattedHtml(false, 0);
    const QString styledNight = tafsir.formattedHtml(true, 1);
    QVERIFY(styledLight.contains(QStringLiteral("#865917")));
    QVERIFY(styledNight.contains(QStringLiteral("#e2bc6b")));

    // Edition & font size & audio mode persistence.
    tafsir.selectEdition("ar-tafsir-ibn-kathir");
    tafsir.setFontSize(21);
    audio.setPlaybackMode(AudioEngine::RepeatAyah);
    QCOMPARE(backend.savedTafsirSlug(), QStringLiteral("ar-tafsir-ibn-kathir"));
    QCOMPARE(backend.savedTafsirFontSize(), 21);
    QCOMPARE(backend.savedAudioMode(), int(AudioEngine::RepeatAyah));

    // Verify offline edition pre-download size estimates, per-edition surah count, speed/ETA formatters,
    // and Audio full-Quran size estimate before downloading!
    QCOMPARE(tafsir.offlineEditions().size(), 10);
    const QVariantMap firstEd = tafsir.offlineEditions().first().toMap();
    QVERIFY(firstEd.value("estimatedBytes").toLongLong() > 1000000);
    QVERIFY(firstEd.value("estimatedLabel").toString().startsWith("~"));
    QCOMPARE(firstEd.value("cachedSurahs").toInt(), 1);
    QVERIFY(!firstEd.value("isOffline").toBool());
    QVERIFY(firstEd.value("isPartial").toBool());
    QCOMPARE(TafsirManager::formatSize(1630LL * 1024LL * 1024LL), QStringLiteral("1.59 GB"));
    QCOMPARE(TafsirManager::formatSpeed(512 * 1024), QStringLiteral("512 KB/s"));
    QCOMPARE(TafsirManager::formatSpeed(3.5 * 1024 * 1024), QStringLiteral("3.5 MB/s"));
    QCOMPARE(TafsirManager::formatEta(45), QStringLiteral("~45s"));
    QCOMPARE(TafsirManager::formatEta(135), QStringLiteral("~2m 15s"));
    QVERIFY(audio.estimatedOfflineSize().contains(QStringLiteral("GB")));
    QVERIFY(!audio.offlineComplete());

    // Per-edition delete removes only that edition cleanly.
    tafsir.deleteEditionCache("ar-tafsir-muyassar");
    QCOMPARE(tafsir.cacheBytes(), qint64(0));
    QVERIFY(!tafsir.isCachedForVerse("ar-tafsir-muyassar", "1:1"));

    // Cache clearing removes downloaded files cleanly.
    tafsir.clearCache();
    QCOMPARE(tafsir.cacheBytes(), qint64(0));
    QVERIFY(!tafsir.isCachedForVerse("ar-tafsir-muyassar", "1:1"));
}

void QuranTests::selectionNavigation()
{
    QTemporaryDir state;
    Backend backend(":/data/mushaf.json", state.path());

    QVERIFY(backend.goToVerse("2:255"));
    QCOMPARE(backend.page(), 42);
    QCOMPARE(backend.selectedKey(), QString("2:255"));

    backend.selectNextVerse();
    QCOMPARE(backend.selectedKey(), QString("2:256"));
    backend.selectPreviousVerse();
    QCOMPARE(backend.selectedKey(), QString("2:255"));
    backend.clearSelection();
    QCOMPARE(backend.selectedKey(), QString());
}

void QuranTests::tajweedLegendPersistence()
{
    QTemporaryDir state;
    {
        Backend b(":/data/mushaf.json", state.path());
        QVERIFY(!b.tajweed());
        QVERIFY(!b.tajweedLegend());
        QVERIFY(b.paperTexture());
        QVERIFY(qAbs(b.paperTextureIntensity() - 0.40) < 0.01);
        QCOMPARE(b.lightDirection(), 0);
        QVERIFY(!b.chiaroscuro());
        QVERIFY(qAbs(b.lightTemperature() - 4900.0) < 1.0);
        QVERIFY(qAbs(b.shadowSoftness() - 1.0) < 0.01);
        QVERIFY(qAbs(b.spineDepth() - 1.50) < 0.01);

        // First time enabling Tajweed colors -> carved legend appears automatically!
        b.toggleTajweed();
        QVERIFY(b.tajweed());
        QVERIFY(b.tajweedLegend());

        // User turns legend OFF -> choice is remembered.
        b.toggleTajweedLegend();
        QVERIFY(b.tajweed());
        QVERIFY(!b.tajweedLegend());

        // Turning Tajweed OFF and back ON respects the user's OFF preference!
        b.toggleTajweed();
        QVERIFY(!b.tajweed());
        QVERIFY(!b.tajweedLegend());
        b.toggleTajweed();
        QVERIFY(b.tajweed());
        QVERIFY(!b.tajweedLegend());

        // User turns legend ON again -> turning Tajweed OFF hides legend automatically!
        b.toggleTajweedLegend();
        QVERIFY(b.tajweedLegend());
        b.toggleTajweed();
        QVERIFY(!b.tajweed());
        QVERIFY(!b.tajweedLegend());

        // Turning Tajweed back ON restores legend ON!
        b.toggleTajweed();
        QVERIFY(b.tajweed());
        QVERIFY(b.tajweedLegend());

        // Turn legend OFF and test persistence across reload.
        b.toggleTajweedLegend();
        QVERIFY(!b.tajweedLegend());
        b.setPaperTexture(false);
        b.setLightDirection(4);
        b.setChiaroscuro(false);
        b.setLightTemperature(3200.0);
        b.setShadowSoftness(0.15);
    }

    // Reopen persisted state: Tajweed ON, legend OFF (remembered), paperTexture OFF, TopRight, chiaroscuro OFF.
    {
        Backend b(":/data/mushaf.json", state.path());
        QVERIFY(b.tajweed());
        QVERIFY(!b.tajweedLegend());
        QVERIFY(!b.paperTexture());
        QVERIFY(b.paperTextureIntensity() < 0.01);
        QCOMPARE(b.lightDirection(), 4);
        QVERIFY(!b.chiaroscuro());
        QVERIFY(qAbs(b.lightTemperature() - 3200.0) < 1.0);
        QVERIFY(qAbs(b.shadowSoftness() - 0.15) < 0.01);

        // Set fractional paper grain intensity + custom 360° dome angles and verify persistence.
        b.setPaperTextureIntensity(0.45);
        QVERIFY(b.paperTexture());
        QVERIFY(qAbs(b.paperTextureIntensity() - 0.45) < 0.01);
        b.setLightAngles(145.0, 22.0);
        QCOMPARE(b.lightDirection(), -1);
        b.toggleChiaroscuro();
        QVERIFY(b.chiaroscuro());

        // Toggling colors OFF then ON still remembers user's OFF choice after restart!
        b.toggleTajweed();
        QVERIFY(!b.tajweed());
        QVERIFY(!b.tajweedLegend());
        b.toggleTajweed();
        QVERIFY(b.tajweed());
        QVERIFY(!b.tajweedLegend());
    }

    {
        Backend b(":/data/mushaf.json", state.path());
        QVERIFY(qAbs(b.paperTextureIntensity() - 0.45) < 0.01);
        QVERIFY(qAbs(b.lightAzimuth() - 145.0) < 0.5);
        QVERIFY(qAbs(b.lightElevation() - 22.0) < 0.5);
        QVERIFY(b.chiaroscuro());
        b.resetLightingDefaults();
        QCOMPARE(b.lightDirection(), 0);
        QVERIFY(!b.chiaroscuro());
        QVERIFY(qAbs(b.lightTemperature() - 4900.0) < 1.0);
        QVERIFY(qAbs(b.paperTextureIntensity() - 0.40) < 0.01);
        QVERIFY(qAbs(b.shadowSoftness() - 1.0) < 0.01);
        QVERIFY(qAbs(b.spineDepth() - 1.50) < 0.01);
    }
}

void QuranTests::themeAndPaperPalettes()
{
    QTemporaryDir dir;
    Theme theme(dir.path());
    QCOMPARE(theme.paperMode(), int(Theme::Cream));
    QVERIFY(!theme.isDark());
    QCOMPARE(theme.accent(), QString("#9e6f27"));
    QCOMPARE(theme.surface(), QString("#f7f1e3"));

    theme.cyclePaperMode();
    QCOMPARE(theme.paperMode(), int(Theme::Night));
    QVERIFY(theme.isDark());
    QCOMPARE(theme.accent(), QString("#d4a853"));
    QCOMPARE(theme.surface(), QString("#171920"));

    theme.cyclePaperMode();
    QCOMPARE(theme.paperMode(), int(Theme::Sepia));
    QVERIFY(!theme.isDark());
    QCOMPARE(theme.accent(), QString("#8f5f1e"));
    QCOMPARE(theme.surface(), QString("#ede2ca"));

    theme.cyclePaperMode();
    QCOMPARE(theme.paperMode(), int(Theme::Cream));

    // Unified app theme is independent of external Omarchy colors.toml files!
    QVERIFY(QDir(dir.path()).mkpath("theme"));
    writeFile(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#101218\"\n");
    Theme custom(dir.path());
    QCOMPARE(custom.accent(), QString("#9e6f27"));
    QCOMPARE(custom.surface(), QString("#f7f1e3"));
}

void QuranTests::themeFollowsHyprlandRounding()
{
    QTemporaryDir dir;
    const QString response = dir.filePath("response.json");
    const QString command = dir.filePath("hyprctl");
    writeFile(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
    QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    writeFile(response, "{\"int\":0}");

    Theme theme(dir.path(), nullptr, command);
    QCOMPARE(theme.radius(), 0);
    writeFile(response, "{\"int\":8}");
    QTRY_COMPARE(theme.radius(), 8);
}

void QuranTests::translatorFollowsLanguage()
{
    QTemporaryDir dir;
    Translator en(dir.path() + "/language", ":/i18n");
    QCOMPARE(en.language(), QString("en"));
    QCOMPARE(en.translate("Main", "%n verses", nullptr, 1), QString("%n verse"));

    writeFile(dir.path() + "/language", "ar\n");
    Translator ar(dir.path() + "/language", ":/i18n");
    QCOMPARE(ar.language(), QString("ar"));
    QCOMPARE(ar.translate("Main", "Surahs"), QString("السور"));
    QCOMPARE(ar.translate("Main", "%n verses", nullptr, 2), QString("آيتان"));

    writeFile(dir.path() + "/language", "da\n");
    Translator da(dir.path() + "/language", ":/i18n");
    QCOMPARE(da.language(), QString("da"));
    QCOMPARE(da.translate("Main", "Surahs"), QString("Suraer"));

    // Explicit UI language override (Arabic toggle in Settings) + Backend persistence.
    QVERIFY(!en.isArabic());
    QVERIFY(!en.isRtl());
    en.setArabic(true);
    QVERIFY(en.isArabic());
    QVERIFY(en.isRtl());
    QCOMPARE(en.language(), QString("ar"));
    QCOMPARE(en.translate("SettingsModal", "Settings"), QString("الإعدادات"));
    en.toggleArabic();
    QVERIFY(!en.isArabic());
    QVERIFY(!en.isRtl());
    QCOMPARE(en.language(), QString("en"));

    QTemporaryDir stateDir;
    {
        Backend b(":/data/mushaf.json", stateDir.path());
        QCOMPARE(b.savedLanguage(), QString());
        b.saveLanguage(QStringLiteral("ar"));
    }
    {
        Backend b(":/data/mushaf.json", stateDir.path());
        QCOMPARE(b.savedLanguage(), QStringLiteral("ar"));
    }
}

void QuranTests::customShortcutsPersistenceAndCapture()
{
    QTemporaryDir state;
    {
        Backend backend(":/data/mushaf.json", state.path());
        KeyRouter router;
        router.loadCustomBindings(backend.savedShortcuts());
        QVERIFY(!router.hasCustomShortcuts());
        QCOMPARE(router.keysFor("toggleTajweed"), QStringList({"C"}));
        QCOMPARE(router.keysFor("toggleQuickHud"), QStringList({"Ctrl", "."}));

        // Rebind toggleTajweed to Ctrl+T and verify keysFor + customBindingsMap.
        QVERIFY(router.assignShortcut("toggleTajweed", "Ctrl+T"));
        QVERIFY(router.hasCustomShortcuts());
        QCOMPARE(router.keysFor("toggleTajweed"), QStringList({"Ctrl", "T"}));

        // Conflict swap: assigning toggleTajweed to 'T' (currently cycleTheme) swaps them!
        QVERIFY(router.assignShortcut("toggleTajweed", "T"));
        QCOMPARE(router.keysFor("toggleTajweed"), QStringList({"T"}));
        QCOMPARE(router.keysFor("cycleTheme"), QStringList({"Ctrl", "T"}));

        // Save to state.json via Backend.
        backend.saveShortcuts(router.customBindingsMap());
    }

    // Reload from state.json in fresh Backend + KeyRouter instance!
    {
        Backend backend(":/data/mushaf.json", state.path());
        KeyRouter router;
        router.loadCustomBindings(backend.savedShortcuts());
        QVERIFY(router.hasCustomShortcuts());
        QCOMPARE(router.keysFor("toggleTajweed"), QStringList({"T"}));
        QCOMPARE(router.keysFor("cycleTheme"), QStringList({"Ctrl", "T"}));

        // Reset single shortcut & reset all.
        router.resetShortcut("toggleTajweed");
        QCOMPARE(router.keysFor("toggleTajweed"), QStringList({"C"}));
        router.resetAllShortcuts();
        QVERIFY(!router.hasCustomShortcuts());
        QCOMPARE(router.keysFor("cycleTheme"), QStringList({"T"}));
    }
}

void QuranTests::updaterVersionAndReleaseParsing()
{
    // Semantic version comparison edge cases
    QCOMPARE(UpdateManager::compareVersions("1.0.0", "1.0.0"), 0);
    QCOMPARE(UpdateManager::compareVersions("v1.0.1", "1.0.0"), 1);
    QCOMPARE(UpdateManager::compareVersions("1.0.0", "v1.0.1"), -1);
    QCOMPARE(UpdateManager::compareVersions("v1.10.0", "v1.2.0"), 1);
    QCOMPARE(UpdateManager::compareVersions("2.0.0", "1.99.99"), 1);
    QCOMPARE(UpdateManager::compareVersions("1.1.0", "1.1.0-beta.1"), 1);
    QCOMPARE(UpdateManager::compareVersions("1.1.0-beta.1", "1.1.0"), -1);

    // Cross-platform release asset selection
    const QByteArray sampleRelease = R"({
        "tag_name": "v1.2.0",
        "html_url": "https://github.com/Trikooo/lucid-quran/releases/tag/v1.2.0",
        "body": "## What's Changed\n* Added in-app updater\n* Refined 3D book lighting\n**Full Changelog**: https://github.com/Trikooo/lucid-quran/compare/v1.0.0...v1.2.0",
        "assets": [
            { "name": "LucidQuran-macos-arm64.dmg", "size": 65000000, "browser_download_url": "https://github.com/Trikooo/lucid-quran/releases/download/v1.2.0/LucidQuran-macos-arm64.dmg" },
            { "name": "LucidQuran-windows-x64.zip", "size": 61000000, "browser_download_url": "https://github.com/Trikooo/lucid-quran/releases/download/v1.2.0/LucidQuran-windows-x64.zip" },
            { "name": "lucid-quran-1.2.0-1-x86_64.pkg.tar.zst", "size": 63000000, "browser_download_url": "https://github.com/Trikooo/lucid-quran/releases/download/v1.2.0/lucid-quran-1.2.0-1-x86_64.pkg.tar.zst" },
            { "name": "lucid-quran-linux-x86_64.flatpak", "size": 64000000, "browser_download_url": "https://github.com/Trikooo/lucid-quran/releases/download/v1.2.0/lucid-quran-linux-x86_64.flatpak" }
        ]
    })";
    const QJsonArray assets = QJsonDocument::fromJson(sampleRelease).object().value("assets").toArray();

    const QVariantMap macMatch = UpdateManager::selectBestAsset(assets, "macos", "arm64", false, false);
    QCOMPARE(macMatch.value("name").toString(), QStringLiteral("LucidQuran-macos-arm64.dmg"));
    QCOMPARE(macMatch.value("kind").toString(), QStringLiteral("dmg"));

    const QVariantMap winMatch = UpdateManager::selectBestAsset(assets, "windows", "x86_64", false, false);
    QCOMPARE(winMatch.value("name").toString(), QStringLiteral("LucidQuran-windows-x64.zip"));
    QCOMPARE(winMatch.value("kind").toString(), QStringLiteral("zip"));

    const QVariantMap archMatch = UpdateManager::selectBestAsset(assets, "linux", "x86_64", false, true);
    QCOMPARE(archMatch.value("name").toString(), QStringLiteral("lucid-quran-1.2.0-1-x86_64.pkg.tar.zst"));
    QCOMPARE(archMatch.value("kind").toString(), QStringLiteral("arch"));

    const QVariantMap flatpakMatch = UpdateManager::selectBestAsset(assets, "linux", "x86_64", true, false);
    QCOMPARE(flatpakMatch.value("name").toString(), QStringLiteral("lucid-quran-linux-x86_64.flatpak"));
    QCOMPARE(flatpakMatch.value("kind").toString(), QStringLiteral("flatpak"));

    // State parsing, banner dismiss, and autoCheck persistence
    QTemporaryDir state;
    {
        UpdateManager updater(state.path());
        QVERIFY(updater.autoCheck());
        QVERIFY(updater.applyReleaseJson(sampleRelease, true));
        QCOMPARE(updater.latestVersion(), QStringLiteral("1.2.0"));
        QVERIFY(updater.updateAvailable());
        QVERIFY(updater.bannerVisible());
        QCOMPARE(updater.status(), QStringLiteral("available"));
        QVERIFY(updater.releaseNotes().contains(QStringLiteral("Added in-app updater")));
        QVERIFY(!updater.releaseNotes().contains(QStringLiteral("Full Changelog")));

        updater.dismissBanner();
        QVERIFY(!updater.bannerVisible());
        updater.setAutoCheck(false);
    }
    {
        UpdateManager reloaded(state.path());
        QVERIFY(!reloaded.autoCheck());
        QVERIFY(reloaded.applyReleaseJson(sampleRelease, false));
        QVERIFY(reloaded.updateAvailable());
        QVERIFY(!reloaded.bannerVisible()); // Dismissal persists for v1.2.0!

        // In-app download simulation transitions available -> downloading -> readyToRestart without opening browser
        reloaded.simulateAvailableUpdate("1.3.0");
        QCOMPARE(reloaded.status(), QStringLiteral("available"));
        QCOMPARE(reloaded.primaryActionLabel(), QStringLiteral("Download Update"));
        reloaded.startUpdate();
        QCOMPARE(reloaded.status(), QStringLiteral("downloading"));
        QTRY_COMPARE_WITH_TIMEOUT(reloaded.status(), QStringLiteral("readyToRestart"), 3000);
        QCOMPARE(reloaded.primaryActionLabel(), QStringLiteral("Relaunch to Update"));
        QVERIFY(reloaded.bannerVisible());
    }
}

void QuranTests::qmlKeyboardFlipping()
{
    QTemporaryDir state;
    QTemporaryDir themeDir;
    QQuickStyle::setStyle("Material");
    qmlRegisterType<BookCurlItem>("Quran", 1, 0, "BookCurlView");
    QFontDatabase::addApplicationFont(":/fonts/madina.otf");
    QFontDatabase::addApplicationFont(":/fonts/surah-name-v4.ttf");
    QFontDatabase::addApplicationFont(":/fonts/Amiri-Regular.ttf");

    Translator translator(themeDir.path() + "/language", ":/i18n");
    Theme theme(themeDir.path());
    Backend backend(":/data/mushaf.json", state.path());
    KeyRouter keyRouter;
    TafsirManager tafsir(&backend);
    AudioEngine audio(&backend);
    UpdateManager updater(state.path());

    // Seed offline tafsir cache for 1:1 and 1:2 so keyboard Tafsir test never touches network.
    QVERIFY(QDir(state.path()).mkpath("tafsir/ar-tafsir-muyassar"));
    writeFile(state.path() + "/tafsir/ar-tafsir-muyassar/s001.json",
              R"({"slug":"ar-tafsir-muyassar","surah":1,"entries":{"1:1":{"html":"<p>تفسير الآية الأولى</p>"},"1:2":{"html":"<p>تفسير الآية الثانية</p>"}}})");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("tafsir", &tafsir);
    engine.rootContext()->setContextProperty("audio", &audio);
    engine.rootContext()->setContextProperty("keyRouter", &keyRouter);
    engine.rootContext()->setContextProperty("updater", &updater);
    engine.rootContext()->setContextProperty("quranFontFamily", QStringLiteral("DigitalKhatt New Madina"));
    engine.rootContext()->setContextProperty("surahNameFontFamily", QStringLiteral("surah-name-v4"));
    engine.rootContext()->setContextProperty("startFullscreen", false);
    engine.load(QUrl("qrc:/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window != nullptr);
    keyRouter.attachWindow(window);
    QCOMPARE(window->visibility(), QWindow::Windowed);
    QVERIFY(QTest::qWaitForWindowExposed(window));

    // Space flips forward from spread 1-2 to spread 3-4 and triggers page-curl animation.
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_COMPARE(backend.page(), 3);
    QVERIFY(window->property("flipping").toBool());

    // Mid-air keyboard animation cancel: pressing Left while Space's sheet is airborne
    // reverses THAT EXACT SHEET cleanly back to page 1 (and pressing Right bounces it back to 3)!
    QTest::qWait(35);
    QTest::keyClick(window, Qt::Key_Left);
    QTRY_COMPARE(backend.page(), 1);
    QVERIFY(window->property("flipping").toBool());
    QTest::qWait(35);
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_COMPARE(backend.page(), 3);
    QVERIFY(window->property("flipping").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Held key-repeat (isAutoRepeat == true) vs discrete taps (isAutoRepeat == false):
    // send synthetic held-repeat Right events and confirm clean release & settle!
    for (int i = 0; i < 4; ++i) {
        QKeyEvent repEv(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier, QString(), true);
        QCoreApplication::sendEvent(window, &repEv);
        QTest::qWait(25);
    }
    {
        QKeyEvent relEv(QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier, QString(), false);
        QCoreApplication::sendEvent(window, &relEv);
    }
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    backend.goToPage(3);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Right arrow and L flip forward; Left arrow and H flip backward.
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_COMPARE(backend.page(), 5);
    QTest::keyClick(window, Qt::Key_L);
    QTRY_COMPARE(backend.page(), 7);
    QTest::keyClick(window, Qt::Key_Left);
    QTRY_COMPARE(backend.page(), 5);
    QTest::keyClick(window, Qt::Key_H);
    QTRY_COMPARE(backend.page(), 3);

    // Vim-style numeric page jump: 42g -> page 42 (triggers multi-sheet jump riffle!).
    QTest::keyClick(window, Qt::Key_4);
    QTest::keyClick(window, Qt::Key_2);
    QTest::keyClick(window, Qt::Key_G);
    QTRY_COMPARE(backend.page(), 42);
    QVERIFY(window->property("flipping").toBool());

    // Multi-page Surah jump (]) from page 42 -> Ali 'Imran (page 50) riffles multiple sheets cleanly,
    // and G (page 604) -> gg (page 1) caps cleanly at 10 sheets and settles fast!
    QTest::keyClick(window, Qt::Key_BracketRight);
    QTRY_COMPARE(backend.page(), 50);
    QVERIFY(window->property("flipping").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    QTest::keyClick(window, Qt::Key_G, Qt::ShiftModifier);
    QTRY_COMPARE(backend.page(), 604);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    QTest::keyClick(window, Qt::Key_G);
    QTest::keyClick(window, Qt::Key_G);
    QTRY_COMPARE(backend.page(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Return to page 42 for the interactive drag test below.
    QTest::keyClick(window, Qt::Key_4);
    QTest::keyClick(window, Qt::Key_2);
    QTest::keyClick(window, Qt::Key_G);
    QTRY_COMPARE(backend.page(), 42);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Interactive mouse grab on left side and drag left->right turns to next spread (43-44).
    const QPoint startPt(120, 680);
    const QPoint midPt(520, 620);
    const QPoint endPt(980, 640);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, startPt);
    QTest::mouseMove(window, midPt, 20);
    QTest::mouseMove(window, endPt, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, endPt, 20);
    QTRY_COMPARE_WITH_TIMEOUT(backend.page(), 43, 2000);

    // Top-down vertical drag on left leaf gracefully peeks corner and springs back without flipping!
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, QPoint(320, 40));
    QTest::mouseMove(window, QPoint(320, 260), 20);
    QTest::mouseMove(window, QPoint(320, 480), 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, QPoint(320, 480), 20);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2000);
    QCOMPARE(backend.page(), 43);

    // Rapid-flip stress test: 36 fast forward flips + rapid direction reversals
    // (verifies zero crashes, zero texture use-after-free, and clean curl convergence!).
    for (int i = 0; i < 36; ++i) {
        QTest::keyClick(window, Qt::Key_Right);
        if (i % 4 == 0)
            QTest::qWait(15);
    }
    QVERIFY(backend.page() > 43);
    for (int i = 0; i < 12; ++i) {
        QTest::keyClick(window, (i % 2 == 0) ? Qt::Key_Left : Qt::Key_Right);
        QTest::qWait(12);
    }
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Single-page toggle (V), rapid single-page wind gust, and paper palette cycle (T).
    QTest::keyClick(window, Qt::Key_V);
    QTRY_VERIFY(backend.singlePage());
    const int beforeSingleWind = backend.page();
    for (int i = 0; i < 10; ++i) {
        QTest::keyClick(window, Qt::Key_Right);
        QTest::qWait(20);
    }
    QVERIFY(backend.page() > beforeSingleWind);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QTest::keyClick(window, Qt::Key_T);
    QTRY_COMPARE(theme.paperMode(), int(Theme::Night));

    // Regression test for centralized KeyRouter: opening Surah drawer (S), navigating with
    // Up/Down, closing with Esc, and confirming reading shortcuts STILL work afterward!
    QTest::keyClick(window, Qt::Key_S);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("surahs"));
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Up);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("none"));

    const int pageAfterSurahEsc = backend.page();
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_VERIFY(backend.page() != pageAfterSurahEsc);

    // Omni-search (/) -> filter -> Down/Up -> Enter -> reading shortcuts STILL work!
    QTest::keyClick(window, Qt::Key_Slash);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("search"));
    QTest::keyClick(window, Qt::Key_1);
    QTest::keyClick(window, Qt::Key_8);
    QTest::qWait(150);
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Up);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("none"));
    QTRY_COMPARE(backend.page(), 18);
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_COMPARE(backend.page(), 19);

    // Toggle Tajweed colors via C and verify non-blocking compact Tajweed Legend strip (R -> C -> Esc).
    QCOMPARE(backend.tajweedLegend(0).size(), 8);
    QVERIFY(!backend.tajweed());
    QTest::keyClick(window, Qt::Key_C);
    QTRY_VERIFY(backend.tajweed());
    QTest::keyClick(window, Qt::Key_R);
    QCOMPARE(keyRouter.activeModal(), QStringLiteral("none")); // stays non-blocking so reading continues!
    QTest::keyClick(window, Qt::Key_C);
    QTRY_VERIFY(!backend.tajweed());
    QTest::keyClick(window, Qt::Key_Escape);
    QCOMPARE(keyRouter.activeModal(), QStringLiteral("none"));

    // Arabic keyboard layout shortcuts: physical hjkl / s / c keysyms MUST work in Arabic layout!
    backend.setSinglePage(false);
    backend.goToPage(1);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    {
        QKeyEvent evL(QEvent::KeyPress, 0x0645, Qt::NoModifier, QStringLiteral("م"));
        QCoreApplication::sendEvent(window, &evL);
    }
    QTRY_COMPARE(backend.page(), 3);
    {
        QKeyEvent evH(QEvent::KeyPress, 0x0627, Qt::NoModifier, QStringLiteral("ا"));
        QCoreApplication::sendEvent(window, &evH);
    }
    QTRY_COMPARE(backend.page(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Stepping past the last verse of the visible spread (2:5 -> 2:6 on page 3) via J (or Arabic ت)
    // MUST trigger the 3D page-curl animation instead of killing it!
    QVERIFY(backend.goToVerse(QStringLiteral("2:5")));
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    {
        QKeyEvent evJ(QEvent::KeyPress, 0x062A, Qt::NoModifier, QStringLiteral("ت"));
        QCoreApplication::sendEvent(window, &evJ);
    }
    QTRY_COMPARE(backend.selectedKey(), QStringLiteral("2:6"));
    QCOMPARE(backend.page(), 3);
    QVERIFY(window->property("flipping").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);

    // Mid-air catch test: drag left leaf halfway right, release so it glides toward next spread,
    // catch that exact airborne sheet before landing, pull it back left -> must cancel cleanly
    // on page 3 without committing early or glitching into an opposite flip!
    const int pageBeforeCatch = backend.page();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, QPoint(180, 500));
    for (int x = 200; x <= 820; x += 40) {
        QTest::mouseMove(window, QPoint(x, 500));
        QTest::qWait(8);
    }
    QVERIFY(window->property("flipping").toBool());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, QPoint(820, 500));
    QTest::qWait(35);
    QVERIFY(window->property("flipping").toBool());
    // Catch in mid-air on the right half and drag back to the left edge to cancel!
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, QPoint(860, 500));
    for (int x = 840; x >= 120; x -= 60) {
        QTest::mouseMove(window, QPoint(x, 500));
        QTest::qWait(8);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, QPoint(120, 500));
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QCOMPARE(backend.page(), pageBeforeCatch);

    // Single-page interactive drag forward (+1) and backward (-1).
    backend.setSinglePage(true);
    backend.goToPage(603);
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, QPoint(450, 450));
    for (int x = 470; x <= 900; x += 40) {
        QTest::mouseMove(window, QPoint(x, 450));
        QTest::qWait(8);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, QPoint(900, 450));
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QCOMPARE(backend.page(), 604);

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, QPoint(900, 450));
    for (int x = 880; x >= 440; x -= 40) {
        QTest::mouseMove(window, QPoint(x, 450));
        QTest::qWait(8);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, QPoint(440, 450));
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QCOMPARE(backend.page(), 603);

    // Quick Action HUD toggle via Ctrl+. and Settings modal via ',' / Esc.
    QCOMPARE(window->property("quickHudVisible").toBool(), false);
    QTest::keyClick(window, Qt::Key_Period, Qt::ControlModifier);
    QTRY_COMPARE(window->property("quickHudVisible").toBool(), true);
    QTest::keyClick(window, Qt::Key_Period, Qt::ControlModifier);
    QTRY_COMPARE(window->property("quickHudVisible").toBool(), false);

    QTest::keyClick(window, Qt::Key_Comma);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("settings"));
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("none"));

    // Keyboard-driven Tafsir: focus 1:1 -> Enter opens Tafsir -> Right steps to 1:2 -> Enter closes Tafsir!
    backend.setSinglePage(false);
    QVERIFY(backend.goToVerse(QStringLiteral("1:1")));
    QTRY_VERIFY_WITH_TIMEOUT(!window->property("flipping").toBool(), 2500);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("tafsir"));
    QTRY_COMPARE(tafsir.activeVerseKey(), QStringLiteral("1:1"));
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_COMPARE(backend.selectedKey(), QStringLiteral("1:2"));
    QTRY_COMPARE(tafsir.activeVerseKey(), QStringLiteral("1:2"));
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("none"));

    // Clicking empty space on the Mushaf half with Tafsir open closes Tafsir AND deselects the verse!
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("tafsir"));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(window->width() - 18, 18));
    QTRY_COMPARE(keyRouter.activeModal(), QStringLiteral("none"));
    QTRY_COMPARE(backend.selectedKey(), QString());

    // Audio mode cycling via 'A' key.
    QCOMPARE(audio.playbackMode(), int(AudioEngine::SingleAyah));
    QTest::keyClick(window, Qt::Key_A);
    QTRY_COMPARE(audio.playbackMode(), int(AudioEngine::Continuous));
    QTest::keyClick(window, Qt::Key_A);
    QTRY_COMPARE(audio.playbackMode(), int(AudioEngine::RepeatAyah));
    QTest::keyClick(window, Qt::Key_A);
    QTRY_COMPARE(audio.playbackMode(), int(AudioEngine::SingleAyah));

    // Mouse left-click on empty margin deselects currently highlighted verse.
    QVERIFY(backend.goToVerse(QStringLiteral("1:1")));
    QCOMPARE(backend.selectedKey(), QStringLiteral("1:1"));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(18, 18));
    QTRY_COMPARE(backend.selectedKey(), QString());

    // Mouse right-click opens Quick Action HUD, and right-clicking even ON the HUD bar closes it!
    QCOMPARE(window->property("quickHudVisible").toBool(), false);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, QPoint(400, 300));
    QTRY_COMPARE(window->property("quickHudVisible").toBool(), true);
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, QPoint(window->width() / 2, window->height() - 28));
    QTRY_COMPARE(window->property("quickHudVisible").toBool(), false);

    // Live shortcut capture in KeyRouter: capture toggleTajweed -> press X -> X toggles Tajweed!
    QVERIFY(!backend.tajweed());
    keyRouter.startCapture(QStringLiteral("toggleTajweed"));
    QCOMPARE(keyRouter.capturingAction(), QStringLiteral("toggleTajweed"));
    QTest::keyClick(window, Qt::Key_X);
    QTRY_COMPARE(keyRouter.capturingAction(), QString());
    QCOMPARE(keyRouter.keysFor(QStringLiteral("toggleTajweed")), QStringList({"X"}));
    QTest::keyClick(window, Qt::Key_X);
    QTRY_VERIFY(backend.tajweed());

    // Capture + Backspace resets that shortcut back to default ('C'); Esc cancels capture cleanly.
    keyRouter.startCapture(QStringLiteral("toggleTajweed"));
    QTest::keyClick(window, Qt::Key_Backspace);
    QTRY_COMPARE(keyRouter.capturingAction(), QString());
    QCOMPARE(keyRouter.keysFor(QStringLiteral("toggleTajweed")), QStringList({"C"}));

    keyRouter.startCapture(QStringLiteral("toggleTajweed"));
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_COMPARE(keyRouter.capturingAction(), QString());
    QCOMPARE(keyRouter.keysFor(QStringLiteral("toggleTajweed")), QStringList({"C"}));
}

QTEST_MAIN(QuranTests)
#include "quran_tests.moc"
