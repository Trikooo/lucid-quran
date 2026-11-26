#include "bookcurlitem.h"

#include <QCursor>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickWindow>
#include <QSGClipNode>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QSGTextureMaterial>
#include <QSGVertexColorMaterial>
#include <algorithm>
#include <cmath>

#include "backend.h"
#include "theme.h"

namespace {

constexpr qreal kPi = 3.14159265358979323846;

inline int cacheKey(int pageNum, const QString &spineSide) {
    const int tag = (spineSide == "left") ? 1 : (spineSide == "right" ? 2 : 0);
    return pageNum * 4 + tag;
}

// Color helper for QSGGeometry::ColoredPoint2D (premultiplied RGBA).
inline void setColoredVertex(QSGGeometry::ColoredPoint2D &v, float x, float y,
                             int r, int g, int b, float alpha) {
    const float a = qBound(0.0f, alpha, 1.0f);
    v.x = x;
    v.y = y;
    v.r = uchar(qRound(r * a));
    v.g = uchar(qRound(g * a));
    v.b = uchar(qRound(b * a));
    v.a = uchar(qRound(255.0f * a));
}

// Helper to append a colored quad (2 triangles = 6 vertices).
void appendColoredQuad(QVector<QSGGeometry::ColoredPoint2D> &verts,
                       const QPointF &p00, const QPointF &p10,
                       const QPointF &p01, const QPointF &p11,
                       int r00, int g00, int b00, float a00,
                       int r10, int g10, int b10, float a10,
                       int r01, int g01, int b01, float a01,
                       int r11, int g11, int b11, float a11) {
    QSGGeometry::ColoredPoint2D v00, v10, v01, v11;
    setColoredVertex(v00, float(p00.x()), float(p00.y()), r00, g00, b00, a00);
    setColoredVertex(v10, float(p10.x()), float(p10.y()), r10, g10, b10, a10);
    setColoredVertex(v01, float(p01.x()), float(p01.y()), r01, g01, b01, a01);
    setColoredVertex(v11, float(p11.x()), float(p11.y()), r11, g11, b11, a11);
    verts.append(v00);
    verts.append(v10);
    verts.append(v11);
    verts.append(v00);
    verts.append(v11);
    verts.append(v01);
}

void appendSolidRect(QVector<QSGGeometry::ColoredPoint2D> &verts,
                     const QRectF &r, const QColor &c, float alphaMul = 1.0f) {
    const float a = float(c.alphaF()) * alphaMul;
    appendColoredQuad(verts,
                      r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight(),
                      c.red(), c.green(), c.blue(), a,
                      c.red(), c.green(), c.blue(), a,
                      c.red(), c.green(), c.blue(), a,
                      c.red(), c.green(), c.blue(), a);
}

void appendHGradRect(QVector<QSGGeometry::ColoredPoint2D> &verts,
                     const QRectF &r, const QColor &leftC, const QColor &rightC) {
    appendColoredQuad(verts,
                      r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight(),
                      leftC.red(), leftC.green(), leftC.blue(), float(leftC.alphaF()),
                      rightC.red(), rightC.green(), rightC.blue(), float(rightC.alphaF()),
                      leftC.red(), leftC.green(), leftC.blue(), float(leftC.alphaF()),
                      rightC.red(), rightC.green(), rightC.blue(), float(rightC.alphaF()));
}

// Scene graph root node that owns cached GPU textures for rendered pages.
class BookSceneNode : public QSGNode {
public:
    struct TexEntry {
        QSGTexture *texture = nullptr;
        quint64 revision = 0;
    };

    ~BookSceneNode() override {
        clearTextures();
    }

    void clearTextures() {
        for (auto it = textures.begin(); it != textures.end(); ++it)
            delete it.value().texture;
        textures.clear();
        delete softwareFrameTex;
        softwareFrameTex = nullptr;
    }

    QSGTexture *replaceSoftwareTexture(QQuickWindow *win, const QImage &img) {
        delete softwareFrameTex;
        softwareFrameTex = win->createTextureFromImage(img);
        if (softwareFrameTex)
            softwareFrameTex->setFiltering(QSGTexture::Linear);
        return softwareFrameTex;
    }

    QSGTexture *textureFor(QQuickWindow *win, int key, const QImage &img, quint64 rev) {
        auto it = textures.find(key);
        if (it != textures.end() && it.value().revision == rev && it.value().texture)
            return it.value().texture;
        if (it != textures.end())
            delete it.value().texture;
        QSGTexture *tex = win->createTextureFromImage(img);
        if (tex) {
            tex->setFiltering(QSGTexture::Linear);
            tex->setMipmapFiltering(QSGTexture::Linear);
            tex->setHorizontalWrapMode(QSGTexture::ClampToEdge);
            tex->setVerticalWrapMode(QSGTexture::ClampToEdge);
        }
        textures.insert(key, {tex, rev});
        if (textures.size() > 24) {
            // Keep GPU memory bounded; evict oldest unused keys outside active set.
            auto first = textures.begin();
            if (first.key() != key) {
                delete first.value().texture;
                textures.erase(first);
            }
        }
        return tex;
    }

    QHash<int, TexEntry> textures;
    QSGTexture *softwareFrameTex = nullptr;
};

// Exact software scanline triangle rasterizers used ONLY when Qt Quick runs on
// QSGRendererInterface::Software (e.g., headless --screenshot or software fallback).
// Uses the exact same ColoredPoint2D / TexturedPoint2D meshes as the GPU path!
void rasterizeColoredTriangles(QImage &dst, qreal dpr,
                               const QVector<QSGGeometry::ColoredPoint2D> &verts,
                               const QRectF &clipLogical = QRectF()) {
    const int W = dst.width();
    const int H = dst.height();
    const int clipMinX = clipLogical.isValid() ? qBound(0, int(std::floor(clipLogical.left() * dpr)), W - 1) : 0;
    const int clipMaxX = clipLogical.isValid() ? qBound(0, int(std::ceil(clipLogical.right() * dpr)) - 1, W - 1) : W - 1;
    const int clipMinY = clipLogical.isValid() ? qBound(0, int(std::floor(clipLogical.top() * dpr)), H - 1) : 0;
    const int clipMaxY = clipLogical.isValid() ? qBound(0, int(std::ceil(clipLogical.bottom() * dpr)) - 1, H - 1) : H - 1;

    const float scale = float(dpr);
    for (int i = 0; i + 2 < verts.size(); i += 3) {
        const auto &v0 = verts[i];
        const auto &v1 = verts[i + 1];
        const auto &v2 = verts[i + 2];
        const float x0 = v0.x * scale, y0 = v0.y * scale;
        const float x1 = v1.x * scale, y1 = v1.y * scale;
        const float x2 = v2.x * scale, y2 = v2.y * scale;

        const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (std::fabs(area) < 1e-4f)
            continue;
        const float invArea = 1.0f / area;

        const int minX = qMax(clipMinX, int(std::floor(std::min({x0, x1, x2}))));
        const int maxX = qMin(clipMaxX, int(std::ceil(std::max({x0, x1, x2}))));
        const int minY = qMax(clipMinY, int(std::floor(std::min({y0, y1, y2}))));
        const int maxY = qMin(clipMaxY, int(std::ceil(std::max({y0, y1, y2}))));

        for (int py = minY; py <= maxY; ++py) {
            auto *row = reinterpret_cast<QRgb *>(dst.scanLine(py));
            const float fy = float(py) + 0.5f;
            for (int px = minX; px <= maxX; ++px) {
                const float fx = float(px) + 0.5f;
                const float w0 = ((x1 - fx) * (y2 - fy) - (y1 - fy) * (x2 - fx)) * invArea;
                if (w0 < -1e-4f) continue;
                const float w1 = ((x2 - fx) * (y0 - fy) - (y2 - fy) * (x0 - fx)) * invArea;
                if (w1 < -1e-4f) continue;
                const float w2 = 1.0f - w0 - w1;
                if (w2 < -1e-4f) continue;

                const int sr = int(w0 * v0.r + w1 * v1.r + w2 * v2.r + 0.5f);
                const int sg = int(w0 * v0.g + w1 * v1.g + w2 * v2.g + 0.5f);
                const int sb = int(w0 * v0.b + w1 * v1.b + w2 * v2.b + 0.5f);
                const int sa = int(w0 * v0.a + w1 * v1.a + w2 * v2.a + 0.5f);
                if (sa <= 0)
                    continue;
                if (sa >= 255) {
                    row[px] = qRgba(qMin(255, sr), qMin(255, sg), qMin(255, sb), 255);
                } else {
                    const QRgb d = row[px];
                    const int invA = 255 - sa;
                    const int dr = qMin(255, sr + ((qRed(d) * invA) >> 8));
                    const int dg = qMin(255, sg + ((qGreen(d) * invA) >> 8));
                    const int db = qMin(255, sb + ((qBlue(d) * invA) >> 8));
                    row[px] = qRgba(dr, dg, db, 255);
                }
            }
        }
    }
}

void rasterizeTexturedTriangles(QImage &dst, qreal dpr,
                                const QVector<QSGGeometry::TexturedPoint2D> &verts,
                                const QImage &src) {
    if (src.isNull() || src.width() < 2 || src.height() < 2)
        return;
    const int W = dst.width();
    const int H = dst.height();
    const int sw = src.width();
    const int sh = src.height();
    const float swMax = float(sw - 1);
    const float shMax = float(sh - 1);
    const float scale = float(dpr);

    for (int i = 0; i + 2 < verts.size(); i += 3) {
        const auto &v0 = verts[i];
        const auto &v1 = verts[i + 1];
        const auto &v2 = verts[i + 2];
        const float x0 = v0.x * scale, y0 = v0.y * scale;
        const float x1 = v1.x * scale, y1 = v1.y * scale;
        const float x2 = v2.x * scale, y2 = v2.y * scale;

        const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (std::fabs(area) < 1e-4f)
            continue;
        const float invArea = 1.0f / area;

        const int minX = qMax(0, int(std::floor(std::min({x0, x1, x2}))));
        const int maxX = qMin(W - 1, int(std::ceil(std::max({x0, x1, x2}))));
        const int minY = qMax(0, int(std::floor(std::min({y0, y1, y2}))));
        const int maxY = qMin(H - 1, int(std::ceil(std::max({y0, y1, y2}))));

        for (int py = minY; py <= maxY; ++py) {
            auto *row = reinterpret_cast<QRgb *>(dst.scanLine(py));
            const float fy = float(py) + 0.5f;
            for (int px = minX; px <= maxX; ++px) {
                const float fx = float(px) + 0.5f;
                const float w0 = ((x1 - fx) * (y2 - fy) - (y1 - fy) * (x2 - fx)) * invArea;
                if (w0 < -1e-4f) continue;
                const float w1 = ((x2 - fx) * (y0 - fy) - (y2 - fy) * (x0 - fx)) * invArea;
                if (w1 < -1e-4f) continue;
                const float w2 = 1.0f - w0 - w1;
                if (w2 < -1e-4f) continue;

                const float u = qBound(0.0f, w0 * v0.tx + w1 * v1.tx + w2 * v2.tx, 1.0f) * swMax;
                const float v = qBound(0.0f, w0 * v0.ty + w1 * v1.ty + w2 * v2.ty, 1.0f) * shMax;
                const int ix0 = int(u);
                const int iy0 = int(v);
                const int ix1 = qMin(sw - 1, ix0 + 1);
                const int iy1 = qMin(sh - 1, iy0 + 1);
                const float fu = u - float(ix0);
                const float fv = v - float(iy0);

                const auto *sr0 = reinterpret_cast<const QRgb *>(src.constScanLine(iy0));
                const auto *sr1 = reinterpret_cast<const QRgb *>(src.constScanLine(iy1));
                const QRgb c00 = sr0[ix0], c10 = sr0[ix1], c01 = sr1[ix0], c11 = sr1[ix1];
                const float a00 = (1.0f - fu) * (1.0f - fv);
                const float a10 = fu * (1.0f - fv);
                const float a01 = (1.0f - fu) * fv;
                const float a11 = fu * fv;
                const int r = int(a00 * qRed(c00) + a10 * qRed(c10) + a01 * qRed(c01) + a11 * qRed(c11) + 0.5f);
                const int g = int(a00 * qGreen(c00) + a10 * qGreen(c10) + a01 * qGreen(c01) + a11 * qGreen(c11) + 0.5f);
                const int b = int(a00 * qBlue(c00) + a10 * qBlue(c10) + a01 * qBlue(c01) + a11 * qBlue(c11) + 0.5f);
                row[px] = qRgba(r, g, b, 255);
            }
        }
    }
}

QSGGeometryNode *makeColoredNode(const QVector<QSGGeometry::ColoredPoint2D> &verts) {
    if (verts.isEmpty())
        return nullptr;
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), verts.size());
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    memcpy(geom->vertexData(), verts.constData(), size_t(verts.size()) * sizeof(QSGGeometry::ColoredPoint2D));
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new QSGVertexColorMaterial();
    mat->setFlag(QSGMaterial::Blending, true);
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

QSGGeometryNode *makeTexturedNode(const QVector<QSGGeometry::TexturedPoint2D> &verts, QSGTexture *tex) {
    if (verts.isEmpty() || !tex)
        return nullptr;
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), verts.size());
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    memcpy(geom->vertexData(), verts.constData(), size_t(verts.size()) * sizeof(QSGGeometry::TexturedPoint2D));
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new QSGTextureMaterial();
    mat->setTexture(tex);
    mat->setFiltering(QSGTexture::Linear);
    mat->setMipmapFiltering(QSGTexture::Linear);
    mat->setFlag(QSGMaterial::Blending, false);
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

} // namespace

BookCurlItem::BookCurlItem(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    m_frameClock.start();
    m_prewarmTimer.setSingleShot(true);
    m_prewarmTimer.setInterval(90);
    connect(&m_prewarmTimer, &QTimer::timeout, this, &BookCurlItem::prewarmAdjacent);
}

BookCurlItem::~BookCurlItem() = default;

QObject *BookCurlItem::backendObject() const { return m_backend; }

void BookCurlItem::setBackendObject(QObject *obj) {
    auto *b = qobject_cast<Backend *>(obj);
    if (b == m_backend)
        return;
    if (m_backend)
        disconnect(m_backend, nullptr, this, nullptr);
    m_backend = b;
    if (m_backend) {
        m_displayPage = m_backend->page();
        connect(m_backend, &Backend::turned, this, &BookCurlItem::onTurned);
        connect(m_backend, &Backend::viewModeChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::selectionChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::bookmarksChanged, this, &BookCurlItem::onBackendStateChanged);
    }
    invalidateCache();
    emit backendChanged();
    update();
}

QObject *BookCurlItem::themeObject() const { return m_theme; }

void BookCurlItem::setThemeObject(QObject *obj) {
    auto *t = qobject_cast<Theme *>(obj);
    if (t == m_theme)
        return;
    if (m_theme)
        disconnect(m_theme, nullptr, this, nullptr);
    m_theme = t;
    if (m_theme) {
        connect(m_theme, &Theme::changed, this, &BookCurlItem::onThemeChanged);
        connect(m_theme, &Theme::paperChanged, this, &BookCurlItem::onThemeChanged);
    }
    invalidateCache();
    emit themeChanged();
    update();
}

void BookCurlItem::setFontFamily(const QString &family) {
    if (family == m_fontFamily)
        return;
    m_fontFamily = family;
    invalidateCache();
    emit appearanceChanged();
    update();
}

BookCurlItem::BookMetrics BookCurlItem::computeMetrics() const {
    BookMetrics m;
    const qreal w = width();
    const qreal h = height();
    if (w <= 20 || h <= 20)
        return m;

    const bool single = m_backend && m_backend->singlePage();
    const qreal progress = m_backend ? qBound(0.0, qreal(m_displayPage - 1) / 603.0, 1.0) : 0.0;

    m.coverRimX = 6.0;
    m.coverRimY = 5.0;

    // Physical stacked page-block thickness on outer edges: thick on the left
    // at Page 1 (602 unread pages), shifting smoothly to the right by Page 604!
    if (single) {
        m.leftStackW = 5.0 + 11.0 * (1.0 - progress);
        m.rightStackW = 4.0;
    } else {
        m.leftStackW = 5.0 + 15.0 * (1.0 - progress);
        m.rightStackW = 5.0 + 15.0 * progress;
    }

    const qreal innerLeft = m.coverRimX + m.leftStackW;
    const qreal innerRight = w - m.coverRimX - m.rightStackW;
    const qreal innerTop = m.coverRimY;
    const qreal innerBottom = h - m.coverRimY;

    m.innerRect = QRectF(innerLeft, innerTop, qMax(40.0, innerRight - innerLeft), qMax(40.0, innerBottom - innerTop));
    m.leafW = single ? m.innerRect.width() : m.innerRect.width() * 0.5;
    m.leafH = m.innerRect.height();
    return m;
}

MushafRenderer::Palette BookCurlItem::currentPalette() const {
    MushafRenderer::Palette pal;
    if (m_theme) {
        pal.paper = QColor(m_theme->paper());
        pal.paperEdge = QColor(m_theme->paperEdge());
        pal.ink = QColor(m_theme->ink());
        pal.subtle = QColor(m_theme->inkSubtle());
        pal.accent = QColor(m_theme->accent());
        pal.dark = (m_theme->paperMode() == Theme::Night);
    }
    return pal;
}

QString BookCurlItem::spineSideForPage(int pageNum) const {
    if (!m_backend || m_backend->singlePage())
        return QStringLiteral("right");
    // Odd pages sit on the right (spine on left); even pages sit on the left (spine on right).
    return (pageNum % 2 == 1) ? QStringLiteral("left") : QStringLiteral("right");
}

void BookCurlItem::invalidateCache() {
    m_cache.clear();
    m_revisionCounter++;
    m_prewarmTimer.start();
}

void BookCurlItem::trimCache() {
    while (m_cache.size() > 18) {
        int oldestKey = -1;
        quint64 oldestTick = UINT64_MAX;
        for (auto it = m_cache.constBegin(); it != m_cache.constEnd(); ++it) {
            if (it.value().lastUsed < oldestTick) {
                oldestTick = it.value().lastUsed;
                oldestKey = it.key();
            }
        }
        if (oldestKey < 0)
            break;
        m_cache.remove(oldestKey);
    }
}

const BookCurlItem::CachedPage &BookCurlItem::ensurePage(int pageNum, const QString &spineSide) {
    const BookMetrics m = computeMetrics();
    const QSize logicalSize(qMax(16, qRound(m.leafW)), qMax(16, qRound(m.leafH)));
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;

    if (logicalSize != m_cachedLeafSize || qAbs(dpr - m_cachedDpr) > 0.01) {
        m_cache.clear();
        m_cachedLeafSize = logicalSize;
        m_cachedDpr = dpr;
    }

    const int key = cacheKey(pageNum, spineSide);
    auto it = m_cache.find(key);
    if (it != m_cache.end()) {
        it.value().lastUsed = ++m_cacheTick;
        return it.value();
    }

    CachedPage entry;
    const QVariantMap data = (m_backend && pageNum >= 1 && pageNum <= m_backend->totalPages())
        ? m_backend->pageData(pageNum)
        : QVariantMap();
    entry.image = MushafRenderer::renderPage(
        data, logicalSize, dpr, m_fontFamily, spineSide, currentPalette(),
        m_backend ? m_backend->selectedKey() : QString(),
        m_backend ? m_backend->bookmarkKeys() : QStringList(),
        &entry.hitBoxes);
    entry.revision = ++m_revisionCounter;
    entry.lastUsed = ++m_cacheTick;
    auto inserted = m_cache.insert(key, std::move(entry));
    trimCache();
    return inserted.value();
}

void BookCurlItem::prewarmAdjacent() {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    const bool single = m_backend->singlePage();
    const int base = single ? m_displayPage : m_backend->spreadStartFor(m_displayPage);
    QList<int> pages;
    if (single) {
        pages << base << base + 1 << base - 1 << base + 2;
    } else {
        pages << base << base + 1 << base + 2 << base + 3 << base - 2 << base - 1;
    }
    for (int p : pages) {
        if (p >= 1 && p <= m_backend->totalPages())
            ensurePage(p, spineSideForPage(p));
    }
}

void BookCurlItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        invalidateCache();
        update();
    }
}

void BookCurlItem::onThemeChanged() {
    invalidateCache();
    update();
}

void BookCurlItem::onBackendStateChanged() {
    if (m_backend)
        m_displayPage = m_backend->page();
    invalidateCache();
    update();
}

QPointF BookCurlItem::constrainFinger(const QPointF &grab, const QPointF &raw,
                                      int dir, const BookMetrics &m) const {
    const bool single = m_backend && m_backend->singlePage();
    const qreal spineX = single ? m.leafW : m.leafW;

    QPointF f = raw;
    // Clamp softly within extended vertical range so corners peel diagonally without flipping upside down.
    f.setY(qBound(-m.leafH * 0.18, f.y(), m.leafH * 1.18));

    // Keep finger on the active side of the grab anchor.
    if (dir > 0)
        f.setX(qBound(2.0, f.x(), single ? m.leafW * 1.98 : m.leafW * 2.0));
    else
        f.setX(qBound(0.0, f.x(), m.leafW * 2.0 - 2.0));

    // Constrain to the two circular spine hinge arcs (top spine and bottom spine)
    // so the bound paper sheet NEVER stretches or tears off the book spine!
    const QPointF topSpine(spineX, 0.0);
    const QPointF botSpine(spineX, m.leafH);

    auto clampToCircle = [](const QPointF &pt, const QPointF &center, qreal maxR) {
        const QPointF d = pt - center;
        const qreal len = std::hypot(d.x(), d.y());
        if (len > maxR && len > 1e-4)
            return center + d * (maxR / len);
        return pt;
    };

    const qreal rTop = std::hypot(grab.x() - topSpine.x(), grab.y() - topSpine.y());
    const qreal rBot = std::hypot(grab.x() - botSpine.x(), grab.y() - botSpine.y());

    // Two iterations enforce both spine circle constraints cleanly.
    for (int i = 0; i < 2; ++i) {
        f = clampToCircle(f, topSpine, rTop);
        f = clampToCircle(f, botSpine, rBot);
    }
    return f;
}

QPointF BookCurlItem::keyboardFingerAt(const ActiveCurl &c, qreal t, const BookMetrics &m) const {
    // Snappy, paper-light Apple Books trajectory: soft zero-jerk lift-off,
    // brisk immediate sweep across the spine, and whisper-soft settling landing.
    const qreal u = qBound(0.0, t, 1.0);
    const qreal e = (u < 0.12)
        ? (u / 0.12) * (u / 0.12) * 0.14
        : 0.14 + 0.86 * (1.0 - std::pow(1.0 - (u - 0.12) / 0.88, 2.25));
    const qreal arcLift = std::sin(e * kPi) * m.leafH * 0.11;
    QPointF raw(c.startFinger.x() + (c.targetFinger.x() - c.startFinger.x()) * e,
                c.startFinger.y() + (c.targetFinger.y() - c.startFinger.y()) * e - arcLift);
    return constrainFinger(c.grabLocal, raw, c.dir, m);
}

void BookCurlItem::onTurned(int fromPage, int toPage, int direction) {
    if (m_ignoreNextTurnSignal) {
        m_ignoreNextTurnSignal = false;
        return;
    }
    if (!m_backend || m_previewFrozen)
        return;

    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();
    const bool wasFlipping = flipping();

    // If a rapid keyboard press arrives while curls are already in flight,
    // briskly speed up older sheets and peel the new sheet seamlessly right behind them!
    for (ActiveCurl &existing : m_curls) {
        existing.durationMs = qMin(existing.durationMs, 260.0);
    }
    while (m_curls.size() >= 4) {
        finalizeCurl(m_curls.first());
        m_curls.removeFirst();
    }

    ActiveCurl curl;
    curl.dir = direction >= 0 ? 1 : -1;
    curl.single = single;
    curl.interactive = false;
    curl.commitOnFinish = true;
    curl.backendCommitted = true;
    curl.durationMs = m_curls.isEmpty() ? 480.0 : 270.0;

    if (single) {
        curl.frontPage = (curl.dir > 0) ? fromPage : toPage;
        curl.backPage = (curl.dir > 0) ? toPage : fromPage;
        curl.underPage = (curl.dir > 0) ? toPage : fromPage;
        curl.oppositePage = 0;
        curl.grabLocal = QPointF(0.0, m.leafH * 0.78);
        curl.startFinger = (curl.dir > 0) ? QPointF(4.0, m.leafH * 0.78) : QPointF(m.leafW * 1.92, m.leafH * 0.76);
        curl.targetFinger = (curl.dir > 0) ? QPointF(m.leafW * 1.96, m.leafH * 0.78) : QPointF(2.0, m.leafH * 0.78);
        curl.fingerLocal = curl.startFinger;
    } else {
        const int oldStart = m_backend->spreadStartFor(fromPage);
        const int newStart = m_backend->spreadStartFor(toPage);
        if (oldStart == newStart) {
            m_displayPage = toPage;
            update();
            return;
        }
        const int oldRight = oldStart;
        const int oldLeft = (oldStart + 1 <= m_backend->totalPages()) ? oldStart + 1 : 0;
        const int newRight = newStart;
        const int newLeft = (newStart + 1 <= m_backend->totalPages()) ? newStart + 1 : 0;

        if (curl.dir > 0) {
            // Forward (Arabic RTL): LEFT page curls LEFT -> RIGHT over spine!
            curl.frontPage = oldLeft;
            curl.backPage = newRight;
            curl.underPage = newLeft;
            curl.oppositePage = oldRight;
            curl.grabLocal = QPointF(0.0, m.leafH * 0.78);
            curl.startFinger = QPointF(4.0, m.leafH * 0.78);
            curl.targetFinger = QPointF(m.leafW * 2.0, m.leafH * 0.78);
        } else {
            // Backward: RIGHT page curls RIGHT -> LEFT over spine!
            curl.frontPage = oldRight;
            curl.backPage = newLeft;
            curl.underPage = newRight;
            curl.oppositePage = oldLeft;
            curl.grabLocal = QPointF(m.leafW * 2.0, m.leafH * 0.78);
            curl.startFinger = QPointF(m.leafW * 2.0 - 4.0, m.leafH * 0.78);
            curl.targetFinger = QPointF(0.0, m.leafH * 0.78);
        }
        curl.fingerLocal = curl.startFinger;
    }

    // Ensure textures are ready immediately.
    if (curl.frontPage > 0) ensurePage(curl.frontPage, spineSideForPage(curl.frontPage));
    if (curl.backPage > 0) ensurePage(curl.backPage, spineSideForPage(curl.backPage));
    if (curl.underPage > 0) ensurePage(curl.underPage, spineSideForPage(curl.underPage));
    if (curl.oppositePage > 0) ensurePage(curl.oppositePage, spineSideForPage(curl.oppositePage));

    m_curls.append(curl);
    m_lastTickNs = m_frameClock.nsecsElapsed();
    if (!wasFlipping)
        emit flippingChanged();
    update();
}

void BookCurlItem::previewCurl(qreal progress, qreal grabYRatio) {
    if (!m_backend)
        return;
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();
    m_curls.clear();
    m_dragging = false;
    m_previewFrozen = true;

    ActiveCurl curl;
    curl.dir = 1;
    curl.single = single;
    curl.interactive = false;
    curl.progress = qBound(0.0, progress, 1.0);

    const qreal gy = qBound(0.08, grabYRatio, 0.92) * m.leafH;
    if (single) {
        const int p = m_backend->page();
        const int nextP = qMin(m_backend->totalPages(), p + 1);
        curl.frontPage = p;
        curl.backPage = nextP;
        curl.underPage = nextP;
        curl.grabLocal = QPointF(0.0, gy);
        curl.startFinger = QPointF(4.0, gy);
        curl.targetFinger = QPointF(m.leafW * 1.96, gy);
    } else {
        const int s = m_backend->spreadStartFor(m_backend->page());
        const int ns = qMin(m_backend->totalPages() - 1, s + 2);
        curl.frontPage = s + 1;
        curl.backPage = ns;
        curl.underPage = ns + 1;
        curl.oppositePage = s;
        curl.grabLocal = QPointF(0.0, gy);
        curl.startFinger = QPointF(4.0, gy);
        curl.targetFinger = QPointF(m.leafW * 2.0, gy);
    }
    curl.fingerLocal = keyboardFingerAt(curl, curl.progress, m);
    m_curls.append(curl);
    emit flippingChanged();
    update();
}

void BookCurlItem::finalizeCurl(const ActiveCurl &c) {
    if (!m_backend)
        return;
    if (c.commitOnFinish) {
        if (!c.backendCommitted) {
            m_ignoreNextTurnSignal = true;
            if (c.dir > 0) m_backend->nextTurn();
            else m_backend->previousTurn();
        }
        m_displayPage = m_backend->page();
    }
    m_prewarmTimer.start();
}

void BookCurlItem::advanceAnimations() {
    if (m_previewFrozen || m_curls.isEmpty())
        return;

    const qint64 nowNs = m_frameClock.nsecsElapsed();
    qreal dtMs = (m_lastTickNs > 0) ? qreal(nowNs - m_lastTickNs) / 1e6 : 16.0;
    dtMs = qBound(1.0, dtMs, 42.0); // Clamp frame delta so hiccups never jump.
    m_lastTickNs = nowNs;

    const BookMetrics m = computeMetrics();
    bool anyAnimating = false;

    for (int i = 0; i < m_curls.size(); ) {
        ActiveCurl &c = m_curls[i];
        if (c.interactive) {
            ++i;
            continue;
        }
        c.elapsedMs += dtMs;
        const qreal t = qBound(0.0, c.elapsedMs / qMax(1.0, c.durationMs), 1.0);
        c.progress = t;
        c.fingerLocal = keyboardFingerAt(c, t, m);

        if (t >= 1.0) {
            const ActiveCurl done = c;
            m_curls.removeAt(i);
            finalizeCurl(done);
        } else {
            anyAnimating = true;
            ++i;
        }
    }

    if (m_curls.isEmpty() && !m_dragging)
        emit flippingChanged();

    if (anyAnimating)
        update();
}

void BookCurlItem::mousePressEvent(QMouseEvent *event) {
    if (!m_backend || m_previewFrozen) {
        event->ignore();
        return;
    }
    const QPointF pos = event->position();
    m_pressPos = pos;
    m_lastMovePos = pos;
    m_lastMoveMs = m_frameClock.elapsed();
    m_dragVelX = 0.0;
    m_movedEnoughToCurl = false;
    m_dragging = true;
    event->accept();
}

void BookCurlItem::mouseMoveEvent(QMouseEvent *event) {
    if (!m_dragging || !m_backend)
        return;

    const BookMetrics m = computeMetrics();
    const QPointF pos = event->position();
    const qint64 nowMs = m_frameClock.elapsed();
    const qreal dt = qMax(1.0, qreal(nowMs - m_lastMoveMs));
    const qreal instVx = (pos.x() - m_lastMovePos.x()) / (dt / 1000.0);
    m_dragVelX = m_dragVelX * 0.55 + instVx * 0.45;
    m_lastMovePos = pos;
    m_lastMoveMs = nowMs;

    const QPointF delta = pos - m_pressPos;
    if (!m_movedEnoughToCurl) {
        if (std::hypot(delta.x(), delta.y()) < 8.0)
            return;

        // Decide curl direction from where the user grabbed & dragged.
        const bool single = m_backend->singlePage();
        const QPointF localPress = m_pressPos - m.innerRect.topLeft();
        int dir = 0;
        if (single) {
            dir = (delta.x() >= 0) ? 1 : -1;
        } else {
            if (localPress.x() < m.leafW && delta.x() >= -6.0)
                dir = 1;  // Grabbed left page -> peel LEFT to RIGHT (next spread)
            else if (localPress.x() >= m.leafW && delta.x() <= 6.0)
                dir = -1; // Grabbed right page -> peel RIGHT to LEFT (prev spread)
            else
                dir = (delta.x() >= 0) ? 1 : -1;
        }

        // Verify there is a next/previous page to turn to.
        const int curStart = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
        if (dir > 0 && (single ? curStart >= m_backend->totalPages() : curStart + 2 > m_backend->totalPages())) {
            m_dragging = false;
            return;
        }
        if (dir < 0 && (single ? curStart <= 1 : curStart - 2 < 1)) {
            m_dragging = false;
            return;
        }

        // Finish any in-flight keyboard curl cleanly before starting interactive drag.
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }

        ActiveCurl curl;
        curl.dir = dir;
        curl.single = single;
        curl.interactive = true;
        curl.backendCommitted = false;
        const qreal grabY = qBound(m.leafH * 0.06, localPress.y(), m.leafH * 0.94);

        if (single) {
            const int p = m_backend->page();
            const int targetP = (dir > 0) ? p + 1 : p - 1;
            curl.frontPage = (dir > 0) ? p : targetP;
            curl.backPage = (dir > 0) ? targetP : p;
            curl.underPage = (dir > 0) ? targetP : p;
            curl.grabLocal = QPointF(0.0, grabY);
        } else {
            const int oldRight = curStart;
            const int oldLeft = (curStart + 1 <= m_backend->totalPages()) ? curStart + 1 : 0;
            const int nextStart = (dir > 0) ? curStart + 2 : curStart - 2;
            const int newRight = nextStart;
            const int newLeft = (nextStart + 1 <= m_backend->totalPages()) ? nextStart + 1 : 0;
            if (dir > 0) {
                curl.frontPage = oldLeft;
                curl.backPage = newRight;
                curl.underPage = newLeft;
                curl.oppositePage = oldRight;
                curl.grabLocal = QPointF(0.0, grabY);
            } else {
                curl.frontPage = oldRight;
                curl.backPage = newLeft;
                curl.underPage = newRight;
                curl.oppositePage = oldLeft;
                curl.grabLocal = QPointF(m.leafW * 2.0, grabY);
            }
        }

        m_curls.append(curl);
        m_movedEnoughToCurl = true;
        setCursor(Qt::ClosedHandCursor);
        emit flippingChanged();
    }

    if (!m_curls.isEmpty() && m_curls.last().interactive) {
        ActiveCurl &c = m_curls.last();
        const QPointF localPos = pos - m.innerRect.topLeft();
        c.fingerLocal = constrainFinger(c.grabLocal, localPos, c.dir, m);
        const qreal span = c.single ? m.leafW : m.leafW * 2.0;
        c.progress = (c.dir > 0)
            ? qBound(0.0, c.fingerLocal.x() / qMax(1.0, span), 1.0)
            : qBound(0.0, (span - c.fingerLocal.x()) / qMax(1.0, span), 1.0);
        update();
    }
}

void BookCurlItem::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_dragging)
        return;
    m_dragging = false;
    unsetCursor();

    const BookMetrics m = computeMetrics();
    if (!m_movedEnoughToCurl) {
        // Treat as a verse click!
        const QPointF local = event->position() - m.innerRect.topLeft();
        if (m_backend && m.innerRect.contains(event->position())) {
            const bool single = m_backend->singlePage();
            int clickedPage = 0;
            QPointF pageLocal = local;
            if (single) {
                clickedPage = m_backend->page();
            } else if (local.x() < m.leafW) {
                const int s = m_backend->spreadStartFor(m_backend->page());
                clickedPage = (s + 1 <= m_backend->totalPages()) ? s + 1 : 0;
            } else {
                clickedPage = m_backend->spreadStartFor(m_backend->page());
                pageLocal.setX(local.x() - m.leafW);
            }
            if (clickedPage > 0) {
                const auto &cp = ensurePage(clickedPage, spineSideForPage(clickedPage));
                for (const auto &box : cp.hitBoxes) {
                    if (box.rect.contains(pageLocal)) {
                        emit verseClicked(box.key);
                        break;
                    }
                }
            }
        }
        return;
    }

    if (!m_curls.isEmpty() && m_curls.last().interactive) {
        ActiveCurl &c = m_curls.last();
        c.interactive = false;
        const bool flickForward = (c.dir > 0 && m_dragVelX > 320.0) || (c.dir < 0 && m_dragVelX < -320.0);
        const bool flickBack = (c.dir > 0 && m_dragVelX < -320.0) || (c.dir < 0 && m_dragVelX > 320.0);
        c.commitOnFinish = !flickBack && (c.progress > 0.30 || flickForward);

        c.startFinger = c.fingerLocal;
        if (c.commitOnFinish) {
            const qreal targetX = (c.dir > 0) ? (c.single ? m.leafW * 1.96 : m.leafW * 2.0) : 0.0;
            c.targetFinger = QPointF(targetX, c.grabLocal.y());
            c.durationMs = qBound(180.0, (1.0 - c.progress) * 440.0, 420.0);
        } else {
            const qreal returnX = (c.dir > 0) ? 2.0 : (c.single ? 2.0 : m.leafW * 2.0 - 2.0);
            c.targetFinger = QPointF(returnX, c.grabLocal.y());
            c.durationMs = qBound(160.0, c.progress * 360.0, 340.0);
        }
        c.elapsedMs = 0.0;
        m_lastTickNs = m_frameClock.nsecsElapsed();
        update();
    }
}

void BookCurlItem::mouseUngrabEvent() {
    if (m_dragging) {
        QMouseEvent synth(QEvent::MouseButtonRelease, m_lastMovePos, m_lastMovePos,
                          Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        mouseReleaseEvent(&synth);
    }
}

QSGNode *BookCurlItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *root = static_cast<BookSceneNode *>(oldNode);
    if (!root)
        root = new BookSceneNode();

    // Remove previous frame geometry children while keeping cached GPU textures!
    while (QSGNode *child = root->firstChild()) {
        root->removeChildNode(child);
        delete child;
    }

    QQuickWindow *win = window();
    if (!win || !m_backend || width() <= 20 || height() <= 20)
        return root;

    advanceAnimations();

    const BookMetrics m = computeMetrics();
    const MushafRenderer::Palette pal = currentPalette();
    const bool single = m_backend->singlePage();
    const qreal w = width();
    const qreal h = height();

    const bool softwareMode = (win->rendererInterface()
        && win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software);
    const qreal dpr = win->effectiveDevicePixelRatio();
    QImage swFrame;
    if (softwareMode) {
        swFrame = QImage(qMax(4, qRound(w * dpr)), qMax(4, qRound(h * dpr)),
                         QImage::Format_ARGB32_Premultiplied);
        swFrame.setDevicePixelRatio(dpr);
        swFrame.fill(Qt::black);
    }

    auto emitColored = [&](const QVector<QSGGeometry::ColoredPoint2D> &verts,
                           const QRectF &clipRect = QRectF()) {
        if (verts.isEmpty())
            return;
        if (softwareMode) {
            rasterizeColoredTriangles(swFrame, dpr, verts, clipRect);
        } else if (auto *node = makeColoredNode(verts)) {
            if (clipRect.isValid()) {
                auto *clip = new QSGClipNode();
                clip->setIsRectangular(true);
                clip->setClipRect(clipRect);
                clip->appendChildNode(node);
                root->appendChildNode(clip);
            } else {
                root->appendChildNode(node);
            }
        }
    };

    auto emitTextured = [&](const QVector<QSGGeometry::TexturedPoint2D> &verts,
                            const QImage &srcImg, QSGTexture *tex) {
        if (verts.isEmpty())
            return;
        if (softwareMode) {
            rasterizeTexturedTriangles(swFrame, dpr, verts, srcImg);
        } else if (tex) {
            if (auto *node = makeTexturedNode(verts, tex))
                root->appendChildNode(node);
        }
    };

    // -------------------- 1. PHYSICAL BOOK COVER & STACKED OUTER EDGES --------------------
    QVector<QSGGeometry::ColoredPoint2D> bookFrameVerts;
    const QColor coverDark = pal.dark ? QColor("#090a0e") : QColor("#241b13");
    const QColor coverMid = pal.dark ? QColor("#151821") : QColor("#3d2e20");
    const QColor coverBevel = pal.dark ? QColor("#232736") : QColor("#594430");
    appendSolidRect(bookFrameVerts, QRectF(0, 0, w, h), coverDark);
    appendSolidRect(bookFrameVerts, QRectF(1.5, 1.5, w - 3.0, h - 3.0), coverMid);
    appendSolidRect(bookFrameVerts, QRectF(3.5, 3.5, w - 7.0, h - 7.0), coverBevel);

    // Subtle recessed paper-block base behind the open leaves.
    const QRectF paperBlockRect(m.coverRimX, m.coverRimY, w - m.coverRimX * 2, h - m.coverRimY * 2);
    appendSolidRect(bookFrameVerts, paperBlockRect, pal.paperEdge);

    // Dynamic stacked page-block striations on the LEFT outer edge!
    {
        const QRectF leftStack(m.coverRimX, m.coverRimY, m.leftStackW, m.leafH);
        const QColor outerTone = pal.dark ? QColor("#0d0f15") : QColor("#cbbba0");
        const QColor midTone = pal.dark ? QColor("#171a23") : QColor("#e3d6be");
        const QColor innerTone = pal.dark ? QColor("#1f232e") : QColor("#f2ead8");
        appendHGradRect(bookFrameVerts,
                        QRectF(leftStack.left(), leftStack.top(), leftStack.width() * 0.45, leftStack.height()),
                        outerTone, midTone);
        appendHGradRect(bookFrameVerts,
                        QRectF(leftStack.left() + leftStack.width() * 0.45, leftStack.top(),
                               leftStack.width() * 0.55, leftStack.height()),
                        midTone, innerTone);

        // Fine vertical paper-sheet striations so the outer edge genuinely looks like stacked pages.
        const int layers = qMax(3, int(m.leftStackW / 2.2));
        const QColor lineCol = pal.dark ? QColor(255, 255, 255, 18) : QColor(74, 56, 32, 54);
        const QColor hiCol = pal.dark ? QColor(0, 0, 0, 45) : QColor(255, 252, 244, 70);
        for (int i = 1; i < layers; ++i) {
            const qreal lx = m.coverRimX + (m.leftStackW * i) / layers;
            appendSolidRect(bookFrameVerts, QRectF(lx, m.coverRimY + 1, 1.0, m.leafH - 2), lineCol);
            appendSolidRect(bookFrameVerts, QRectF(lx + 1.0, m.coverRimY + 1, 0.7, m.leafH - 2), hiCol);
        }
        // Subtle shadow crease where the top sheet sits on top of the stacked block.
        appendHGradRect(bookFrameVerts,
                        QRectF(m.innerRect.left() - 3.5, m.coverRimY, 3.5, m.leafH),
                        QColor(0, 0, 0, 0), QColor(0, 0, 0, pal.dark ? 82 : 40));
    }

    // Dynamic stacked page-block striations on the RIGHT outer edge!
    {
        const QRectF rightStack(m.innerRect.right(), m.coverRimY, m.rightStackW, m.leafH);
        const QColor innerTone = pal.dark ? QColor("#1f232e") : QColor("#f2ead8");
        const QColor midTone = pal.dark ? QColor("#171a23") : QColor("#e3d6be");
        const QColor outerTone = pal.dark ? QColor("#0d0f15") : QColor("#cbbba0");
        appendHGradRect(bookFrameVerts,
                        QRectF(rightStack.left(), rightStack.top(), rightStack.width() * 0.55, rightStack.height()),
                        innerTone, midTone);
        appendHGradRect(bookFrameVerts,
                        QRectF(rightStack.left() + rightStack.width() * 0.55, rightStack.top(),
                               rightStack.width() * 0.45, rightStack.height()),
                        midTone, outerTone);

        const int layers = qMax(3, int(m.rightStackW / 2.2));
        const QColor lineCol = pal.dark ? QColor(255, 255, 255, 18) : QColor(74, 56, 32, 54);
        const QColor hiCol = pal.dark ? QColor(0, 0, 0, 45) : QColor(255, 252, 244, 70);
        for (int i = 1; i < layers; ++i) {
            const qreal rx = m.innerRect.right() + (m.rightStackW * i) / layers;
            appendSolidRect(bookFrameVerts, QRectF(rx, m.coverRimY + 1, 1.0, m.leafH - 2), lineCol);
            appendSolidRect(bookFrameVerts, QRectF(rx - 0.7, m.coverRimY + 1, 0.7, m.leafH - 2), hiCol);
        }
        appendHGradRect(bookFrameVerts,
                        QRectF(m.innerRect.right(), m.coverRimY, 3.5, m.leafH),
                        QColor(0, 0, 0, pal.dark ? 82 : 40), QColor(0, 0, 0, 0));
    }

    // Subtle top & bottom cover-edge shadows framing the paper block.
    appendSolidRect(bookFrameVerts, QRectF(m.coverRimX, m.coverRimY, w - m.coverRimX * 2, 1.5),
                    QColor(0, 0, 0, pal.dark ? 90 : 38));
    appendSolidRect(bookFrameVerts, QRectF(m.coverRimX, h - m.coverRimY - 1.5, w - m.coverRimX * 2, 1.5),
                    QColor(0, 0, 0, pal.dark ? 110 : 48));

    emitColored(bookFrameVerts);

    // Helper to add a flat static page quad.
    auto addFlatPage = [&](int pageNum, const QString &spine, const QRectF &destRect) {
        const auto &cp = ensurePage(pageNum, spine);
        if (softwareMode) {
            QPainter sp(&swFrame);
            sp.setRenderHint(QPainter::SmoothPixmapTransform, true);
            sp.drawImage(destRect, cp.image);
        } else {
            QSGTexture *tex = root->textureFor(win, cacheKey(pageNum, spine), cp.image, cp.revision);
            if (!tex)
                return;
            auto *node = new QSGSimpleTextureNode();
            node->setTexture(tex);
            node->setRect(destRect);
            node->setFiltering(QSGTexture::Linear);
            root->appendChildNode(node);
        }
    };

    // -------------------- 2. BASE STATIC PAGES UNDERNEATH --------------------
    if (m_curls.isEmpty()) {
        if (single) {
            addFlatPage(m_displayPage, QStringLiteral("right"), m.innerRect);
        } else {
            const int s = m_backend->spreadStartFor(m_displayPage);
            const int leftP = (s + 1 <= m_backend->totalPages()) ? s + 1 : 0;
            addFlatPage(leftP, QStringLiteral("right"),
                        QRectF(m.innerRect.left(), m.innerRect.top(), m.leafW, m.leafH));
            addFlatPage(s, QStringLiteral("left"),
                        QRectF(m.innerRect.left() + m.leafW, m.innerRect.top(), m.leafW, m.leafH));
        }
    } else {
        const ActiveCurl &bottom = m_curls.first();
        const ActiveCurl &top = m_curls.last();
        if (single) {
            addFlatPage(top.underPage, QStringLiteral("right"), m.innerRect);
        } else {
            const int baseLeftPage = (top.dir > 0) ? top.underPage : bottom.oppositePage;
            const int baseRightPage = (top.dir > 0) ? bottom.oppositePage : top.underPage;
            addFlatPage(baseLeftPage, QStringLiteral("right"),
                        QRectF(m.innerRect.left(), m.innerRect.top(), m.leafW, m.leafH));
            addFlatPage(baseRightPage, QStringLiteral("left"),
                        QRectF(m.innerRect.left() + m.leafW, m.innerRect.top(), m.leafW, m.leafH));
        }
    }

    // Center hairline crease at the spine.
    if (!single) {
        QVector<QSGGeometry::ColoredPoint2D> spineVerts;
        appendSolidRect(spineVerts,
                        QRectF(m.innerRect.left() + m.leafW - 0.75, m.innerRect.top(), 1.5, m.leafH),
                        pal.dark ? QColor(0, 0, 0, 150) : QColor(74, 58, 36, 62));
        emitColored(spineVerts);
    }

    // -------------------- 3. APPLE BOOKS CYLINDRICAL PAGE-CURL MESHES --------------------
    // Draw from newest (back) to oldest (front) so rapid stacked flips peel cleanly in Z order.
    for (int ci = m_curls.size() - 1; ci >= 0; --ci) {
        const ActiveCurl &c = m_curls[ci];
        const QPointF V = c.fingerLocal - c.grabLocal;
        const qreal dist = std::hypot(V.x(), V.y());
        if (dist < 1.0)
            continue;

        const QPointF N(V.x() / dist, V.y() / dist); // Unit curl direction vector
        const QPointF T(-N.y(), N.x());              // Tangent along the fold line

        // Cylinder radius swells smoothly mid-turn and flattens gently at both ends.
        const qreal bell = std::sin(qBound(0.0, c.progress, 1.0) * kPi);
        qreal R = qMax(1.8, m.leafW * (0.042 + 0.098 * bell));
        qreal piR = kPi * R;

        // Place fold line M so the dragged corner tracks fingerLocal accurately.
        QPointF M = c.grabLocal + N * (0.5 * (dist + piR * qMin(1.0, dist / qMax(1.0, piR))));

        // Guarantee the bound spine edge NEVER tears off the spine hinge!
        const QPointF topSpine(m.leafW, 0.0);
        const QPointF botSpine(m.leafW, m.leafH);
        const qreal sSpineMax = qMax(QPointF::dotProduct(M - topSpine, N),
                                     QPointF::dotProduct(M - botSpine, N));
        if (sSpineMax > 0.0) {
            M -= N * sSpineMax;
            R = qMax(1.5, R * qBound(0.25, 1.0 - sSpineMax / qMax(1.0, piR), 1.0));
            piR = kPi * R;
        }

        const QString frontSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("left") : QStringLiteral("right"));

        const auto &frontCP = ensurePage(c.frontPage, frontSpine);
        const auto &backCP = ensurePage(c.backPage, backSpine);
        QSGTexture *frontTex = softwareMode ? nullptr
            : root->textureFor(win, cacheKey(c.frontPage, frontSpine), frontCP.image, frontCP.revision);
        QSGTexture *backTex = softwareMode ? nullptr
            : root->textureFor(win, cacheKey(c.backPage, backSpine), backCP.image, backCP.revision);
        if (!softwareMode && (!frontTex || !backTex))
            continue;

        const qreal leafOriginX = (!c.single && c.dir < 0) ? m.leafW : 0.0;
        const QPointF bookOrig = m.innerRect.topLeft();
        const QPointF bookCenter(m.innerRect.width() * 0.5, m.innerRect.height() * 0.5);

        // ---- 3a. Soft cast trough shadow onto the uncovered page behind the rolling cylinder ----
        {
            QVector<QSGGeometry::ColoredPoint2D> underShadow;
            const qreal halfLen = std::hypot(m.innerRect.width(), m.innerRect.height());
            const QPointF pA = M - T * halfLen;
            const QPointF pB = M + T * halfLen;

            // Peak right under the visible outer silhouette of the cylinder roll (s ≈ R),
            // feathering softly outward onto the exposed page beneath!
            const float peakAlpha = float((pal.dark ? 0.62 : 0.34) * qBound(0.20, bell * 1.25, 1.0));
            const qreal stops[5] = { R * 0.55, R * 0.96, R * 1.28, R * 1.72, R * 2.25 };
            const float alphas[5] = { peakAlpha * 0.72f, peakAlpha, peakAlpha * 0.46f, peakAlpha * 0.14f, 0.0f };

            for (int si = 0; si < 4; ++si) {
                const QPointF q00 = bookOrig + pA - N * stops[si];
                const QPointF q10 = bookOrig + pA - N * stops[si + 1];
                const QPointF q01 = bookOrig + pB - N * stops[si];
                const QPointF q11 = bookOrig + pB - N * stops[si + 1];
                appendColoredQuad(underShadow, q00, q10, q01, q11,
                                  0, 0, 0, alphas[si],
                                  0, 0, 0, alphas[si + 1],
                                  0, 0, 0, alphas[si],
                                  0, 0, 0, alphas[si + 1]);
            }
            emitColored(underShadow, m.innerRect);
        }

        // ---- 3b. Evaluate 72x24 cylindrical page-curl mesh ----
        constexpr int NX = 72;
        constexpr int NY = 24;
        struct GridPt {
            QPointF pos;
            float u = 0;
            float v = 0;
            qreal s = 0;
            qreal zNorm = 0;   // normalized elevation [0..1] for soft drop shadow
            bool isBack = false;
            float shadeAlpha = 0.0f;
            int shadeRGB = 0;
        };

        QVector<GridPt> grid((NX + 1) * (NY + 1));
        for (int iy = 0; iy <= NY; ++iy) {
            const qreal v = qreal(iy) / NY;
            for (int ix = 0; ix <= NX; ++ix) {
                const qreal u = qreal(ix) / NX;
                const QPointF P(leafOriginX + u * m.leafW, v * m.leafH);
                const qreal s = QPointF::dotProduct(M - P, N);

                GridPt gp;
                gp.u = float(u);
                gp.v = float(v);
                gp.s = s;

                QPointF Q = P;
                qreal zLift = 0.0;
                if (s <= 0.0) {
                    Q = P;
                    gp.isBack = false;
                    gp.shadeAlpha = 0.0f;
                } else if (s <= piR) {
                    const qreal ang = s / R;
                    const QPointF P0 = P + N * s;
                    Q = P0 - N * (R * std::sin(ang));
                    zLift = R * (1.0 - std::cos(ang));

                    if (ang <= kPi * 0.5) {
                        gp.isBack = false;
                        // Warm ambient darkening on front paper curving upward toward the roll.
                        gp.shadeRGB = 0;
                        gp.shadeAlpha = float(0.13 * std::pow(std::sin(ang), 1.4) * bell);
                    } else {
                        gp.isBack = true;
                        // Apple Books cylindrical highlight ridge + soft inner roll shading!
                        const qreal ridge = std::exp(-std::pow((ang - kPi * 0.66) / 0.30, 2.0));
                        const qreal edgeDark = std::exp(-std::pow((ang - kPi * 0.50) / 0.14, 2.0));
                        const qreal exitDark = std::exp(-std::pow((ang - kPi) / 0.28, 2.0));
                        if (ridge > 0.32 && !pal.dark) {
                            gp.shadeRGB = 255;
                            gp.shadeAlpha = float(0.30 * ridge * bell);
                        } else if (ridge > 0.45 && pal.dark) {
                            gp.shadeRGB = 215;
                            gp.shadeAlpha = float(0.10 * ridge * bell);
                        } else {
                            gp.shadeRGB = 0;
                            gp.shadeAlpha = float((0.26 * edgeDark + 0.18 * exitDark + 0.08 * (1.0 - ridge)) * bell);
                        }
                    }
                } else {
                    const QPointF P0 = P + N * s;
                    Q = P0 + N * (s - piR);
                    // Paper descends gracefully onto the facing page as it exits the cylinder.
                    const qreal past = s - piR;
                    zLift = 2.0 * R * std::exp(-past / qMax(1.0, m.leafW * 0.32));
                    gp.isBack = true;
                    const qreal fade = std::exp(-past / qMax(1.0, R * 1.45));
                    gp.shadeRGB = 0;
                    gp.shadeAlpha = float(0.16 * fade * bell);
                }

                gp.zNorm = qBound(0.0, zLift / qMax(1.0, 2.0 * R), 1.0);
                // Subtle 3D perspective lift so the curled sheet pops forward without clipping edges.
                const QPointF persp = (Q - bookCenter) * (zLift / 3800.0);
                gp.pos = bookOrig + Q + persp;
                grid[iy * (NX + 1) + ix] = gp;
            }
        }

        QVector<QSGGeometry::TexturedPoint2D> frontVerts;
        QVector<QSGGeometry::ColoredPoint2D> frontShadeVerts;
        QVector<QSGGeometry::TexturedPoint2D> backVerts;
        QVector<QSGGeometry::ColoredPoint2D> backShadeVerts;
        QVector<QSGGeometry::ColoredPoint2D> flapShadowVerts;

        frontVerts.reserve(NX * NY * 6);
        backVerts.reserve(NX * NY * 6);
        frontShadeVerts.reserve(NX * NY * 6);
        backShadeVerts.reserve(NX * NY * 6);
        flapShadowVerts.reserve(NX * NY * 6);

        const QPointF maxShadowShift = N * (R * 0.28 * bell) + QPointF(0, R * 0.10 * bell);

        auto pushTexQuad = [](QVector<QSGGeometry::TexturedPoint2D> &dst,
                              const GridPt &a, const GridPt &b, const GridPt &cPt, const GridPt &d,
                              bool mirrorU) {
            auto mk = [&](const GridPt &g) {
                QSGGeometry::TexturedPoint2D tv;
                tv.set(float(g.pos.x()), float(g.pos.y()), mirrorU ? (1.0f - g.u) : g.u, g.v);
                return tv;
            };
            const auto va = mk(a), vb = mk(b), vc = mk(cPt), vd = mk(d);
            dst.append(va); dst.append(vb); dst.append(vd);
            dst.append(va); dst.append(vd); dst.append(vc);
        };

        const float shadowPeak = float((pal.dark ? 0.34 : 0.20) * bell);

        for (int iy = 0; iy < NY; ++iy) {
            for (int ix = 0; ix < NX; ++ix) {
                const GridPt &a = grid[iy * (NX + 1) + ix];
                const GridPt &b = grid[iy * (NX + 1) + ix + 1];
                const GridPt &cPt = grid[(iy + 1) * (NX + 1) + ix];
                const GridPt &d = grid[(iy + 1) * (NX + 1) + ix + 1];

                const int backCount = int(a.isBack) + int(b.isBack) + int(cPt.isBack) + int(d.isBack);

                // Emit front face for purely-front AND crest-straddling quads (zero hairline seam!).
                if (backCount <= 2) {
                    pushTexQuad(frontVerts, a, b, cPt, d, false);
                    if (a.shadeAlpha > 0.005f || b.shadeAlpha > 0.005f
                        || cPt.shadeAlpha > 0.005f || d.shadeAlpha > 0.005f) {
                        appendColoredQuad(frontShadeVerts, a.pos, b.pos, cPt.pos, d.pos,
                                          a.shadeRGB, a.shadeRGB, a.shadeRGB, a.shadeAlpha,
                                          b.shadeRGB, b.shadeRGB, b.shadeRGB, b.shadeAlpha,
                                          cPt.shadeRGB, cPt.shadeRGB, cPt.shadeRGB, cPt.shadeAlpha,
                                          d.shadeRGB, d.shadeRGB, d.shadeRGB, d.shadeAlpha);
                    }
                }

                if (backCount >= 2) {
                    // Elevation-feathered drop shadow cast onto the opposite page underneath the curled flap!
                    const float sa = shadowPeak * float(a.zNorm);
                    const float sb = shadowPeak * float(b.zNorm);
                    const float sc = shadowPeak * float(cPt.zNorm);
                    const float sd = shadowPeak * float(d.zNorm);
                    if (sa > 0.008f || sb > 0.008f || sc > 0.008f || sd > 0.008f) {
                        appendColoredQuad(flapShadowVerts,
                                          a.pos + maxShadowShift * a.zNorm,
                                          b.pos + maxShadowShift * b.zNorm,
                                          cPt.pos + maxShadowShift * cPt.zNorm,
                                          d.pos + maxShadowShift * d.zNorm,
                                          0, 0, 0, sa, 0, 0, 0, sb, 0, 0, 0, sc, 0, 0, 0, sd);
                    }
                    pushTexQuad(backVerts, a, b, cPt, d, true);
                    if (a.shadeAlpha > 0.005f || b.shadeAlpha > 0.005f
                        || cPt.shadeAlpha > 0.005f || d.shadeAlpha > 0.005f) {
                        appendColoredQuad(backShadeVerts, a.pos, b.pos, cPt.pos, d.pos,
                                          a.shadeRGB, a.shadeRGB, a.shadeRGB, a.shadeAlpha,
                                          b.shadeRGB, b.shadeRGB, b.shadeRGB, b.shadeAlpha,
                                          cPt.shadeRGB, cPt.shadeRGB, cPt.shadeRGB, cPt.shadeAlpha,
                                          d.shadeRGB, d.shadeRGB, d.shadeRGB, d.shadeAlpha);
                    }
                }
            }
        }

        // Layer order: front curling sheet -> front shading -> flap drop shadow -> back curled sheet -> back highlight!
        emitTextured(frontVerts, frontCP.image, frontTex);
        emitColored(frontShadeVerts);
        emitColored(flapShadowVerts, m.innerRect);
        emitTextured(backVerts, backCP.image, backTex);
        emitColored(backShadeVerts);
    }

    if (softwareMode) {
        if (QSGTexture *frameTex = root->replaceSoftwareTexture(win, swFrame)) {
            auto *node = new QSGSimpleTextureNode();
            node->setTexture(frameTex);
            node->setRect(QRectF(0, 0, w, h));
            node->setFiltering(QSGTexture::Linear);
            root->appendChildNode(node);
        }
    }

    return root;
}
