#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QPointF>
#include <QQuickItem>
#include <QStringList>
#include <QTimer>
#include <QVector>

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

public:
    explicit BookCurlItem(QQuickItem *parent = nullptr);
    ~BookCurlItem() override;

    QObject *backendObject() const;
    void setBackendObject(QObject *obj);

    QObject *themeObject() const;
    void setThemeObject(QObject *obj);

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &family);

    bool flipping() const { return !m_curls.isEmpty() || m_dragging; }

    Q_INVOKABLE void previewCurl(qreal progress, qreal grabYRatio = 0.78);

signals:
    void backendChanged();
    void themeChanged();
    void appearanceChanged();
    void flippingChanged();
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

private:
    struct CachedPage {
        QImage image;
        QVector<MushafRenderer::HitBox> hitBoxes;
        quint64 revision = 0;
        quint64 lastUsed = 0;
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

        // Continuous zero-teleport phase animation for keyboard flips!
        qreal phase = 0.0;        // [0..1] monotonic progression
        qreal speed = 2.6;        // current phase/sec velocity
        qreal targetSpeed = 3.25; // desired phase/sec velocity (ramps smoothly on rapid flips!)
        qreal progress = 0.0;     // visual progress [0..1] for cylinder bell envelope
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
    const CachedPage &ensurePage(int pageNum, const QString &spineSide);
    void invalidateCache();
    void trimCache();
    void prepareVisiblePages();
    void startAnimLoop();
    void stopAnimLoop();
    void advanceAnimations();
    QPointF constrainFinger(const QPointF &grab, const QPointF &raw, int dir, const BookMetrics &m) const;
    QPointF keyboardFingerAt(const ActiveCurl &c, qreal phase, const BookMetrics &m) const;
    void finalizeCurl(const ActiveCurl &c);

    Backend *m_backend = nullptr;
    Theme *m_theme = nullptr;
    QString m_fontFamily = QStringLiteral("DigitalKhatt New Madina");

    int m_displayPage = 1;
    bool m_ignoreNextTurnSignal = false;
    bool m_previewFrozen = false;

    QVector<ActiveCurl> m_curls;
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
    QTimer m_fallbackTimer;
    QTimer m_prewarmTimer;
    QList<int> m_prewarmQueue;
    bool m_frameDirty = true;

    // 48-page LRU image cache (always populated on GUI thread before updatePaintNode!).
    QHash<int, CachedPage> m_cache;
    QSize m_cachedLeafSize;
    qreal m_cachedDpr = 1.0;
    quint64 m_cacheTick = 0;
    quint64 m_revisionCounter = 1;
};
