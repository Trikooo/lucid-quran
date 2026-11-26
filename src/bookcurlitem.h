#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QQuickItem>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include "mushafrenderer.h"

class Backend;
class Theme;
class QSGTexture;

// GPU-accelerated physical Mushaf with Apple Books-style cylindrical page-curl
// animation, interactive mouse grab & drag from any corner/edge, multi-sheet
// rapid flipping, and realistic dynamic stacked book edges.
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
    void onAnimationTick();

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
        QPointF fingerLocal;    // current dragged point in book-inner coordinates
        QPointF startFinger;
        QPointF targetFinger;

        bool interactive = false;
        bool commitOnFinish = true;
        bool backendCommitted = false;
        qreal progress = 0.0;
        qreal elapsedMs = 0.0;
        qreal durationMs = 310.0;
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
    void advanceAnimations();
    QPointF constrainFinger(const QPointF &grab, const QPointF &raw, int dir, const BookMetrics &m) const;
    QPointF keyboardFingerAt(const ActiveCurl &c, qreal t, const BookMetrics &m) const;
    void finalizeCurl(const ActiveCurl &c);

    Backend *m_backend = nullptr;
    Theme *m_theme = nullptr;
    QString m_fontFamily = QStringLiteral("DigitalKhatt New Madina");

    // Current visible pages at rest.
    int m_displayPage = 1;
    bool m_ignoreNextTurnSignal = false;
    bool m_previewFrozen = false;

    // Active curls (supports smooth multi-sheet rapid flipping!).
    QVector<ActiveCurl> m_curls;
    bool m_dragging = false;
    QPointF m_pressPos;
    QPointF m_lastMovePos;
    qint64 m_lastMoveMs = 0;
    qreal m_dragVelX = 0.0;
    bool m_movedEnoughToCurl = false;

    QElapsedTimer m_frameClock;
    qint64 m_lastTickNs = 0;
    QTimer m_animTimer;
    QTimer m_prewarmTimer;
    QList<int> m_prewarmQueue;
    bool m_frameDirty = true;

    // Page image LRU cache (keyed by pageNum * 4 + spineTag).
    // Always populated on the GUI thread BEFORE updatePaintNode runs!
    QHash<int, CachedPage> m_cache;
    QSize m_cachedLeafSize;
    qreal m_cachedDpr = 1.0;
    quint64 m_cacheTick = 0;
    quint64 m_revisionCounter = 1;
};
