#pragma once

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// Renders one undecorated Madinah mushaf page into a HiDPI QImage (for GPU
// texture upload and Apple Books page-curl rendering) and returns word hitboxes.
class MushafRenderer {
public:
    struct HitBox {
        QRectF rect;
        QString key;
    };

    struct Palette {
        QColor paper = QColor("#f8f3e6");
        QColor paperEdge = QColor("#efe7d4");
        QColor ink = QColor("#1a1712");
        QColor subtle = QColor("#6d6455");
        QColor accent = QColor("#d4a853");
        bool dark = false;
        bool tajweed = false;
    };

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
