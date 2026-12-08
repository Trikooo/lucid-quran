#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include "booklighting.h"

// Renders one undecorated Madinah mushaf page into a HiDPI QImage (for GPU
// texture upload and Apple Books page-curl rendering) and returns word hitboxes.
class MushafRenderer {
public:
    struct HitBox {
        QRectF rect;
        QString key;
    };

    struct HighlightSpan {
        qreal left = 0.0;
        qreal right = 0.0;
        qreal top = 0.0;
        qreal bottom = 0.0;
        qreal minLeft = -1e9;  // hard neighbor boundary so padding never bleeds onto adjacent ayah
        qreal maxRight = 1e9;
    };

    struct PageLayers {
        QImage inkLayer;                                    // Transparent HiDPI ink/ornament layer
        QHash<QString, QVector<HighlightSpan>> verseSpans;  // Exact per-ayah highlight spans
        QVector<HitBox> hitBoxes;
        qreal padX = 0.0;
        qreal rightX = 0.0;
        QString spineSide;
        int pageNum = 0;
        bool valid = false;
    };

    struct Palette {
        QColor paper = QColor("#f8f3e6");
        QColor paperEdge = QColor("#efe7d4");
        QColor ink = QColor("#2c2720");
        QColor subtle = QColor("#6d6455");
        QColor accent = QColor("#d4a853");
        bool dark = false;
        bool tajweed = false;
        bool tajweedLegend = false;
        bool paperTexture = true;
        float paperTextureIntensity = 0.65f;
        int lightDirection = BookLighting::TopLeft;
        bool chiaroscuro = true;

        BookLighting::Config lightingConfig() const {
            return { lightDirection, chiaroscuro, paperTexture ? paperTextureIntensity : 0.0f };
        }
    };

    // Single-buffer zero-swizzle fast path (directly produces GPU-ready RGBA8888_Premultiplied
    // with zero inkLayer double-allocation or convertToFormat copy — used during rapid page swings!).
    static QImage renderPageFast(const QVariantMap &page,
                                 const QSize &logicalSize,
                                 qreal dpr,
                                 const QString &fontFamily,
                                 const QString &spineSide,
                                 const Palette &palette,
                                 const QStringList &bookmarkKeys,
                                 QVector<HitBox> *outHitBoxes = nullptr);

    // Renders the static transparent calligraphy/ornament layer + exact per-ayah highlight spans
    // & hitboxes ONCE so changing selectedKey re-composites in < 0.7 ms with zero font reshaping!
    static PageLayers renderPageLayers(const QVariantMap &page,
                                       const QSize &logicalSize,
                                       qreal dpr,
                                       const QString &fontFamily,
                                       const QString &spineSide,
                                       const Palette &palette,
                                       const QStringList &bookmarkKeys);

    // Ultra-fast (< 0.7 ms) paper + selection highlight + cached inkLayer + spine gutter composite.
    static QImage compositePage(const PageLayers &layers,
                                const QSize &logicalSize,
                                qreal dpr,
                                const Palette &palette,
                                const QString &selectedKey);

    static QImage renderPage(const QVariantMap &page,
                             const QSize &logicalSize,
                             qreal dpr,
                             const QString &fontFamily,
                             const QString &spineSide,
                             const Palette &palette,
                             const QString &selectedKey,
                             const QStringList &bookmarkKeys,
                             QVector<HitBox> *outHitBoxes = nullptr);

    static QString arabicDigits(int value);
};
