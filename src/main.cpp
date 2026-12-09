// quran — a fullscreen, keyboard-driven Madinah mushaf reader.

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include "audioengine.h"
#include "backend.h"
#include "bookcurlitem.h"
#include "keyrouter.h"
#include "macosmenu.h"
#include "tafsirmanager.h"
#include "theme.h"
#include "translator.h"
#include "updatemanager.h"

int main(int argc, char *argv[]) {
    // Offscreen rendering must be selected before the Qt platform plugin loads.
    bool screenshotMode = false;
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--screenshot") == 0) {
            screenshotMode = true;
            qputenv("QT_QPA_PLATFORM", "offscreen");
            qputenv("QT_QPA_PLATFORMTHEME", "");
            break;
        }
    }

    // Hardware double buffering synced to native display refresh rate (60/120/144Hz).
    // Our fragment shader computes exact per-pixel analytic SDF anti-aliasing, so disabling
    // 4x MSAA saves 4x tile framebuffer bandwidth with zero visual loss.
    if (!screenshotMode) {
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setSamples(0);
        fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
        fmt.setSwapInterval(1);
#ifdef Q_OS_MACOS
        fmt.setVersion(4, 1);
        fmt.setProfile(QSurfaceFormat::CoreProfile);
#endif
        QSurfaceFormat::setDefaultFormat(fmt);
    }

#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    // Use OpenGL RHI on macOS & Windows so the embedded GLSL 330/150 page-curl shader runs natively everywhere.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
#endif

    QGuiApplication app(argc, argv);
    app.setApplicationName("quran");
    app.setApplicationVersion("1.0.0");
    app.setApplicationDisplayName("Lucid Quran");
    app.setDesktopFileName("quran");
    app.setWindowIcon(QIcon::fromTheme("lucid-quran", QIcon::fromTheme("quran")));

    QCommandLineParser parser;
    parser.setApplicationDescription("Fullscreen keyboard-driven Quran reader in the Madinah mushaf layout.");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption pageOption({"p", "page"}, "Open on a page (1-604).", "page");
    const QCommandLineOption singleOption("single", "Start in single-page mode.");
    const QCommandLineOption fullscreenOption({"f", "fullscreen"}, "Start in fullscreen mode.");
    const QCommandLineOption paperOption("paper", "Paper palette: cream, night, or sepia.", "mode");
    const QCommandLineOption tajweedOption("tajweed", "Start with Tajweed colors enabled.");
    const QCommandLineOption langOption("lang", "UI language override (e.g. en, ar).", "code");
    const QCommandLineOption screenshotOption("screenshot", "Render a screenshot to PNG and exit.", "file");
    QCommandLineOption overlayOption("overlay", "Open search, surahs, bookmarks, or help.", "name");
    QCommandLineOption selectOption("select", "Focus a verse by key.", "key");
    QCommandLineOption queryOption("query", "Initial command palette query.", "text");
    QCommandLineOption flipFrameOption("flip-frame", "Freeze a 3D page flip at progress 0..1.", "t");
    QCommandLineOption windPreviewOption("wind-preview", "Freeze a multi-sheet wind-riffle frame.");
    QCommandLineOption themeDirOption("theme-dir", "Override Omarchy theme directory.", "dir");
    QCommandLineOption langFileOption("lang-file", "Override Omarchy language file.", "file");
    QCommandLineOption lightOption("light", "Light direction 0..4 (0=TopLeft,1=Left,2=Top,3=Right,4=TopRight).", "dir");
    QCommandLineOption chiaroscuroOption("chiaroscuro", "Enable chiaroscuro sunlight shaft.");
    QCommandLineOption noChiaroscuroOption("no-chiaroscuro", "Disable chiaroscuro sunlight shaft.");
    QCommandLineOption grainOption("grain", "Paper grain intensity 0..100.", "pct");
    QCommandLineOption tempOption("temp", "Light temperature in Kelvin (2500..9000).", "kelvin");
    QCommandLineOption softnessOption("softness", "Shadow softness 0..1.", "val");
    QCommandLineOption previewUpdateOption("preview-update", "Simulate an available app update for UI preview.", "version");
    overlayOption.setFlags(QCommandLineOption::HiddenFromHelp);
    selectOption.setFlags(QCommandLineOption::HiddenFromHelp);
    queryOption.setFlags(QCommandLineOption::HiddenFromHelp);
    flipFrameOption.setFlags(QCommandLineOption::HiddenFromHelp);
    windPreviewOption.setFlags(QCommandLineOption::HiddenFromHelp);
    themeDirOption.setFlags(QCommandLineOption::HiddenFromHelp);
    langFileOption.setFlags(QCommandLineOption::HiddenFromHelp);
    lightOption.setFlags(QCommandLineOption::HiddenFromHelp);
    chiaroscuroOption.setFlags(QCommandLineOption::HiddenFromHelp);
    noChiaroscuroOption.setFlags(QCommandLineOption::HiddenFromHelp);
    grainOption.setFlags(QCommandLineOption::HiddenFromHelp);
    tempOption.setFlags(QCommandLineOption::HiddenFromHelp);
    softnessOption.setFlags(QCommandLineOption::HiddenFromHelp);
    previewUpdateOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(pageOption);
    parser.addOption(singleOption);
    parser.addOption(fullscreenOption);
    parser.addOption(paperOption);
    parser.addOption(tajweedOption);
    parser.addOption(langOption);
    parser.addOption(screenshotOption);
    parser.addOption(overlayOption);
    parser.addOption(selectOption);
    parser.addOption(queryOption);
    parser.addOption(flipFrameOption);
    parser.addOption(windPreviewOption);
    parser.addOption(themeDirOption);
    parser.addOption(langFileOption);
    parser.addOption(lightOption);
    parser.addOption(chiaroscuroOption);
    parser.addOption(noChiaroscuroOption);
    parser.addOption(grainOption);
    parser.addOption(tempOption);
    parser.addOption(softnessOption);
    parser.addOption(previewUpdateOption);
    parser.process(app);

    const QString screenshot = parser.value(screenshotOption);

    const int madinaId = QFontDatabase::addApplicationFont(":/fonts/madina.otf");
    const QString quranFontFamily = madinaId >= 0
        ? QFontDatabase::applicationFontFamilies(madinaId).value(0, "DigitalKhatt New Madina")
        : QStringLiteral("DigitalKhatt New Madina");
    const int surahV4Id = QFontDatabase::addApplicationFont(":/fonts/surah-name-v4.ttf");
    const QString surahNameFontFamily = surahV4Id >= 0
        ? QFontDatabase::applicationFontFamilies(surahV4Id).value(0, "surah-name-v4")
        : QStringLiteral("surah-name-v4");
    QFontDatabase::addApplicationFont(":/fonts/Amiri-Regular.ttf");

    qmlRegisterType<BookCurlItem>("Quran", 1, 0, "BookCurlView");

    QQuickStyle::setStyle("Material");

    Translator translator(parser.value(langFileOption), ":/i18n");
    app.installTranslator(&translator);

    Theme theme(parser.value(themeDirOption));
    QTemporaryDir screenshotState;
    Backend backend(":/data/mushaf.json", screenshot.isEmpty() ? QString() : screenshotState.path());

    if (parser.isSet(langOption))
        translator.setLanguageOverride(parser.value(langOption));
    else if (!parser.isSet(langFileOption) && !backend.savedLanguage().isEmpty())
        translator.setLanguageOverride(backend.savedLanguage());

    QObject::connect(&translator, &Translator::changed, &backend, [&] {
        if (!translator.languageOverride().isEmpty())
            backend.saveLanguage(translator.languageOverride());
    });

    theme.setPaperMode(backend.savedPaperMode());
    if (parser.isSet(paperOption)) {
        const QString mode = parser.value(paperOption).toLower();
        if (mode == "night")
            theme.setPaperMode(Theme::Night);
        else if (mode == "sepia")
            theme.setPaperMode(Theme::Sepia);
        else
            theme.setPaperMode(Theme::Cream);
    }
    QObject::connect(&theme, &Theme::paperChanged, &backend, [&] {
        backend.savePaperMode(theme.paperMode());
    });

    if (parser.isSet(singleOption))
        backend.setSinglePage(true);
    if (parser.isSet(tajweedOption))
        backend.setTajweed(true);
    if (parser.isSet(pageOption)) {
        bool ok = false;
        const int page = parser.value(pageOption).toInt(&ok);
        if (ok)
            backend.goToPage(page, false);
    }
    if (parser.isSet(selectOption))
        backend.selectVerse(parser.value(selectOption));
    if (parser.isSet(lightOption)) {
        bool ok = false;
        const int dir = parser.value(lightOption).toInt(&ok);
        if (ok)
            backend.setLightDirection(dir);
    }
    if (parser.isSet(chiaroscuroOption))
        backend.setChiaroscuro(true);
    if (parser.isSet(noChiaroscuroOption))
        backend.setChiaroscuro(false);
    if (parser.isSet(grainOption)) {
        bool ok = false;
        const double pct = parser.value(grainOption).toDouble(&ok);
        if (ok)
            backend.setPaperTextureIntensity(pct / 100.0);
    }
    if (parser.isSet(tempOption)) {
        bool ok = false;
        const double k = parser.value(tempOption).toDouble(&ok);
        if (ok)
            backend.setLightTemperature(k);
    }
    if (parser.isSet(softnessOption)) {
        bool ok = false;
        const double s = parser.value(softnessOption).toDouble(&ok);
        if (ok)
            backend.setShadowSoftness(s);
    }

    KeyRouter keyRouter;
    keyRouter.loadCustomBindings(backend.savedShortcuts());
    QObject::connect(&keyRouter, &KeyRouter::shortcutsChanged, &backend, [&] {
        backend.saveShortcuts(keyRouter.customBindingsMap());
    });
    TafsirManager tafsir(&backend);
    AudioEngine audio(&backend);
    UpdateManager updater(screenshot.isEmpty() ? QString() : screenshotState.path());
    MacOSMenuBridge macMenu;

    if (parser.isSet(previewUpdateOption))
        updater.simulateAvailableUpdate(parser.value(previewUpdateOption));

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &engine,
                     [](const QList<QQmlError> &warnings) {
                         for (const QQmlError &warning : warnings)
                             qWarning().noquote() << warning.toString();
                     });
    QObject::connect(&translator, &Translator::changed, &engine, [&] {
        engine.retranslate();
        keyRouter.retranslate();
        emit theme.paperChanged();
        emit audio.modeChanged();
        emit audio.stateChanged();
        emit updater.changed();
    });
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("tafsir", &tafsir);
    engine.rootContext()->setContextProperty("audio", &audio);
    engine.rootContext()->setContextProperty("keyRouter", &keyRouter);
    engine.rootContext()->setContextProperty("updater", &updater);
    engine.rootContext()->setContextProperty("quranFontFamily", quranFontFamily);
    engine.rootContext()->setContextProperty("surahNameFontFamily", surahNameFontFamily);
    engine.rootContext()->setContextProperty("startFullscreen",
                                             screenshot.isEmpty() && parser.isSet(fullscreenOption));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    keyRouter.attachWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));

    // Wire native macOS top menu bar ("Lucid Quran -> About Lucid Quran / Check for Updates / Settings")
    QObject::connect(&macMenu, &MacOSMenuBridge::aboutRequested, &engine, [&engine] {
        if (QObject *root = engine.rootObjects().value(0))
            QMetaObject::invokeMethod(root, "openAboutWindow");
    });
    QObject::connect(&macMenu, &MacOSMenuBridge::checkForUpdatesRequested, &engine, [&engine, &updater] {
        if (QObject *root = engine.rootObjects().value(0))
            QMetaObject::invokeMethod(root, "openAboutWindow");
        updater.checkForUpdates(true);
    });
    QObject::connect(&macMenu, &MacOSMenuBridge::settingsRequested, &engine, [&engine] {
        if (QObject *root = engine.rootObjects().value(0))
            QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 0));
    });
    QObject::connect(&updater, &UpdateManager::changed, &macMenu, [&macMenu, &updater] {
        macMenu.setUpdateAvailable(updater.updateAvailable(), updater.latestVersion());
    });
    QTimer::singleShot(0, &app, [&macMenu, &updater] {
        macMenu.install();
        macMenu.setUpdateAvailable(updater.updateAvailable(), updater.latestVersion());
    });

    if (screenshot.isEmpty() && !parser.isSet(previewUpdateOption))
        updater.scheduleStartupCheck();

    const QString overlay = parser.value(overlayOption);
    if (!overlay.isEmpty()) {
        const QString query = parser.value(queryOption);
        QTimer::singleShot(220, &app, [&engine, overlay, query] {
            QObject *root = engine.rootObjects().value(0);
            if (!root)
                return;
            if (overlay == "search")
                QMetaObject::invokeMethod(root, "openSearch", Q_ARG(QVariant, query));
            else if (overlay == "surahs")
                QMetaObject::invokeMethod(root, "openSurahs");
            else if (overlay == "bookmarks")
                QMetaObject::invokeMethod(root, "openBookmarks");
            else if (overlay == "help")
                QMetaObject::invokeMethod(root, "openHelp");
            else if (overlay == "settings")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 0));
            else if (overlay == "studio")
                QMetaObject::invokeMethod(root, "openLightingStudio");
            else if (overlay == "settings-reading")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 1));
            else if (overlay == "settings-offline")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 2));
            else if (overlay == "settings-shortcuts")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 3));
            else if (overlay == "settings-system")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 4));
            else if (overlay == "settings-about" || overlay == "about")
                QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QVariant, 5));
            else if (overlay == "about-window")
                QMetaObject::invokeMethod(root, "openAboutWindow");
            else if (overlay == "audio")
                QMetaObject::invokeMethod(root, "toggleAudioAction");
            else if (overlay == "hud")
                QMetaObject::invokeMethod(root, "openQuickHud");
            else if (overlay == "perf")
                QMetaObject::invokeMethod(root, "openPerfHud");
            else if (overlay == "tafsir")
                QMetaObject::invokeMethod(root, "openTafsir");
            else if (overlay == "tafsir-hud") {
                QMetaObject::invokeMethod(root, "openTafsir");
                QMetaObject::invokeMethod(root, "toggleQuickHud");
            }
            else if (overlay == "tajweed")
                QMetaObject::invokeMethod(root, "openTajweedLegend");
        });
    }

    if (parser.isSet(flipFrameOption)) {
        bool ok = false;
        const double t = parser.value(flipFrameOption).toDouble(&ok);
        if (ok) {
            QTimer::singleShot(260, &app, [&engine, t] {
                QObject *root = engine.rootObjects().value(0);
                if (root)
                    QMetaObject::invokeMethod(root, "previewFlip", Q_ARG(QVariant, t));
            });
        }
    } else if (parser.isSet(windPreviewOption)) {
        QTimer::singleShot(260, &app, [&engine] {
            QObject *root = engine.rootObjects().value(0);
            if (root)
                QMetaObject::invokeMethod(root, "previewWind");
        });
    }

    if (!screenshot.isEmpty()) {
        QTimer::singleShot(850, &app, [&] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            if (overlay == "about-window" && window) {
                if (auto *aboutWin = window->findChild<QQuickWindow *>(QStringLiteral("aboutWindow")))
                    window = aboutWin;
            }
            if (!window)
                app.exit(1);
            const QImage image = window->grabWindow();
            if (image.isNull() || !image.save(screenshot))
                app.exit(1);
            app.quit();
        });
    }

    return app.exec();
}
