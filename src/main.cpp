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

#include "backend.h"
#include "bookcurlitem.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // Offscreen rendering must be selected before the Qt platform plugin loads.
    bool screenshotMode = false;
    bool uncappedMode = false;
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--screenshot") == 0) {
            screenshotMode = true;
            qputenv("QT_QPA_PLATFORM", "offscreen");
            qputenv("QT_QPA_PLATFORMTHEME", "");
            break;
        }
        if (qstrcmp(argv[i], "--uncapped") == 0) {
            uncappedMode = true;
        }
    }

    // Hardware double buffering synced to native display refresh rate (60/120/144Hz;
    // zero hardcoded 60 FPS cap). Our fragment shader computes exact per-pixel analytic SDF
    // anti-aliasing, so disabling 4x MSAA saves 4x tile framebuffer bandwidth with zero visual loss.
    if (!screenshotMode) {
        if (uncappedMode) {
            qputenv("vblank_mode", "0");
            qputenv("__GL_SYNC_TO_VBLANK", "0");
        }
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setSamples(0);
        fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
        fmt.setSwapInterval(uncappedMode ? 0 : 1);
        QSurfaceFormat::setDefaultFormat(fmt);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("quran");
    app.setApplicationVersion("1.0.0");
    app.setApplicationDisplayName("Quran");
    app.setDesktopFileName("quran");
    app.setWindowIcon(QIcon::fromTheme("quran"));

    QCommandLineParser parser;
    parser.setApplicationDescription("Fullscreen keyboard-driven Quran reader in the Madinah mushaf layout.");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption pageOption({"p", "page"}, "Open on a page (1-604).", "page");
    const QCommandLineOption singleOption("single", "Start in single-page mode.");
    const QCommandLineOption fullscreenOption({"f", "fullscreen"}, "Start in fullscreen mode.");
    const QCommandLineOption uncappedOption("uncapped", "Disable VSync swap interval cap to measure raw FPS headroom.");
    const QCommandLineOption paperOption("paper", "Paper palette: cream, night, or sepia.", "mode");
    const QCommandLineOption screenshotOption("screenshot", "Render a screenshot to PNG and exit.", "file");
    QCommandLineOption overlayOption("overlay", "Open search, surahs, bookmarks, or help.", "name");
    QCommandLineOption selectOption("select", "Focus a verse by key.", "key");
    QCommandLineOption queryOption("query", "Initial command palette query.", "text");
    QCommandLineOption flipFrameOption("flip-frame", "Freeze a 3D page flip at progress 0..1.", "t");
    QCommandLineOption windPreviewOption("wind-preview", "Freeze a multi-sheet wind-riffle frame.");
    QCommandLineOption benchDemoOption("bench-demo", "Display a sample Full-Mushaf benchmark report card.");
    QCommandLineOption themeDirOption("theme-dir", "Override Omarchy theme directory.", "dir");
    QCommandLineOption langFileOption("lang-file", "Override Omarchy language file.", "file");
    overlayOption.setFlags(QCommandLineOption::HiddenFromHelp);
    selectOption.setFlags(QCommandLineOption::HiddenFromHelp);
    queryOption.setFlags(QCommandLineOption::HiddenFromHelp);
    flipFrameOption.setFlags(QCommandLineOption::HiddenFromHelp);
    windPreviewOption.setFlags(QCommandLineOption::HiddenFromHelp);
    benchDemoOption.setFlags(QCommandLineOption::HiddenFromHelp);
    themeDirOption.setFlags(QCommandLineOption::HiddenFromHelp);
    langFileOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(pageOption);
    parser.addOption(singleOption);
    parser.addOption(fullscreenOption);
    parser.addOption(uncappedOption);
    parser.addOption(paperOption);
    parser.addOption(screenshotOption);
    parser.addOption(overlayOption);
    parser.addOption(selectOption);
    parser.addOption(queryOption);
    parser.addOption(flipFrameOption);
    parser.addOption(windPreviewOption);
    parser.addOption(benchDemoOption);
    parser.addOption(themeDirOption);
    parser.addOption(langFileOption);
    parser.process(app);

    const QString screenshot = parser.value(screenshotOption);

    const int madinaId = QFontDatabase::addApplicationFont(":/fonts/oldmadina.otf");
    const QString quranFontFamily = madinaId >= 0
        ? QFontDatabase::applicationFontFamilies(madinaId).value(0, "DigitalKhatt Madina Quranic")
        : QStringLiteral("DigitalKhatt Madina Quranic");
    QFontDatabase::addApplicationFont(":/fonts/Amiri-Regular.ttf");
    QFontDatabase::addApplicationFont(":/fonts/surah-name-v2.ttf");

    qmlRegisterType<BookCurlItem>("Quran", 1, 0, "BookCurlView");

    QQuickStyle::setStyle("Material");

    Translator translator(parser.value(langFileOption), ":/i18n");
    app.installTranslator(&translator);

    Theme theme(parser.value(themeDirOption));
    QTemporaryDir screenshotState;
    Backend backend(":/data/mushaf.json", screenshot.isEmpty() ? QString() : screenshotState.path());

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
    if (parser.isSet(pageOption)) {
        bool ok = false;
        const int page = parser.value(pageOption).toInt(&ok);
        if (ok)
            backend.goToPage(page, false);
    }
    if (parser.isSet(selectOption))
        backend.selectVerse(parser.value(selectOption));

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &engine,
                     [](const QList<QQmlError> &warnings) {
                         for (const QQmlError &warning : warnings)
                             qWarning().noquote() << warning.toString();
                     });
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("quranFontFamily", quranFontFamily);
    engine.rootContext()->setContextProperty("startFullscreen",
                                             screenshot.isEmpty() && parser.isSet(fullscreenOption));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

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
    } else if (parser.isSet(benchDemoOption)) {
        QTimer::singleShot(260, &app, [&engine] {
            QObject *root = engine.rootObjects().value(0);
            if (root)
                QMetaObject::invokeMethod(root, "previewBench");
        });
    }

    if (!screenshot.isEmpty()) {
        QTimer::singleShot(850, &app, [&] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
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
