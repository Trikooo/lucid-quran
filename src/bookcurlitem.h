#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QPointF>
#include <QQuickItem>
#include <QSet>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QVector>
#include <atomic>

#include "mushafrenderer.h"

class Backend;
class Theme;
class QSGTexture;

// GPU per-pixel fragment-shader physical Mushaf with Apple Books cylindrical page-curl,
// VSync-locked critically-damped spring physics, zero-teleport rapid multi-sheet flipping,
// interactive mouse grab & drag with velocity inheritance, and stacked book outer edges.
class BookCurlItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject *appBackend READ backendObject WRITE setBackendObject NOTIFY backendChanged)
    Q_PROPERTY(QObject *appTheme READ themeObject WRITE setThemeObject NOTIFY themeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY appearanceChanged)
    Q_PROPERTY(bool flipping READ flipping NOTIFY flippingChanged)
    Q_PROPERTY(bool animating READ animating NOTIFY animatingChanged)
    Q_PROPERTY(int fps READ fps NOTIFY perfChanged)
    Q_PROPERTY(double frameMs READ frameMs NOTIFY perfChanged)
    Q_PROPERTY(double renderMs READ renderMs NOTIFY perfChanged)
    Q_PROPERTY(double sgMs READ sgMs NOTIFY perfChanged)
    Q_PROPERTY(int activeSheets READ activeSheets NOTIFY perfChanged)
    Q_PROPERTY(bool perfActive READ perfActive NOTIFY perfChanged)
    Q_PROPERTY(QString graphicsApi READ graphicsApi NOTIFY perfChanged)
    Q_PROPERTY(int displayHz READ displayHz NOTIFY perfChanged)
    Q_PROPERTY(bool benchRecording READ benchRecording NOTIFY benchChanged)
    Q_PROPERTY(bool benchReportVisible READ benchReportVisible NOTIFY benchChanged)
    Q_PROPERTY(QVariantMap benchReport READ benchReport NOTIFY benchChanged)

public:
    explicit BookCurlItem(QQuickItem *parent = nullptr);
    ~BookCurlItem() override;

    QObject *backendObject() const;
    void setBackendObject(QObject *obj);

    QObject *themeObject() const;
    void setThemeObject(QObject *obj);

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &family);

    bool flipping() const { return !m_curls.isEmpty() || !m_pendingLaunches.isEmpty() || m_dragging; }
    bool animating() const { return m_animActive; }
    int fps() const { return m_fps; }
    double frameMs() const { return m_frameMs; }
    double renderMs() const { return m_renderMs; }
    double sgMs() const { return m_sgMs; }
    int activeSheets() const { return m_curls.size(); }
    bool perfActive() const { return m_perfActive; }
    QString graphicsApi() const { return m_graphicsApi; }
    int displayHz() const { return m_displayHz; }
    bool benchRecording() const { return m_bench.active; }
    bool benchReportVisible() const { return m_benchReportVisible; }
    QVariantMap benchReport() const { return m_benchReport; }

    Q_INVOKABLE void stepFrame();
    Q_INVOKABLE void previewCurl(qreal progress, qreal grabYRatio = 0.78);
    Q_INVOKABLE void previewWind();
    Q_INVOKABLE void dismissBenchReport();
    Q_INVOKABLE bool copyBenchReport() const;
    Q_INVOKABLE void previewBenchReport();

signals:
    void backendChanged();
    void themeChanged();
    void appearanceChanged();
    void flippingChanged();
    void animatingChanged();
    void perfChanged();
    void benchChanged();
    void verseClicked(const QString &key);

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private slots:
    void onTurned(int fromPage, int toPage, int direction);
    void onBackendStateChanged();
    void onThemeChanged();
    void prewarmAdjacent();
    void onVsyncTick();
    void onFrameSwapped();
    void onPerfIdleTimeout();

private:
    struct CachedPage {
        QImage image;
        QVector<MushafRenderer::HitBox> hitBoxes;
        quint64 revision = 0;
        quint64 lastUsed = 0;
        bool hitBoxesReady = false;
    };

    struct PendingTurn {
        int fromPage = 0;
        int toPage = 0;
        int dir = 1;
    };

    struct ActiveCurl {
        int dir = 1;            // +1 forward (left->right), -1 backward (right->left)
        bool single = false;
        int frontPage = 0;
        int backPage = 0;
        int underPage = 0;
        int oppositePage = 0;

        QPointF grabLocal;      // grab anchor in book-inner coordinates
        QPointF fingerLocal;    // current dragged/animated point in book-inner coordinates
        QPointF startFinger;
        QPointF targetFinger;

        bool interactive = false;
        bool useSpring = false;   // critically damped phase spring after interactive mouse release
        qreal springTarget = 1.0; // 1.0 (commit) or 0.0 (return)
        qreal phaseVel = 0.0;     // phase/sec inherited from mouse drag velocity
        qreal dragLiftY = 0.0;    // vertical drag offset in px (decays smoothly to 0 on release)
        qreal pressOffsetX = 0.0; // initial press offset from outer edge so slow drag never jumps
        qreal verticalPeel = 0.0; // vertical top-down / bottom-up corner peel amount [0..1]
        qreal verticalPeelVel = 0.0;
        int verticalMode = 0;     // 0 = horizontal/diagonal, +1 = top-down peel, -1 = bottom-up peel

        bool commitOnFinish = true;
        bool backendCommitted = false;

        // Continuous zero-teleport phase + aerodynamic wind billow properties!
        qreal phase = 0.0;        // [0..1] monotonic progression
        qreal speed = 2.6;        // current phase/sec velocity
        qreal targetSpeed = 3.25; // desired phase/sec velocity (ramps smoothly on rapid flips!)
        qreal progress = 0.0;     // visual progress [0..1] for cylinder bell envelope
        qreal windStrength = 0.0; // [0..1] wind gust strength when launched (billow & corner fan)
        qreal flutterPhase = 0.0; // per-sheet organic phase offset for aerodynamic flutter
        qreal billowScale = 1.0;  // per-sheet organic cylinder billow variation [0.84..1.26]
        qreal speedJitter = 1.0;  // per-sheet subtle aerodynamic weight/speed individuality [0.91..1.10]
        qreal cornerSweep = 0.0;  // subtle vertical drift so airborne sheets fan apart organically
    };

    struct BookMetrics {
        QRectF innerRect;       // open paper area (left + right leaves)
        qreal leafW = 0;
        qreal leafH = 0;
        qreal leftStackW = 0;
        qreal rightStackW = 0;
        qreal coverRimX = 6.0;
        qreal coverRimY = 5.0;
    };

    BookMetrics computeMetrics() const;
    MushafRenderer::Palette currentPalette() const;
    QString spineSideForPage(int pageNum) const;
    qreal targetRenderDpr() const;
    void syncCacheDimensions();
    const CachedPage &ensurePageSync(int pageNum, const QString &spineSide, bool needHitBoxes = false);
    void requestPageAsync(int pageNum, const QString &spineSide, int priority = 0);
    void onAsyncPageReady(int key, quint64 gen, float workerMs, QImage image);
    bool areTurnPagesCached(int fromPage, int toPage, int dir) const;
    void requestTurnPagesAsync(int fromPage, int toPage, int dir, int priority);
    void scheduleLookahead(int centerPage, int windDir);
    void updateActivePageWindow();
    void refreshGpuPrefetchList();
    bool isKeyPinned(int key) const;
    void startBenchSession(int dir, int startPage);
    void cancelBenchSession();
    void finalizeBenchSession();
    void invalidateCache();
    void trimCache();
    void prepareVisiblePages(bool allowSyncFallback = false);
    void launchTurnSheet(int fromPage, int toPage, int dir);
    qreal currentStaggerMs() const;
    void startAnimLoop();
    void stopAnimLoop();
    void advanceAnimations();
    QPointF constrainFinger(const QPointF &grab, const QPointF &raw, int dir, const BookMetrics &m) const;
    QPointF keyboardFingerAt(const ActiveCurl &c, qreal phase, const BookMetrics &m) const;
    void finalizeCurl(const ActiveCurl &c);

    Backend *m_backend = nullptr;
    Theme *m_theme = nullptr;
    QString m_fontFamily = QStringLiteral("DigitalKhatt Madina Quranic");

    int m_displayPage = 1;
    qreal m_visualPage = 1.0;     // smoothly animated page position for dynamic outer stacked edges
    qreal m_lastFramePage = 1.0;
    bool m_ignoreNextTurnSignal = false;
    bool m_previewFrozen = false;

    QVector<ActiveCurl> m_curls;
    QVector<PendingTurn> m_pendingLaunches;
    qreal m_windIntensity = 0.0;  // [0..1] rises smoothly during rapid key-press / key-hold, fades like wind!
    qreal m_gustHoldSec = 0.0;    // continuous hold duration for progressive slow-in acceleration ramp
    qreal m_gustMomentum = 0.0;   // [0..1] smooth Hermite acceleration curve over ~2s hold
    qint64 m_lastTurnReqMs = 0;
    qint64 m_lastLaunchMs = 0;
    int m_windSeq = 0;

    bool m_dragging = false;
    QPointF m_pressPos;
    QPointF m_lastMovePos;
    qint64 m_lastMoveMs = 0;
    QPointF m_dragVel;
    bool m_movedEnoughToCurl = false;

    QElapsedTimer m_frameClock;
    qint64 m_lastTickNs = 0;
    bool m_animActive = false;
    QMetaObject::Connection m_vsyncConn;
    QMetaObject::Connection m_perfSwapConn;
    QMetaObject::Connection m_beforeRenderConn;
    QMetaObject::Connection m_afterRenderConn;
    QTimer m_fallbackTimer;
    QTimer m_prewarmTimer;
    QTimer m_perfIdleTimer;
    QList<int> m_prewarmQueue;
    bool m_frameDirty = true;

    // Live FPS & CPU/GPU frame telemetry (updated strictly on GUI thread via frameSwapped).
    int m_fps = 0;
    double m_frameMs = 0.0;
    double m_renderMs = 0.0;
    double m_sgMs = 0.0;
    bool m_perfActive = false;
    bool m_wasFlippingOnPrevSwap = false;
    QString m_graphicsApi = QStringLiteral("GPU");
    int m_displayHz = 60;
    qint64 m_lastSwapNs = 0;
    qint64 m_perfWinStartNs = 0;
    int m_perfFramesInWin = 0;
    double m_perfDtSumMs = 0.0;
    double m_perfPeakRenderMs = 0.0;
    std::atomic<int> m_peakSgUs{0};
    // Lock-free packed render-thread sample: bits 0..23 = sgUs, 24..31 = demandUploads,
    // 32..39 = preUploads, 40..51 = gpuTexCount, bit 63 = valid.
    std::atomic<quint64> m_lastSgPacked{0};
    // Lock-free GPU render-pass timing (beforeRendering -> afterRendering -> frameSwapped on Render thread).
    std::atomic<qint64> m_renderStartNs{0};
    std::atomic<qint64> m_renderEndNs{0};
    std::atomic<qint64> m_rawSwapEmitNs{0};
    std::atomic<int> m_lastGpuSubmitUs{0};
    std::atomic<int> m_lastSwapWaitUs{0};
    std::atomic<int> m_poolCreatedCount{0};
    std::atomic<int> m_poolRecycledCount{0};
    std::atomic<int> m_poolDeletedCount{0};
    std::atomic<int> m_poolCommitCount{0};

    // Automatic Full-Mushaf (1->604 or 604->1) zero-allocation benchmark & algorithm flight recorder.
    struct BenchFrameEvent {
        float tSec = 0.0f;
        float dtMs = 0.0f;
        float swapToGuiMs = 0.0f;
        float guiMs = 0.0f;
        float sgMs = 0.0f;
        float gpuSubmitMs = 0.0f;
        float swapWaitMs = 0.0f;
        int page = 0;
        int sheets = 0;
        int uploads = 0;
        int inFlight = 0;
        int pendingQ = 0;
    };
    struct BenchSession {
        bool active = false;
        int dir = 1;
        int startPage = 1;
        int minPageSeen = 1;
        int maxPageSeen = 1;
        qint64 startWallNs = 0;
        QVector<float> frameDts;
        QVector<float> swapToGuiDts;
        QVector<float> guiTickDts;
        QVector<float> sgUploadDts;
        QVector<float> sgCleanDts;
        QVector<float> gpuRenderDts;
        QVector<float> swapWaitDts;
        QVector<float> workerDts;
        QVector<BenchFrameEvent> slowFrames;
        QVector<BenchFrameEvent> worstFrames;
        float lastGuiTickMs = 0.0f;
        int turnRequests = 0;
        int turnsCoalesced = 0;
        int sheetsLaunched = 0;
        int peakAirborneSheets = 0;
        int cacheHitsOnLaunch = 0;
        int cacheMissWaits = 0;
        int guiSyncRenders = 0;
        float maxGuiSyncRenderMs = 0.0f;
        int demandGpuUploads = 0;
        int preGpuUploads = 0;
        int peakCpuCachePages = 0;
        int peakGpuTextures = 0;
        int workerDispatched = 0;
        int workerSkippedWindow = 0;
        int cacheEvictions = 0;
        int poolCreatedStart = 0;
        int poolRecycledStart = 0;
        int poolDeletedStart = 0;
        int poolCommitsStart = 0;
    };
    BenchSession m_bench;
    bool m_benchReportVisible = false;
    QVariantMap m_benchReport;

    // Dedicated multi-thread full-resolution page render pool + 56-page LRU cache.
    // Workers render isolated full-HiDPI RGBA8888 QImages off the GUI thread and deliver
    // them via queued signal so the GUI thread hits 0.0 ms render blocking during gusts!
    QThreadPool m_renderPool;
    std::atomic<quint64> m_cacheGen{1};
    std::atomic<int> m_windowMinPage{1};
    std::atomic<int> m_windowMaxPage{604};
    QSet<int> m_inFlightKeys;
    QVector<int> m_prefetchUploadKeys;
    QHash<int, CachedPage> m_cache;
    QSize m_cachedLeafSize;
    qreal m_cachedDpr = 1.0;
    quint64 m_cacheTick = 0;
    quint64 m_revisionCounter = 1;
};
