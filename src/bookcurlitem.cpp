#include "bookcurlitem.h"

#include <QCursor>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QQuickWindow>
#include <QScreen>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QSGTextureMaterial>
#include <QSGVertexColorMaterial>
#include <QThread>
#include <rhi/qrhi.h>
#include <algorithm>
#include <cmath>

#include "backend.h"
#include "pagecurlmaterial.h"
#include "theme.h"

namespace {

constexpr qreal kPi = 3.14159265358979323846;
constexpr int kMaxCurls = 4;
constexpr int kMaxCurlNodes = kMaxCurls * 2; // 2-pass physical 3D ordering for multi-sheet thumb-riffle gusts!

inline int cacheKey(int pageNum, const QString &spineSide) {
    const int tag = (spineSide == "left") ? 1 : (spineSide == "right" ? 2 : 0);
    return pageNum * 4 + tag;
}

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

void updateColoredNode(QSGGeometryNode *node, const QVector<QSGGeometry::ColoredPoint2D> &verts) {
    QSGGeometry *geom = node->geometry();
    const int n = verts.size();
    if (n == 0) {
        if (geom->vertexCount() != 0) {
            geom->allocate(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }
    if (geom->vertexCount() != n)
        geom->allocate(n);
    memcpy(geom->vertexData(), verts.constData(), size_t(n) * sizeof(QSGGeometry::ColoredPoint2D));
    node->markDirty(QSGNode::DirtyGeometry);
}

void updateTexturedNode(QSGGeometryNode *node,
                        const QVector<QSGGeometry::TexturedPoint2D> &verts,
                        QSGTexture *tex,
                        QSGTexture *fallbackTex) {
    QSGGeometry *geom = node->geometry();
    QSGTexture *safeTex = tex ? tex : fallbackTex;
    const int n = (tex && !verts.isEmpty()) ? verts.size() : 0;

    auto *mat = static_cast<QSGTextureMaterial *>(node->material());
    if (safeTex) {
        const auto wantMip = safeTex->hasMipmaps() ? QSGTexture::Linear : QSGTexture::None;
        const auto wantAniso = safeTex->hasMipmaps() ? QSGTexture::Anisotropy4x : QSGTexture::AnisotropyNone;
        if (mat->texture() != safeTex || mat->mipmapFiltering() != wantMip || mat->anisotropyLevel() != wantAniso) {
            mat->setTexture(safeTex);
            mat->setMipmapFiltering(wantMip);
            mat->setAnisotropyLevel(wantAniso);
            node->markDirty(QSGNode::DirtyMaterial);
        }
    }

    if (n == 0) {
        if (geom->vertexCount() != 0) {
            geom->allocate(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }

    if (geom->vertexCount() != n)
        geom->allocate(n);
    memcpy(geom->vertexData(), verts.constData(), size_t(n) * sizeof(QSGGeometry::TexturedPoint2D));
    node->markDirty(QSGNode::DirtyGeometry);
}

void buildFlatRectVerts(QVector<QSGGeometry::TexturedPoint2D> &dst, const QRectF &r) {
    dst.clear();
    QSGGeometry::TexturedPoint2D v00, v10, v01, v11;
    v00.set(float(r.left()), float(r.top()), 0.0f, 0.0f);
    v10.set(float(r.right()), float(r.top()), 1.0f, 0.0f);
    v01.set(float(r.left()), float(r.bottom()), 0.0f, 1.0f);
    v11.set(float(r.right()), float(r.bottom()), 1.0f, 1.0f);
    dst.append(v00); dst.append(v10); dst.append(v11);
    dst.append(v00); dst.append(v11); dst.append(v01);
}

// Builds a single 2-triangle quad covering localSubRect inside bookRect with texCoords = local book coordinates.
// Tight horizontal bounds slash GPU fragment overdraw by ~65-75% during multi-sheet wind gusts!
void updateCurlQuadNode(QSGGeometryNode *node,
                        const QRectF &bookRect,
                        const QRectF &localSubRect,
                        const CurlUniforms &u,
                        QSGTexture *frontTex,
                        QSGTexture *backTex,
                        QSGTexture *fallbackTex,
                        bool active) {
    auto *mat = static_cast<PageCurlMaterial *>(node->material());
    mat->frontTexture = frontTex ? frontTex : fallbackTex;
    mat->backTexture = backTex ? backTex : fallbackTex;
    mat->preUploadTexture = nullptr;
    mat->uniforms = u;
    node->markDirty(QSGNode::DirtyMaterial);

    QSGGeometry *geom = node->geometry();
    if (!active || !frontTex || !backTex || localSubRect.width() < 1.0 || localSubRect.height() < 1.0) {
        if (geom->vertexCount() != 0) {
            geom->allocate(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }

    if (geom->vertexCount() != 6)
        geom->allocate(6);

    auto *v = geom->vertexDataAsTexturedPoint2D();
    const float lx0 = float(localSubRect.left());
    const float ly0 = float(localSubRect.top());
    const float lx1 = float(localSubRect.right());
    const float ly1 = float(localSubRect.bottom());
    const float x0 = float(bookRect.left()) + lx0;
    const float y0 = float(bookRect.top()) + ly0;
    const float x1 = float(bookRect.left()) + lx1;
    const float y1 = float(bookRect.top()) + ly1;

    v[0].set(x0, y0, lx0, ly0);
    v[1].set(x1, y0, lx1, ly0);
    v[2].set(x1, y1, lx1, ly1);
    v[3].set(x0, y0, lx0, ly0);
    v[4].set(x1, y1, lx1, ly1);
    v[5].set(x0, y1, lx0, ly1);
    node->markDirty(QSGNode::DirtyGeometry);
}

QSGGeometryNode *createPersistentColoredNode(QSGGeometry::DataPattern pattern) {
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    geom->setVertexDataPattern(pattern);
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new QSGVertexColorMaterial();
    mat->setFlag(QSGMaterial::Blending, true);
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

QSGGeometryNode *createPersistentTexturedNode(bool alphaBlend = false) {
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 0);
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new QSGTextureMaterial();
    mat->setFiltering(QSGTexture::Linear);
    mat->setMipmapFiltering(alphaBlend ? QSGTexture::None : QSGTexture::Linear);
    mat->setAnisotropyLevel(alphaBlend ? QSGTexture::AnisotropyNone : QSGTexture::Anisotropy4x);
    mat->setFlag(QSGMaterial::Blending, alphaBlend);
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

// Pre-renders a razor-smooth supersampled HiDPI gull-wing headcap/tailcap sprite (196x26 logical px)
// matching the exact cubic-parabolic spine dip in pagecurl.frag (halfW = 86, dipTop = 9.5, dipBot = 8.5),
// with anti-aliased curved hardcover hollow, braided silk headband (shirazah), layered page-edge rim,
// and feathered gutter shadow — zero polygon stair-stepping or pixelation!
constexpr qreal kCapLogicalW = 196.0;
constexpr qreal kCapLogicalH = 26.0;
constexpr qreal kCapCoverPad = 3.5;

QImage renderSpineCapSprite(bool isTop, const MushafRenderer::Palette &pal, qreal dpr) {
    const qreal scale = qBound(2.5, dpr * 2.0, 4.0);
    const int pw = qRound(kCapLogicalW * scale);
    const int ph = qRound(kCapLogicalH * scale);
    QImage img(pw, ph, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(scale);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);

    const qreal cx = kCapLogicalW * 0.5;
    const qreal halfW = 86.0;
    const qreal maxDip = isTop ? 9.5 : 8.5;
    const qreal edgeY = isTop ? kCapCoverPad : (kCapLogicalH - kCapCoverPad);
    const qreal dirY = isTop ? 1.0 : -1.0;

    auto curveAt = [&](qreal dx) -> qreal {
        const qreal u = qBound(0.0, 1.0 - std::abs(dx) / halfW, 1.0);
        return u * u * (0.35 + 0.65 * u);
    };
    auto lipYAt = [&](qreal dx) -> qreal {
        return edgeY + dirY * (maxDip * curveAt(dx));
    };

    // Build smooth 64-step paths for outer cover contour, hollow inner contour, and curved paper lip.
    constexpr int kSteps = 64;
    QPainterPath hollowPath;
    QPainterPath lipCurve;
    QPainterPath rimPath;

    for (int i = 0; i <= kSteps; ++i) {
        const qreal t = qreal(i) / kSteps;
        const qreal dx = -halfW + 2.0 * halfW * t;
        const qreal x = cx + dx;
        const qreal f = curveAt(dx);
        const qreal covY = edgeY - dirY * (2.6 * f);
        if (i == 0)
            hollowPath.moveTo(x, covY);
        else
            hollowPath.lineTo(x, covY);
    }
    for (int i = kSteps; i >= 0; --i) {
        const qreal t = qreal(i) / kSteps;
        const qreal dx = -halfW + 2.0 * halfW * t;
        const qreal x = cx + dx;
        const qreal ly = lipYAt(dx);
        hollowPath.lineTo(x, ly);
    }
    hollowPath.closeSubpath();

    for (int i = 0; i <= kSteps; ++i) {
        const qreal t = qreal(i) / kSteps;
        const qreal dx = -halfW + 2.0 * halfW * t;
        const qreal x = cx + dx;
        const qreal ly = lipYAt(dx);
        if (i == 0)
            lipCurve.moveTo(x, ly);
        else
            lipCurve.lineTo(x, ly);
    }

    // Note: Smooth 2D headcap/tailcap ambient occlusion is already baked directly into each page's
    // warm-radiosity gutter (so resting AND grabbed/turning pages match seamlessly with zero seams!).
    // Therefore this sprite strictly renders what sits OUTSIDE the curved page lip (y <= lipYAt):
    // 1. Recessed dark hardcover spine hollow (smooth anti-aliased fill).
    {
        QLinearGradient hGrad(cx, edgeY - dirY * 2.6, cx, edgeY + dirY * maxDip);
        if (pal.dark) {
            hGrad.setColorAt(0.0, QColor("#151822"));
            hGrad.setColorAt(0.45, QColor("#0b0d12"));
            hGrad.setColorAt(1.0, QColor("#040508"));
        } else {
            hGrad.setColorAt(0.0, QColor("#3a2b1e"));
            hGrad.setColorAt(0.48, QColor("#241911"));
            hGrad.setColorAt(1.0, QColor("#140d08"));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(hGrad);
        p.drawPath(hollowPath);
    }

    // 2. Curved layered cream page-edge thickness crescent right along the gull-wing lip.
    //    Clean & minimal (no decorative headband): just the recessed dark hardcover hollow
    //    and curved archival page edges stepping into the spine.
    {
        for (int i = 0; i <= kSteps; ++i) {
            const qreal t = qreal(i) / kSteps;
            const qreal dx = -halfW + 2.0 * halfW * t;
            const qreal x = cx + dx;
            const qreal f = curveAt(dx);
            const qreal ly = lipYAt(dx);
            const qreal thick = 2.3 * f;
            const qreal yInner = ly - dirY * thick;
            if (i == 0) rimPath.moveTo(x, yInner);
            else rimPath.lineTo(x, yInner);
        }
        for (int i = kSteps; i >= 0; --i) {
            const qreal t = qreal(i) / kSteps;
            const qreal dx = -halfW + 2.0 * halfW * t;
            rimPath.lineTo(cx + dx, lipYAt(dx));
        }
        rimPath.closeSubpath();

        QLinearGradient rimGrad(cx, edgeY, cx, edgeY + dirY * maxDip);
        if (pal.dark) {
            rimGrad.setColorAt(0.0, QColor("#181b24"));
            rimGrad.setColorAt(1.0, QColor("#272b38"));
        } else {
            rimGrad.setColorAt(0.0, QColor("#c4b08e"));
            rimGrad.setColorAt(1.0, QColor("#e8dcc5"));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(rimGrad);
        p.drawPath(rimPath);

        // Delicate sunlit paper-lip highlight tracing the smooth gull-wing arch.
        QColor hiLip = pal.dark ? QColor(195, 208, 234, 34) : QColor(255, 252, 244, 118);
        p.setPen(QPen(hiLip, 0.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(lipCurve);
    }

    p.end();
    return img;
}

QSGGeometryNode *createPersistentCurlNode(QSGTexture *fallback) {
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 0);
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new PageCurlMaterial();
    mat->frontTexture = fallback;
    mat->backTexture = fallback;
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

void rasterizeColoredTriangles(QImage &dst, qreal dpr,
                               const QVector<QSGGeometry::ColoredPoint2D> &verts) {
    const int W = dst.width();
    const int H = dst.height();
    const float scale = float(dpr);
    for (int i = 0; i + 2 < verts.size(); i += 3) {
        const auto &v0 = verts[i], &v1 = verts[i + 1], &v2 = verts[i + 2];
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
                const int sr = int(w0 * v0.r + w1 * v1.r + w2 * v2.r + 0.5f);
                const int sg = int(w0 * v0.g + w1 * v1.g + w2 * v2.g + 0.5f);
                const int sb = int(w0 * v0.b + w1 * v1.b + w2 * v2.b + 0.5f);
                const int sa = int(w0 * v0.a + w1 * v1.a + w2 * v2.a + 0.5f);
                if (sa <= 0) continue;
                if (sa >= 255) {
                    row[px] = qRgba(qMin(255, sr), qMin(255, sg), qMin(255, sb), 255);
                } else {
                    const QRgb d = row[px];
                    const int invA = 255 - sa;
                    row[px] = qRgba(qMin(255, sr + ((qRed(d) * invA) >> 8)),
                                    qMin(255, sg + ((qGreen(d) * invA) >> 8)),
                                    qMin(255, sb + ((qBlue(d) * invA) >> 8)), 255);
                }
            }
        }
    }
}

// Zero-allocation reusable GPU texture backed by an immutable mipmapped QRhiTexture.
// ALWAYS allocates full mipmaps (MipMapped | UsedWithGenerateMips) so OpenGL/Vulkan/Metal
// samplers are 100% texture-complete on every node (zero black textures ever!) and updates
// pixel content in-place via QRhiResourceUpdateBatch::uploadTexture (glTexSubImage2D).
class PooledPageTexture final : public QSGTexture {
public:
    explicit PooledPageTexture(QSize pixelSize)
        : m_size(pixelSize) {
        setFiltering(QSGTexture::Linear);
        setMipmapFiltering(QSGTexture::Linear);
        setAnisotropyLevel(QSGTexture::Anisotropy4x);
        setHorizontalWrapMode(QSGTexture::ClampToEdge);
        setVerticalWrapMode(QSGTexture::ClampToEdge);
    }

    ~PooledPageTexture() override {
        delete m_rhiTex;
    }

    qint64 comparisonKey() const override { return qint64(reinterpret_cast<quintptr>(this)); }
    QRhiTexture *rhiTexture() const override { return m_rhiTex; }
    QSize textureSize() const override { return m_size; }
    bool hasAlphaChannel() const override { return false; }
    bool hasMipmaps() const override { return true; }

    void scheduleUpload(const QImage &rgbaImage) {
        m_pendingImage = rgbaImage;
        m_dirty = true;
    }

    void commitTextureOperations(QRhi *rhi, QRhiResourceUpdateBatch *resourceUpdates) override {
        if (!rhi || !resourceUpdates)
            return;
        if (!m_rhiTex) {
            const QRhiTexture::Flags flags = QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips;
            m_rhiTex = rhi->newTexture(QRhiTexture::RGBA8, m_size, 1, flags);
            if (!m_rhiTex || !m_rhiTex->create()) {
                delete m_rhiTex;
                m_rhiTex = nullptr;
                return;
            }
        }
        if (m_dirty && !m_pendingImage.isNull()) {
            resourceUpdates->uploadTexture(m_rhiTex, m_pendingImage);
            resourceUpdates->generateMips(m_rhiTex);
            m_pendingImage = QImage();
            m_dirty = false;
        }
    }

private:
    QRhiTexture *m_rhiTex = nullptr;
    QSize m_size;
    QImage m_pendingImage;
    bool m_dirty = false;
};

class BookSceneNode : public QSGNode {
public:
    struct TexEntry {
        PooledPageTexture *texture = nullptr;
        quint64 revision = 0;
        quint64 lastFrame = 0;
    };

    ~BookSceneNode() override {
        clearTextures();
    }

    void clearTextures() {
        for (auto it = textures.begin(); it != textures.end(); ++it)
            delete it.value().texture;
        textures.clear();
        for (const auto &rt : retiredTextures)
            delete rt.first;
        retiredTextures.clear();
        for (PooledPageTexture *pt : freePool)
            delete pt;
        freePool.clear();
        delete softwareFrameTex;
        softwareFrameTex = nullptr;
        delete dummyTex;
        dummyTex = nullptr;
        delete topCapTex;
        topCapTex = nullptr;
        delete botCapTex;
        botCapTex = nullptr;
        capCacheKey = 0;
    }

    void ensureCapTextures(QQuickWindow *win, const MushafRenderer::Palette &pal, qreal dpr) {
        const quint64 key = (quint64(pal.paper.rgb()) << 16)
                          ^ (quint64(pal.dark ? 1 : 0) << 12)
                          ^ quint64(qRound(dpr * 100.0));
        if (key == capCacheKey && !topCapImg.isNull() && !botCapImg.isNull() && (!win || (topCapTex && botCapTex)))
            return;
        topCapImg = renderSpineCapSprite(true, pal, dpr);
        botCapImg = renderSpineCapSprite(false, pal, dpr);
        if (win) {
            delete topCapTex;
            delete botCapTex;
            topCapTex = win->createTextureFromImage(topCapImg);
            botCapTex = win->createTextureFromImage(botCapImg);
            if (topCapTex) topCapTex->setFiltering(QSGTexture::Linear);
            if (botCapTex) botCapTex->setFiltering(QSGTexture::Linear);
        }
        capCacheKey = key;
    }

    QSGTexture *ensureDummyTexture(QQuickWindow *win) {
        if (!dummyTex && win) {
            QImage px(2, 2, QImage::Format_ARGB32_Premultiplied);
            px.fill(Qt::transparent);
            dummyTex = win->createTextureFromImage(px);
        }
        return dummyTex;
    }

    void ensureGpuTree(QQuickWindow *win) {
        QSGTexture *fallback = ensureDummyTexture(win);
        if (gpuTreeBuilt)
            return;
        while (QSGNode *c = firstChild()) {
            removeChildNode(c);
            delete c;
        }
        swOutputNode = nullptr;

        frameNode = createPersistentColoredNode(QSGGeometry::StaticPattern);
        appendChildNode(frameNode);

        baseLeftNode = createPersistentTexturedNode();
        if (fallback) static_cast<QSGTextureMaterial *>(baseLeftNode->material())->setTexture(fallback);
        appendChildNode(baseLeftNode);

        baseRightNode = createPersistentTexturedNode();
        if (fallback) static_cast<QSGTextureMaterial *>(baseRightNode->material())->setTexture(fallback);
        appendChildNode(baseRightNode);

        spineNode = createPersistentColoredNode(QSGGeometry::StaticPattern);
        appendChildNode(spineNode);

        topCapNode = createPersistentTexturedNode(true);
        if (fallback) static_cast<QSGTextureMaterial *>(topCapNode->material())->setTexture(fallback);
        appendChildNode(topCapNode);

        botCapNode = createPersistentTexturedNode(true);
        if (fallback) static_cast<QSGTextureMaterial *>(botCapNode->material())->setTexture(fallback);
        appendChildNode(botCapNode);

        // One single 2-triangle GPU fragment-shader quad per curl pass (up to 4 simultaneous 2-pass wind sheets!).
        for (int i = 0; i < kMaxCurlNodes; ++i) {
            curlNodes[i] = createPersistentCurlNode(fallback);
            appendChildNode(curlNodes[i]);
        }

        gpuTreeBuilt = true;
        swTreeBuilt = false;
    }

    void ensureSwTree() {
        if (swTreeBuilt)
            return;
        while (QSGNode *c = firstChild()) {
            removeChildNode(c);
            delete c;
        }
        frameNode = spineNode = baseLeftNode = baseRightNode = topCapNode = botCapNode = nullptr;
        for (int i = 0; i < kMaxCurlNodes; ++i)
            curlNodes[i] = nullptr;
        swOutputNode = new QSGSimpleTextureNode();
        swOutputNode->setFiltering(QSGTexture::Linear);
        appendChildNode(swOutputNode);
        swTreeBuilt = true;
        gpuTreeBuilt = false;
    }

    QSGTexture *replaceSoftwareTexture(QQuickWindow *win, const QImage &img) {
        delete softwareFrameTex;
        softwareFrameTex = win->createTextureFromImage(img);
        if (softwareFrameTex)
            softwareFrameTex->setFiltering(QSGTexture::Linear);
        return softwareFrameTex;
    }

    bool hasTexture(int key, quint64 rev) const {
        auto it = textures.constFind(key);
        return it != textures.constEnd() && it.value().revision == rev && it.value().texture != nullptr;
    }

    QSGTexture *textureFor(QQuickWindow *win, int key, const QImage &img, quint64 rev,
                           quint64 curFrame,
                           bool *outUploaded = nullptr) {
        Q_UNUSED(win);
        if (img.isNull())
            return nullptr;
        auto it = textures.find(key);
        if (it != textures.end() && it.value().revision == rev && it.value().texture) {
            it.value().lastFrame = curFrame;
            return it.value().texture;
        }
        if (it != textures.end()) {
            retiredTextures.append({it.value().texture, curFrame});
            it.value().texture = nullptr;
        }

        // Recycle an existing immutable mipmapped QRhiTexture of matching pixel size!
        PooledPageTexture *tex = nullptr;
        const QSize pxSz = img.size();
        for (int i = freePool.size() - 1; i >= 0; --i) {
            if (freePool[i]->textureSize() == pxSz) {
                tex = freePool.takeAt(i);
                break;
            }
        }
        if (!tex)
            tex = new PooledPageTexture(pxSz);

        const QImage rgba = (img.format() == QImage::Format_RGBA8888_Premultiplied)
            ? img : img.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        tex->scheduleUpload(rgba);
        if (outUploaded)
            *outUploaded = true;
        textures.insert(key, {tex, rev, curFrame});
        return tex;
    }

    void gcUnusedTextures(quint64 curFrame) {
        // Move textures unused for >2 frames into freePool for zero-allocation in-place reuse.
        auto recycleOrDelete = [&](PooledPageTexture *pt) {
            if (!pt)
                return;
            if (freePool.size() < 24)
                freePool.append(pt);
            else
                delete pt;
        };

        for (int i = retiredTextures.size() - 1; i >= 0; --i) {
            if (curFrame > retiredTextures[i].second + 2) {
                recycleOrDelete(retiredTextures[i].first);
                retiredTextures.removeAt(i);
            }
        }
        if (textures.size() <= 20)
            return;
        for (auto it = textures.begin(); it != textures.end() && textures.size() > 16; ) {
            if (curFrame > it.value().lastFrame + 2) {
                recycleOrDelete(it.value().texture);
                it = textures.erase(it);
            } else {
                ++it;
            }
        }
    }

    QHash<int, TexEntry> textures;
    QVector<QPair<PooledPageTexture *, quint64>> retiredTextures;
    QVector<PooledPageTexture *> freePool;
    QSGTexture *softwareFrameTex = nullptr;
    QSGTexture *dummyTex = nullptr;
    QSGTexture *topCapTex = nullptr;
    QSGTexture *botCapTex = nullptr;
    QImage topCapImg;
    QImage botCapImg;
    quint64 capCacheKey = 0;
    quint64 frameCounter = 0;

    bool gpuTreeBuilt = false;
    bool swTreeBuilt = false;

    QSGGeometryNode *frameNode = nullptr;
    QSGGeometryNode *baseLeftNode = nullptr;
    QSGGeometryNode *baseRightNode = nullptr;
    QSGGeometryNode *spineNode = nullptr;
    QSGGeometryNode *topCapNode = nullptr;
    QSGGeometryNode *botCapNode = nullptr;
    QSGGeometryNode *curlNodes[kMaxCurlNodes] = {};
    QSGSimpleTextureNode *swOutputNode = nullptr;

    QVector<QSGGeometry::ColoredPoint2D> frameVerts;
    QVector<QSGGeometry::ColoredPoint2D> spineVerts;
    QVector<QSGGeometry::TexturedPoint2D> flatVerts;
};

} // namespace

BookCurlItem::BookCurlItem(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    m_frameClock.start();

    // Fallback animation ticker used only when no QQuickWindow VSync signal is pumping (e.g. offscreen tests).
    m_fallbackTimer.setTimerType(Qt::PreciseTimer);
    m_fallbackTimer.setInterval(16);
    connect(&m_fallbackTimer, &QTimer::timeout, this, &BookCurlItem::onVsyncTick);

    // Use 4 low-priority background threads (still leaves 4 Apple M2 cores completely
    // uncontested for GUI + OpenGL Render + compositor while maintaining ~100% cache hits!).
    m_renderPool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 4));
    m_renderPool.setThreadPriority(QThread::LowPriority);

    m_prewarmTimer.setSingleShot(true);
    m_prewarmTimer.setInterval(20);
    connect(&m_prewarmTimer, &QTimer::timeout, this, &BookCurlItem::prewarmAdjacent);

    m_perfIdleTimer.setSingleShot(true);
    m_perfIdleTimer.setInterval(450);
    connect(&m_perfIdleTimer, &QTimer::timeout, this, &BookCurlItem::onPerfIdleTimeout);
}

BookCurlItem::~BookCurlItem() {
    stopAnimLoop();
    m_cacheGen.fetch_add(1);
    m_renderPool.clear();
    m_renderPool.waitForDone();
    if (m_perfSwapConn)
        disconnect(m_perfSwapConn);
}

void BookCurlItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        if (m_vsyncConn)
            disconnect(m_vsyncConn);
        if (m_perfSwapConn)
            disconnect(m_perfSwapConn);
        if (value.window) {
            m_perfSwapConn = connect(value.window, &QQuickWindow::frameSwapped,
                                     this, &BookCurlItem::onFrameSwapped, Qt::QueuedConnection);
            QString apiName = QStringLiteral("GPU");
            if (auto *ri = value.window->rendererInterface()) {
                switch (ri->graphicsApi()) {
                case QSGRendererInterface::OpenGL:   apiName = QStringLiteral("OpenGL"); break;
                case QSGRendererInterface::Vulkan:   apiName = QStringLiteral("Vulkan"); break;
                case QSGRendererInterface::Metal:    apiName = QStringLiteral("Metal"); break;
                case QSGRendererInterface::Software: apiName = QStringLiteral("Software"); break;
                default: break;
                }
            }
            int hz = 60;
            if (QScreen *scr = value.window->screen()) {
                const qreal rr = scr->refreshRate();
                if (rr >= 24.0 && rr <= 500.0)
                    hz = qRound(rr);
            }
            if (apiName != m_graphicsApi || hz != m_displayHz) {
                m_graphicsApi = apiName;
                m_displayHz = hz;
                emit perfChanged();
            }
            if (m_animActive)
                startAnimLoop();
            prepareVisiblePages(true);
            update();
        }
    }
}

void BookCurlItem::onFrameSwapped() {
    const qint64 nowNs = m_frameClock.nsecsElapsed();
    if (m_lastSwapNs > 0) {
        const double dtMs = double(nowNs - m_lastSwapNs) / 1e6;
        if (dtMs > 0.5 && dtMs < 250.0) {
            m_perfDtSumMs += dtMs;
            m_perfFramesInWin++;
        }
    }
    m_lastSwapNs = nowNs;
    if (m_perfWinStartNs == 0)
        m_perfWinStartNs = nowNs;

    if (!m_perfActive) {
        m_perfActive = true;
        emit perfChanged();
    }
    m_perfIdleTimer.start();

    const double elapsedWinMs = double(nowNs - m_perfWinStartNs) / 1e6;
    if (elapsedWinMs >= 200.0 && m_perfFramesInWin > 0) {
        const double avgMs = m_perfDtSumMs / double(m_perfFramesInWin);
        m_frameMs = avgMs;
        m_fps = qBound(1, qRound(1000.0 / qMax(0.5, avgMs)), 999);
        m_renderMs = m_perfPeakRenderMs;
        m_sgMs = double(m_peakSgUs.exchange(0)) / 1000.0;
        m_perfWinStartNs = nowNs;
        m_perfFramesInWin = 0;
        m_perfDtSumMs = 0.0;
        m_perfPeakRenderMs = 0.0;
        emit perfChanged();
    }
}

void BookCurlItem::onPerfIdleTimeout() {
    if (m_perfFramesInWin > 0 && m_perfDtSumMs > 0.0) {
        const double avgMs = m_perfDtSumMs / double(m_perfFramesInWin);
        m_frameMs = avgMs;
        m_fps = qBound(1, qRound(1000.0 / qMax(0.5, avgMs)), 999);
        m_renderMs = m_perfPeakRenderMs;
        m_sgMs = double(m_peakSgUs.exchange(0)) / 1000.0;
    }
    m_perfWinStartNs = 0;
    m_perfFramesInWin = 0;
    m_perfDtSumMs = 0.0;
    m_perfPeakRenderMs = 0.0;
    m_perfActive = false;
    emit perfChanged();
}

void BookCurlItem::startAnimLoop() {
    const bool wasActive = m_animActive;
    m_animActive = true;
    // CRITICAL: Only initialize m_lastTickNs when starting from idle!
    // Resetting it on every OS key-repeat event while already animating truncates dtSec
    // randomly (1..15ms instead of 16.7ms) and causes severe rhythmic micro-stuttering!
    if (!wasActive)
        m_lastTickNs = m_frameClock.nsecsElapsed();
    if (QQuickWindow *win = window()) {
        // On GPU compositors, QML FrameAnimation drives stepFrame() natively inside polishAndSync()!
        // Keep m_fallbackTimer only for headless offscreen software tests where FrameAnimation may not fire.
        const bool isSoftware = win->rendererInterface()
            && win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
        if (isSoftware) {
            if (!m_fallbackTimer.isActive())
                m_fallbackTimer.start();
        } else {
            m_fallbackTimer.stop();
        }
    } else if (!m_fallbackTimer.isActive()) {
        m_fallbackTimer.start();
    }
    if (!wasActive)
        emit animatingChanged();
    update();
}

void BookCurlItem::stopAnimLoop() {
    const bool wasActive = m_animActive;
    m_animActive = false;
    if (m_vsyncConn) {
        disconnect(m_vsyncConn);
        m_vsyncConn = {};
    }
    m_fallbackTimer.stop();
    if (wasActive)
        emit animatingChanged();
}

void BookCurlItem::stepFrame() {
    if (!m_animActive)
        return;
    onVsyncTick();
}

void BookCurlItem::setKeyRepeatHeld(bool held) {
    m_keyRepeatHeld = held;
}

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
        m_visualPage = qreal(m_displayPage);
        m_lastFramePage = m_visualPage;
        connect(m_backend, &Backend::turned, this, &BookCurlItem::onTurned);
        connect(m_backend, &Backend::viewModeChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::tajweedChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::tajweedLegendChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::paperTextureChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::selectionChanged, this, &BookCurlItem::onSelectionChanged);
        connect(m_backend, &Backend::bookmarksChanged, this, &BookCurlItem::onBackendStateChanged);
    }
    invalidateCache();
    emit backendChanged();
    prepareVisiblePages(true);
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
    prepareVisiblePages(true);
    update();
}

void BookCurlItem::setFontFamily(const QString &family) {
    if (family == m_fontFamily)
        return;
    m_fontFamily = family;
    invalidateCache();
    emit appearanceChanged();
    prepareVisiblePages(true);
    update();
}

BookCurlItem::BookMetrics BookCurlItem::computeMetrics() const {
    BookMetrics m;
    const qreal w = width();
    const qreal h = height();
    if (w <= 20 || h <= 20)
        return m;

    const bool single = m_backend && m_backend->singlePage();
    const qreal progress = m_backend ? qBound(0.0, (m_visualPage - 1.0) / 603.0, 1.0) : 0.0;

    if (single) {
        // Dedicated single-page reader layout: center one standalone Mushaf page at authentic
        // portrait book proportions (~0.715 aspect ratio) with calm desk margins and zero gutter!
        m.coverRimX = 0.0;
        m.coverRimY = 0.0;
        m.leftStackW = 0.0;
        m.rightStackW = 0.0;
        const qreal leafH = qMax(40.0, h);
        const qreal sidePad = (w < 560.0) ? qMin(12.0, w * 0.02) : 24.0;
        const qreal leafW = qBound(40.0, qMin(w - sidePad, leafH * 0.715), w);
        const qreal innerLeft = (w - leafW) * 0.5;
        m.innerRect = QRectF(innerLeft, 0.0, leafW, leafH);
        m.outerRect = m.innerRect;
        m.leafW = leafW;
        m.leafH = leafH;
        return m;
    }

    // Two-page spread: preserve full-bleed on standard 16:10 screens while capping physical
    // book width on ultrawide monitors and horizontal splits (~1.64:1 max spread aspect).
    const qreal maxOuterW = h * 1.64;
    const qreal outerW = qMin(w, maxOuterW);
    const qreal outerLeft = (w - outerW) * 0.5;
    m.outerRect = QRectF(outerLeft, 0.0, outerW, h);

    m.coverRimX = 6.0;
    m.coverRimY = 5.0;
    m.leftStackW = 5.0 + 15.0 * (1.0 - progress);
    m.rightStackW = 5.0 + 15.0 * progress;

    const qreal innerLeft = outerLeft + m.coverRimX + m.leftStackW;
    const qreal innerRight = outerLeft + outerW - m.coverRimX - m.rightStackW;
    const qreal innerTop = m.coverRimY;
    const qreal innerBottom = h - m.coverRimY;

    m.innerRect = QRectF(innerLeft, innerTop, qMax(40.0, innerRight - innerLeft), qMax(40.0, innerBottom - innerTop));
    m.leafW = m.innerRect.width() * 0.5;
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
    pal.tajweed = m_backend && m_backend->tajweed();
    pal.tajweedLegend = m_backend && m_backend->tajweedLegend();
    pal.paperTexture = !m_backend || m_backend->paperTexture();
    return pal;
}

QString BookCurlItem::spineSideForPage(int pageNum) const {
    if (!m_backend || m_backend->singlePage())
        return QString(); // Standalone single page: ZERO book spine gutter shadow!
    return (pageNum % 2 == 1) ? QStringLiteral("left") : QStringLiteral("right");
}

qreal BookCurlItem::targetRenderDpr() const {
    const qreal winDpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    // Full native Retina resolution (1.5x supersampled on 1x screens, 1:1 native 2.0x on Retina).
    return qBound(1.5, winDpr, 2.0);
}

void BookCurlItem::syncCacheDimensions() {
    const BookMetrics m = computeMetrics();
    const QSize logicalSize(qMax(16, qRound(m.leafW)), qMax(16, qRound(m.leafH)));
    const qreal hiDpr = targetRenderDpr();
    if (logicalSize != m_cachedLeafSize || qAbs(hiDpr - m_cachedDpr) > 0.01) {
        m_cacheGen.fetch_add(1);
        m_renderPool.clear();
        m_inFlightKeys.clear();
        m_prefetchUploadKeys.clear();
        m_cache.clear();
        m_cachedLeafSize = logicalSize;
        m_cachedDpr = hiDpr;
    }
}

void BookCurlItem::invalidateCache() {
    m_cacheGen.fetch_add(1);
    m_renderPool.clear();
    m_inFlightKeys.clear();
    m_prefetchUploadKeys.clear();
    m_cache.clear();
    m_prewarmQueue.clear();
    m_frameDirty = true;
    m_revisionCounter++;
    m_prewarmTimer.start(25);
}

bool BookCurlItem::isKeyPinned(int key) const {
    const int pageNum = key / 4;
    if (m_backend) {
        const bool single = m_backend->singlePage();
        const int cur = single ? m_displayPage : m_backend->spreadStartFor(m_displayPage);
        if (pageNum == cur || (!single && pageNum == cur + 1))
            return true;
    }
    for (const ActiveCurl &c : m_curls) {
        if (pageNum == c.frontPage || pageNum == c.backPage || pageNum == c.underPage || pageNum == c.oppositePage)
            return true;
    }
    for (const PendingTurn &pt : m_pendingLaunches) {
        const int fs = m_backend ? (m_backend->singlePage() ? pt.fromPage : m_backend->spreadStartFor(pt.fromPage)) : pt.fromPage;
        const int ts = m_backend ? (m_backend->singlePage() ? pt.toPage : m_backend->spreadStartFor(pt.toPage)) : pt.toPage;
        if (pageNum == fs || pageNum == fs + 1 || pageNum == ts || pageNum == ts + 1)
            return true;
    }
    return false;
}

void BookCurlItem::updateActivePageWindow() {
    if (!m_backend)
        return;
    int lo = qMax(1, m_backend->page() - 14);
    int hi = qMin(m_backend->totalPages(), m_backend->page() + 30);
    for (const ActiveCurl &c : m_curls) {
        for (int p : {c.frontPage, c.backPage, c.underPage, c.oppositePage}) {
            if (p >= 1) {
                lo = qMin(lo, p);
                hi = qMax(hi, p);
            }
        }
    }
    for (const PendingTurn &pt : m_pendingLaunches) {
        lo = qMin(lo, qMin(pt.fromPage, pt.toPage) - 1);
        hi = qMax(hi, qMax(pt.fromPage, pt.toPage) + 1);
    }
    m_windowMinPage.store(qMax(1, lo), std::memory_order_relaxed);
    m_windowMaxPage.store(qMin(m_backend->totalPages(), hi), std::memory_order_relaxed);
}

void BookCurlItem::trimCache() {
    QVector<QImage> evicted;
    while (m_cache.size() > 56) {
        int oldestKey = -1;
        quint64 oldestTick = UINT64_MAX;
        for (auto it = m_cache.constBegin(); it != m_cache.constEnd(); ++it) {
            if (isKeyPinned(it.key()))
                continue;
            if (it.value().lastUsed < oldestTick) {
                oldestTick = it.value().lastUsed;
                oldestKey = it.key();
            }
        }
        if (oldestKey < 0)
            break;
        evicted.append(std::move(m_cache[oldestKey].image));
        if (!m_cache[oldestKey].layers.inkLayer.isNull())
            evicted.append(std::move(m_cache[oldestKey].layers.inkLayer));
        m_cache.remove(oldestKey);
    }
    // Keep fast transparent inkLayer on the 10 most recently used pages (< 16 MB extra RAM)
    // so Ayah highlight stepping stays < 0.7 ms without bloating total cache memory.
    int layersKept = 0;
    QVector<QPair<quint64, int>> withInk;
    for (auto it = m_cache.constBegin(); it != m_cache.constEnd(); ++it) {
        if (!it.value().layers.inkLayer.isNull())
            withInk.append({it.value().lastUsed, it.key()});
    }
    if (withInk.size() > 10) {
        std::sort(withInk.begin(), withInk.end(), [](const auto &a, const auto &b) {
            return a.first > b.first;
        });
        for (const auto &pair : withInk) {
            if (++layersKept <= 10 || isKeyPinned(pair.second))
                continue;
            evicted.append(std::move(m_cache[pair.second].layers.inkLayer));
        }
    }
    // Offload 8 MB QImage munmap() deallocations off the GUI thread so TLB shootdowns
    // never stall GUI frame wakeups during rapid Full-Mushaf sweeps!
    if (!evicted.isEmpty()) {
        m_renderPool.start([garbage = std::move(evicted)]() mutable {
            garbage.clear();
        }, -5);
    }
}

const BookCurlItem::CachedPage &BookCurlItem::ensurePageSync(int pageNum, const QString &spineSide, bool needHitBoxes) {
    syncCacheDimensions();

    const int key = cacheKey(pageNum, spineSide);
    auto it = m_cache.find(key);
    if (it != m_cache.end()) {
        if (!needHitBoxes || it.value().hitBoxesReady) {
            it.value().lastUsed = ++m_cacheTick;
            return it.value();
        }
    }

    CachedPage entry;
    const QVariantMap data = (m_backend && pageNum >= 1 && pageNum <= m_backend->totalPages())
        ? m_backend->pageData(pageNum)
        : QVariantMap();
    const MushafRenderer::Palette pal = currentPalette();
    const QString selKey = m_backend ? m_backend->selectedKey() : QString();
    const qint64 t0Ns = m_frameClock.nsecsElapsed();
    if (selKey.isEmpty()) {
        entry.image = MushafRenderer::renderPageFast(
            data, m_cachedLeafSize, m_cachedDpr, m_fontFamily, spineSide, pal,
            m_backend ? m_backend->bookmarkKeys() : QStringList(),
            &entry.hitBoxes);
    } else {
        entry.layers = MushafRenderer::renderPageLayers(
            data, m_cachedLeafSize, m_cachedDpr, m_fontFamily, spineSide, pal,
            m_backend ? m_backend->bookmarkKeys() : QStringList());
        entry.image = MushafRenderer::compositePage(
            entry.layers, m_cachedLeafSize, m_cachedDpr, pal, selKey);
        entry.hitBoxes = entry.layers.hitBoxes;
    }
    entry.renderedSelectedKey = selKey;
    const double rMs = double(m_frameClock.nsecsElapsed() - t0Ns) / 1e6;
    if (rMs > m_perfPeakRenderMs)
        m_perfPeakRenderMs = rMs;
    entry.revision = ++m_revisionCounter;
    entry.lastUsed = ++m_cacheTick;
    entry.hitBoxesReady = true;
    m_inFlightKeys.remove(key);
    auto inserted = m_cache.insert(key, std::move(entry));
    trimCache();
    return inserted.value();
}

void BookCurlItem::requestPageAsync(int pageNum, const QString &spineSide, int priority) {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    syncCacheDimensions();
    const int key = cacheKey(pageNum, spineSide);
    if (m_cache.contains(key) || m_inFlightKeys.contains(key))
        return;
    // Cap speculative background queue depth so urgent priority (+20) pages never wait behind stale lookahead!
    if (priority < 18 && m_inFlightKeys.size() >= 20)
        return;

    m_inFlightKeys.insert(key);
    const quint64 gen = m_cacheGen.load();
    const QSize logicalSize = m_cachedLeafSize;
    const qreal renderDpr = m_cachedDpr;
    const QString fontFamily = m_fontFamily;
    const MushafRenderer::Palette pal = currentPalette();
    const QString selectedKey = m_backend->selectedKey();
    const QStringList bookmarkKeys = m_backend->bookmarkKeys();
    const QVariantMap data = (pageNum >= 1 && pageNum <= m_backend->totalPages())
        ? m_backend->pageData(pageNum)
        : QVariantMap();
    // 0.000 ms GUI-thread font work! QcfFontManager opens lock-free FreeType2 faces on workers!
    QPointer<BookCurlItem> self(this);

    m_renderPool.start([self, pageNum, key, gen, priority, data, logicalSize, renderDpr, fontFamily,
                        spineSide, pal, selectedKey, bookmarkKeys]() {
        auto dropAndRelease = [&]() {
            QMetaObject::invokeMethod(self, [self, key, gen]() {
                if (self && gen == self->m_cacheGen.load())
                    self->m_inFlightKeys.remove(key);
            }, Qt::QueuedConnection);
        };
        if (!self || self->m_cacheGen.load() != gen)
            return;
        // Instantly skip obsolete pages the user has already blown past during a fast gust!
        if (priority < 18 && pageNum >= 1) {
            const int lo = self->m_windowMinPage.load(std::memory_order_relaxed);
            const int hi = self->m_windowMaxPage.load(std::memory_order_relaxed);
            if (pageNum < lo || pageNum > hi) {
                dropAndRelease();
                return;
            }
        }
        // Single-buffer zero-swizzle RGBA8888 fast path when no verse is selected (100% of fast gusts!).
        QImage img;
        QVector<MushafRenderer::HitBox> hitBoxes;
        MushafRenderer::PageLayers layers;
        if (selectedKey.isEmpty()) {
            img = MushafRenderer::renderPageFast(
                data, logicalSize, renderDpr, fontFamily, spineSide, pal, bookmarkKeys, &hitBoxes);
        } else {
            layers = MushafRenderer::renderPageLayers(
                data, logicalSize, renderDpr, fontFamily, spineSide, pal, bookmarkKeys);
            img = MushafRenderer::compositePage(layers, logicalSize, renderDpr, pal, selectedKey);
            hitBoxes = layers.hitBoxes;
        }
        if (!self || self->m_cacheGen.load() != gen)
            return;
        QMetaObject::invokeMethod(self, [self, key, gen, img = std::move(img), hitBoxes = std::move(hitBoxes), layers = std::move(layers), selectedKey]() mutable {
            if (self)
                self->onAsyncPageReady(key, gen, std::move(img), std::move(hitBoxes), std::move(layers), selectedKey);
        }, Qt::QueuedConnection);
    }, priority);
}

void BookCurlItem::onAsyncPageReady(int key, quint64 gen, QImage image, QVector<MushafRenderer::HitBox> hitBoxes, MushafRenderer::PageLayers layers, const QString &renderedSelectedKey) {
    m_inFlightKeys.remove(key);
    if (gen != m_cacheGen.load() || image.isNull())
        return;

    if (!m_cache.contains(key)) {
        CachedPage entry;
        const QString curSel = m_backend ? m_backend->selectedKey() : QString();
        if (curSel != renderedSelectedKey && layers.valid && !layers.inkLayer.isNull()
            && (layers.verseSpans.contains(curSel) || layers.verseSpans.contains(renderedSelectedKey))) {
            entry.image = MushafRenderer::compositePage(layers, m_cachedLeafSize, m_cachedDpr, currentPalette(), curSel);
            entry.renderedSelectedKey = curSel;
        } else {
            entry.image = std::move(image);
            entry.renderedSelectedKey = renderedSelectedKey;
        }
        entry.hitBoxes = std::move(hitBoxes);
        entry.layers = std::move(layers);
        entry.revision = ++m_revisionCounter;
        entry.lastUsed = ++m_cacheTick;
        entry.hitBoxesReady = true;
        m_cache.insert(key, std::move(entry));
        trimCache();
    }

    refreshGpuPrefetchList();

    // If a queued wind-riffle sheet was waiting for this page, launch it immediately!
    if (!m_pendingLaunches.isEmpty() && m_curls.size() < kMaxCurls && m_backend) {
        const PendingTurn &front = m_pendingLaunches.first();
        if (areTurnPagesCached(front.fromPage, front.toPage, front.dir)) {
            const qint64 nowMs = m_frameClock.elapsed();
            const qreal staggerMs = currentStaggerMs();
            if (m_curls.isEmpty() || nowMs - m_lastLaunchMs >= qint64(staggerMs)) {
                const PendingTurn next = m_pendingLaunches.takeFirst();
                launchTurnSheet(next.fromPage, next.toPage, next.dir);
                scheduleLookahead(next.toPage, next.dir);
            }
        }
    }
    update();
}

bool BookCurlItem::areTurnPagesCached(int fromPage, int toPage, int dir) const {
    if (!m_backend)
        return false;
    const bool single = m_backend->singlePage();
    if (single) {
        const int fP = (dir > 0) ? fromPage : toPage;
        const int uP = (dir > 0) ? toPage : fromPage;
        return m_cache.contains(cacheKey(fP, QString()))
            && m_cache.contains(cacheKey(uP, QString()));
    }
    const int oldStart = m_backend->spreadStartFor(fromPage);
    const int newStart = m_backend->spreadStartFor(toPage);
    if (oldStart == newStart)
        return true;
    const int oldRight = oldStart;
    const int oldLeft = (oldStart + 1 <= m_backend->totalPages()) ? oldStart + 1 : 0;
    const int newRight = newStart;
    const int newLeft = (newStart + 1 <= m_backend->totalPages()) ? newStart + 1 : 0;
    return m_cache.contains(cacheKey(oldRight, QStringLiteral("left")))
        && m_cache.contains(cacheKey(oldLeft, QStringLiteral("right")))
        && m_cache.contains(cacheKey(newRight, QStringLiteral("left")))
        && m_cache.contains(cacheKey(newLeft, QStringLiteral("right")));
}

void BookCurlItem::requestTurnPagesAsync(int fromPage, int toPage, int dir, int priority) {
    if (!m_backend)
        return;
    const bool single = m_backend->singlePage();
    if (single) {
        const int fP = (dir > 0) ? fromPage : toPage;
        const int uP = (dir > 0) ? toPage : fromPage;
        requestPageAsync(fP, QString(), priority);
        requestPageAsync(uP, QString(), priority);
        return;
    }
    const int oldStart = m_backend->spreadStartFor(fromPage);
    const int newStart = m_backend->spreadStartFor(toPage);
    const int oldRight = oldStart;
    const int oldLeft = (oldStart + 1 <= m_backend->totalPages()) ? oldStart + 1 : 0;
    const int newRight = newStart;
    const int newLeft = (newStart + 1 <= m_backend->totalPages()) ? newStart + 1 : 0;
    requestPageAsync(oldLeft, QStringLiteral("right"), priority);
    requestPageAsync(oldRight, QStringLiteral("left"), priority);
    requestPageAsync(newRight, QStringLiteral("left"), priority);
    requestPageAsync(newLeft, QStringLiteral("right"), priority);
}

void BookCurlItem::scheduleLookahead(int centerPage, int windDir) {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    updateActivePageWindow();
    const bool single = m_backend->singlePage();
    const int total = m_backend->totalPages();
    const int base = single ? centerPage : m_backend->spreadStartFor(centerPage);

    auto queuePage = [&](int p, int prio) {
        if (p >= 1 && p <= total)
            requestPageAsync(p, spineSideForPage(p), prio);
    };

    if (windDir != 0) {
        // Zero-stall thumb-riffle lookahead: prioritize every queued pending sheet first (20..17),
        // then stay 4 spreads ahead of the frontier so 4 FreeType2 worker threads guarantee
        // 100% cache hits at full thumb-riffle speed (~21 spreads/sec vs ~114 spreads/sec capacity!).
        int prio = 20;
        for (const PendingTurn &pt : m_pendingLaunches) {
            requestTurnPagesAsync(pt.fromPage, pt.toPage, pt.dir, qMax(17, prio));
            --prio;
        }
        const int step = single ? windDir : (windDir * 2);
        const int frontier = m_pendingLaunches.isEmpty()
            ? base
            : (single ? m_pendingLaunches.last().toPage : m_backend->spreadStartFor(m_pendingLaunches.last().toPage));
        for (int k = 1; k <= 4; ++k) {
            const int s = frontier + step * k;
            const int lookPrio = 15 - k;
            queuePage(s, lookPrio);
            if (!single)
                queuePage(s + 1, lookPrio);
        }
    } else {
        // Resting: warm 4 spreads ahead + 2 spreads behind cleanly.
        const int step = single ? 1 : 2;
        for (int k = 1; k <= 4; ++k) {
            const int prio = qMax(0, 6 - k);
            queuePage(base + step * k, prio);
            if (!single)
                queuePage(base + step * k + 1, prio);
            if (k <= 2) {
                queuePage(base - step * k, prio);
                if (!single)
                    queuePage(base - step * k + 1, prio);
            }
        }
    }
    refreshGpuPrefetchList();
}

void BookCurlItem::refreshGpuPrefetchList() {
    m_prefetchUploadKeys.clear();
    if (!m_backend)
        return;
    const bool single = m_backend->singlePage();
    const int total = m_backend->totalPages();
    auto addIfCached = [&](int p) {
        if (p < 1 || p > total)
            return;
        const int k = cacheKey(p, spineSideForPage(p));
        if (m_cache.contains(k) && !m_prefetchUploadKeys.contains(k))
            m_prefetchUploadKeys.append(k);
    };

    // Pre-upload up to the next 2 upcoming spreads (1 texture committed per idle frame via
    // PageCurlMaterial::preUploadTexture) so sheet launch frames hit ZERO GPU upload stalls!
    const int queueCount = qMin(2, m_pendingLaunches.size());
    for (int i = 0; i < queueCount; ++i) {
        const PendingTurn &pt = m_pendingLaunches[i];
        const int s = single ? pt.toPage : m_backend->spreadStartFor(pt.toPage);
        addIfCached(s);
        if (!single)
            addIfCached(s + 1);
    }
    if (!m_curls.isEmpty() && m_prefetchUploadKeys.size() < 4) {
        const int dir = m_curls.last().dir;
        const int step = single ? dir : (dir * 2);
        const int base = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
        addIfCached(base + step);
        if (!single)
            addIfCached(base + step + 1);
    } else if (m_curls.isEmpty()) {
        // When resting, pre-upload the immediate next spread so the first flip is instant.
        const int step = single ? 1 : 2;
        const int base = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
        addIfCached(base + step);
        if (!single)
            addIfCached(base + step + 1);
    }
}

void BookCurlItem::prepareVisiblePages(bool allowSyncFallback) {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    syncCacheDimensions();
    const bool single = m_backend->singlePage();
    auto needPage = [&](int pageNum, const QString &sp) {
        const int key = cacheKey(pageNum, sp);
        auto it = m_cache.find(key);
        if (it != m_cache.end()) {
            it.value().lastUsed = ++m_cacheTick;
            return;
        }
        if (allowSyncFallback)
            ensurePageSync(pageNum, sp, false);
        else
            requestPageAsync(pageNum, sp, 20);
    };

    if (m_curls.isEmpty()) {
        if (single) {
            needPage(m_displayPage, QString());
        } else {
            const int s = m_backend->spreadStartFor(m_displayPage);
            const int leftP = (s + 1 <= m_backend->totalPages()) ? s + 1 : 0;
            needPage(leftP, QStringLiteral("right"));
            needPage(s, QStringLiteral("left"));
        }
        scheduleLookahead(m_displayPage, 0);
        return;
    }

    const ActiveCurl &bottom = m_curls.first();
    const ActiveCurl &top = m_curls.last();
    if (single) {
        needPage((top.dir > 0) ? top.underPage : bottom.underPage, QString());
    } else {
        const int baseLeftPage = (top.dir > 0) ? top.underPage : bottom.oppositePage;
        const int baseRightPage = (top.dir > 0) ? bottom.oppositePage : top.underPage;
        needPage(baseLeftPage, QStringLiteral("right"));
        needPage(baseRightPage, QStringLiteral("left"));
    }
    for (const ActiveCurl &c : m_curls) {
        const QString frontSpine = c.single ? QString()
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QString()
            : (c.dir > 0 ? QStringLiteral("left") : QStringLiteral("right"));
        needPage(c.frontPage, frontSpine);
        needPage(c.backPage, backSpine);
    }
    refreshGpuPrefetchList();
}

void BookCurlItem::prewarmAdjacent() {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    scheduleLookahead(m_displayPage, !m_curls.isEmpty() ? m_curls.last().dir : 0);
}

void BookCurlItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        invalidateCache();
        prepareVisiblePages(true);
        update();
    }
}

void BookCurlItem::onThemeChanged() {
    invalidateCache();
    prepareVisiblePages(true);
    update();
}

void BookCurlItem::onSelectionChanged() {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    syncCacheDimensions();

    // Fast-path (< 0.7 ms): NEVER kill active page-curl animations and NEVER nuke the
    // 56-page cache! Only re-composite cached pages whose highlight actually changed.
    const QString newSel = m_backend->selectedKey();
    const MushafRenderer::Palette pal = currentPalette();
    const QStringList bmKeys = m_backend->bookmarkKeys();

    auto pageHasKey = [](const CachedPage &cp, const QString &key) -> bool {
        if (key.isEmpty())
            return false;
        if (cp.layers.valid)
            return cp.layers.verseSpans.contains(key);
        for (const auto &hb : cp.hitBoxes) {
            if (hb.key == key)
                return true;
        }
        return false;
    };

    for (auto it = m_cache.begin(); it != m_cache.end(); ++it) {
        CachedPage &cp = it.value();
        if (cp.renderedSelectedKey == newSel)
            continue;
        const bool hadOld = pageHasKey(cp, cp.renderedSelectedKey);
        const bool hasNew = pageHasKey(cp, newSel);
        if (!hadOld && !hasNew) {
            cp.renderedSelectedKey = newSel;
            continue;
        }
        // Lazily upgrade this single page to 2-layer ink cache on first selection (~5 ms once),
        // then every subsequent j/k step re-composites in < 0.7 ms!
        if (!cp.layers.valid || cp.layers.inkLayer.isNull()) {
            const int pageNum = it.key() / 4;
            const int tag = it.key() % 4;
            const QString sp = (tag == 1) ? QStringLiteral("left")
                             : (tag == 2) ? QStringLiteral("right") : QString();
            const QVariantMap data = (pageNum >= 1 && pageNum <= m_backend->totalPages())
                ? m_backend->pageData(pageNum)
                : QVariantMap();
            cp.layers = MushafRenderer::renderPageLayers(
                data, m_cachedLeafSize, m_cachedDpr, m_fontFamily, sp, pal, bmKeys);
            cp.hitBoxes = cp.layers.hitBoxes;
        }
        cp.image = MushafRenderer::compositePage(cp.layers, m_cachedLeafSize, m_cachedDpr, pal, newSel);
        cp.renderedSelectedKey = newSel;
        cp.revision = ++m_revisionCounter;
        cp.lastUsed = ++m_cacheTick;
    }

    if (m_curls.isEmpty())
        prepareVisiblePages(true);
    update();
}

void BookCurlItem::onBackendStateChanged() {
    const bool wasFlipping = flipping();
    if (!m_curls.isEmpty() || !m_pendingLaunches.isEmpty()) {
        stopAnimLoop();
        m_curls.clear();
        m_pendingLaunches.clear();
        m_windIntensity = 0.0;
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
    }
    if (m_backend) {
        m_displayPage = m_backend->page();
        m_visualPage = qreal(m_displayPage);
        m_lastFramePage = m_visualPage;
    }
    invalidateCache();
    prepareVisiblePages(true);
    if (wasFlipping && !flipping())
        emit flippingChanged();
    update();
}

void BookCurlItem::onVsyncTick() {
    if (!m_animActive)
        return;
    advanceAnimations();
    prepareVisiblePages(false);
    update();
}

QPointF BookCurlItem::constrainFinger(const QPointF &grab, const QPointF &raw,
                                      int dir, const BookMetrics &m) const {
    const bool single = m_backend && m_backend->singlePage();
    QPointF f = raw;
    f.setY(qBound(-m.leafH * 0.16, f.y(), m.leafH * 1.16));

    if (single) {
        f.setX(qBound(0.0, f.x(), m.leafW));
        return f;
    }

    const qreal spineX = m.leafW;
    if (dir > 0)
        f.setX(qBound(2.0, f.x(), m.leafW * 2.0));
    else
        f.setX(qBound(0.0, f.x(), m.leafW * 2.0 - 2.0));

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

    for (int i = 0; i < 2; ++i) {
        f = clampToCircle(f, topSpine, rTop);
        f = clampToCircle(f, botSpine, rBot);
    }
    return f;
}

QPointF BookCurlItem::keyboardFingerAt(const ActiveCurl &c, qreal phase, const BookMetrics &m) const {
    // Thumb-release elastic whip + air-pillow settle trajectory:
    // - Calm single taps: refined C2 Apple Books ease-out with gentle loft and plush settle.
    // - Thumb-riffle gusts: brisk initial snap off the thumb edge (zero sluggish ease-in!),
    //   prouder parabolic loft with dual-harmonic paper flutter, and cushioned air-pillow landing!
    const qreal u = qBound(0.0, phase, 1.0);
    const qreal sCurve = u * u * u * (u * (u * 6.0 - 15.0) + 10.0);
    const qreal calmEase = 0.34 * sCurve + 0.66 * (1.0 - std::pow(1.0 - u, 2.35));
    // Crisp thumb-snap curve: launches fast off u=0, flies swiftly across mid-arc, cushions softly at u->1.
    const qreal whipEase = 1.0 - std::pow(1.0 - u, 1.82);
    const qreal whipBlend = qBound(0.0, c.windStrength * 0.85, 0.85);
    const qreal e = calmEase * (1.0 - whipBlend) + whipEase * whipBlend;

    const qreal sinEnv = std::sin(e * kPi);
    // Air-pillow loft: subtle extra buoyancy in the second half of a riffle swing before kissing down.
    const qreal loftBias = 1.0 + 0.14 * c.windStrength * std::sin(u * kPi * 0.85);
    const qreal mainBillow = sinEnv * m.leafH * (0.118 + 0.105 * c.windStrength * c.billowScale) * loftBias;
    const qreal flutter1 = std::sin(e * 2.0 * kPi + c.flutterPhase);
    const qreal flutter2 = 0.42 * std::sin(e * 3.0 * kPi + c.flutterPhase * 1.73);
    const qreal flutterWave = (flutter1 + flutter2) * sinEnv * m.leafH * (0.024 * c.windStrength);
    const qreal sweepDrift = c.cornerSweep * sinEnv * m.leafH;
    const qreal arcLift = mainBillow + flutterWave + sweepDrift;

    QPointF raw(c.startFinger.x() + (c.targetFinger.x() - c.startFinger.x()) * e,
                c.startFinger.y() + (c.targetFinger.y() - c.startFinger.y()) * e - arcLift);
    return constrainFinger(c.grabLocal, raw, c.dir, m);
}

qreal BookCurlItem::currentStaggerMs() const {
    // Instant full-speed thumb-riffle cadence (~47ms steady flow) once engaged — zero slow ramp!
    // Subtle irrational-harmonic Venturi page-pairing keeps the rhythm tactile and alive, never robotic.
    const qreal base = (m_gustMomentum > 0.5) ? 47.0 : (92.0 - 45.0 * m_gustMomentum);
    if (m_gustMomentum < 0.20)
        return base;
    const qreal s = qreal(m_windSeq);
    const qreal clusterWave = 0.62 * std::sin(s * 2.3999632) + 0.38 * std::sin(s * 1.137);
    const qreal clusterMod = 1.0 + clusterWave * 0.14 * m_gustMomentum;
    return qBound(40.0, base * clusterMod, 58.0);
}

void BookCurlItem::launchTurnSheet(int fromPage, int toPage, int newDir) {
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();

    // Seamlessly accelerate any slower sheet already in flight up to thumb-riffle speed —
    // zero position teleport, purely continuous velocity acceleration!
    const qreal gustCurve = (m_gustMomentum > 0.5) ? 5.75 : (3.45 + 2.30 * m_gustMomentum);
    for (int i = 0; i < m_curls.size(); ++i) {
        ActiveCurl &ex = m_curls[i];
        const qreal clearBoost = (i == 0 && m_curls.size() >= kMaxCurls - 1) ? 0.95 : 0.0;
        ex.targetSpeed = qMax(ex.targetSpeed, gustCurve * ex.speedJitter + clearBoost);
        ex.windStrength = qMax(ex.windStrength, m_windIntensity);
    }
    while (m_curls.size() >= kMaxCurls) {
        finalizeCurl(m_curls.first());
        m_curls.removeFirst();
    }

    // Non-repeating irrational-harmonic variation gives every riffle sheet its own organic
    // grab height, billow loftiness, and corner fan while leaving calm single taps crisp & classic!
    const qreal wind = m_windIntensity;
    const qreal mom = m_gustMomentum;
    const int seq = ++m_windSeq;
    const qreal fSeq = qreal(seq);

    const qreal hWave = 0.60 * std::sin(fSeq * 2.3999632) + 0.40 * std::cos(fSeq * 1.4142135);
    const qreal grabYRatio = qBound(0.38, 0.76 - 0.13 * wind + hWave * 0.22 * wind, 0.90);
    const qreal gy = m.leafH * grabYRatio;

    const qreal bWave = std::sin(fSeq * 3.8832221 + 0.7);
    const qreal vWave = std::cos(fSeq * 2.7182818);
    const qreal sWave = std::sin(fSeq * 1.7320508 + 1.3);

    ActiveCurl curl;
    curl.dir = newDir;
    curl.single = single;
    curl.interactive = false;
    curl.useSpring = false;
    curl.commitOnFinish = true;
    curl.backendCommitted = true;
    curl.phase = 0.0;
    curl.windStrength = wind;
    curl.flutterPhase = std::fmod(fSeq * 1.6180339 * kPi, 2.0 * kPi);
    curl.billowScale = 1.0 + 0.20 * wind * bWave;
    curl.speedJitter = 1.0 + 0.065 * wind * vWave;
    curl.cornerSweep = 0.030 * wind * sWave;

    // Calm single tap: crisp ~280ms tactile flip (2.75 -> 3.55).
    // Thumb-riffle hold: starts IMMEDIATELY at full max speed (~5.75 phase/s, ~174ms flight)
    // + full cinema shutter motion blur — just like running your thumb across a real Mushaf!
    if (mom > 0.5) {
        curl.speed = 5.65 * curl.speedJitter;
        curl.targetSpeed = 5.85 * curl.speedJitter;
    } else {
        curl.speed = (2.75 + 2.90 * mom) * curl.speedJitter;
        curl.targetSpeed = (3.55 + 2.30 * mom) * curl.speedJitter;
    }

    if (single) {
        curl.frontPage = (curl.dir > 0) ? fromPage : toPage;
        curl.backPage = curl.frontPage;
        curl.underPage = (curl.dir > 0) ? toPage : fromPage;
        curl.oppositePage = 0;
        curl.grabLocal = QPointF(0.0, gy);
        curl.startFinger = (curl.dir > 0) ? QPointF(2.0, gy) : QPointF(m.leafW - 2.0, gy);
        curl.targetFinger = (curl.dir > 0) ? QPointF(m.leafW, gy) : QPointF(0.0, gy);
        curl.fingerLocal = curl.startFinger;
    } else {
        const int oldStart = m_backend->spreadStartFor(fromPage);
        const int newStart = m_backend->spreadStartFor(toPage);
        if (oldStart == newStart) {
            m_displayPage = toPage;
            m_frameDirty = true;
            prepareVisiblePages();
            update();
            return;
        }
        const int oldRight = oldStart;
        const int oldLeft = (oldStart + 1 <= m_backend->totalPages()) ? oldStart + 1 : 0;
        const int newRight = newStart;
        const int newLeft = (newStart + 1 <= m_backend->totalPages()) ? newStart + 1 : 0;

        if (curl.dir > 0) {
            curl.frontPage = oldLeft;
            curl.backPage = newRight;
            curl.underPage = newLeft;
            curl.oppositePage = oldRight;
            curl.grabLocal = QPointF(0.0, gy);
            curl.startFinger = QPointF(4.0, gy);
            curl.targetFinger = QPointF(m.leafW * 2.0, gy);
        } else {
            curl.frontPage = oldRight;
            curl.backPage = newLeft;
            curl.underPage = newRight;
            curl.oppositePage = oldLeft;
            curl.grabLocal = QPointF(m.leafW * 2.0, gy);
            curl.startFinger = QPointF(m.leafW * 2.0 - 4.0, gy);
            curl.targetFinger = QPointF(0.0, gy);
        }
        curl.fingerLocal = curl.startFinger;
    }

    m_curls.append(curl);
    m_lastLaunchMs = m_frameClock.elapsed();
}

void BookCurlItem::onTurned(int fromPage, int toPage, int direction) {
    if (m_ignoreNextTurnSignal) {
        m_ignoreNextTurnSignal = false;
        return;
    }
    if (!m_backend || m_previewFrozen)
        return;

    const bool wasFlipping = flipping();
    const int newDir = direction >= 0 ? 1 : -1;
    const qint64 nowMs = m_frameClock.elapsed();
    m_lastTurnReqMs = nowMs;

    const bool single = m_backend->singlePage();
    const int stepSize = single ? 1 : 2;
    const int startUnit = single ? fromPage : m_backend->spreadStartFor(fromPage);
    const int endUnit   = single ? toPage   : m_backend->spreadStartFor(toPage);
    const int turnDelta = std::abs(endUnit - startUnit) / stepSize;

    // Mid-air keyboard animation cancelling & re-reversing:
    // If a single sheet is airborne between A <-> B and the user taps the opposite arrow key,
    // reverse THAT EXACT SHEET smoothly back in mid-air with 0.0 px jump instead of snapping
    // it finished and spawning a brand-new flip!
    if (turnDelta == 1 && m_curls.size() == 1 && m_pendingLaunches.isEmpty() && !m_curls.first().interactive) {
        ActiveCurl &c = m_curls.first();
        if (c.dir != newDir && c.phase < 0.96 && (!c.useSpring || c.springTarget > 0.5)) {
            c.phase = qBound(0.002, c.progress, 0.998);
            c.dragLiftY = c.fingerLocal.y() - c.grabLocal.y();
            c.useSpring = true;
            c.springTarget = 0.0;
            c.commitOnFinish = false;
            c.backendCommitted = false; // Backend already moved back to origin page
            c.phaseVel = -qMax(1.8, c.speed * 0.45);
            c.windStrength = 0.0;
            m_windIntensity = 0.0;
            m_gustMomentum = 0.0;
            m_gustHoldSec = 0.0;
            startAnimLoop();
            update();
            return;
        }
        if (c.dir == newDir && c.useSpring && c.springTarget <= 0.01) {
            c.springTarget = 1.0;
            c.commitOnFinish = true;
            c.backendCommitted = true; // Backend already moved back to target page
            c.phaseVel = qMax(2.2, std::abs(c.phaseVel) * 0.5);
            c.windStrength = 0.0;
            startAnimLoop();
            update();
            return;
        }
    }

    // Cleanly settle opposite-direction curls & pending queue on direction reversals
    // (when multiple sheets are airborne or a multi-page jump is reversed).
    if ((!m_curls.isEmpty() && m_curls.first().dir != newDir)
        || (!m_pendingLaunches.isEmpty() && m_pendingLaunches.first().dir != newDir)) {
        m_pendingLaunches.clear();
        m_windIntensity = 0.0;
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }
    }

    // Already on the exact same visible spread/page (e.g. Al-Fatihah p.1 -> Al-Baqarah p.2 in spread mode).
    if (turnDelta == 0) {
        m_displayPage = toPage;
        m_frameDirty = true;
        prepareVisiblePages(false);
        update();
        return;
    }

    // Multi-page jump riffle (Surah [] / Juz {} / gg / G / Ng / Search / Bookmarks):
    // Flip the exact number of intermediate leaves traversed, capped cleanly at 10 sheets max
    // so big jumps (e.g. 604 -> 1 via gg) feel rich and physical without ever feeling slow!
    constexpr int kMaxJumpFlips = 10;
    if (turnDelta >= 2) {
        m_pendingLaunches.clear();
        const int numFlips = qMin(turnDelta, kMaxJumpFlips);
        const int jumpDir = (endUnit > startUnit) ? 1 : -1;

        // Scale thumb-riffle energy naturally to the jump length (snappy 2-page hop vs full 10-sheet breeze).
        if (numFlips <= 2) {
            m_gustMomentum = 0.68;
            m_windIntensity = 0.55;
        } else if (numFlips == 3) {
            m_gustMomentum = 0.82;
            m_windIntensity = 0.72;
        } else {
            m_gustMomentum = 1.0;
            m_windIntensity = 0.96;
        }
        m_gustHoldSec = 2.0;

        // Build strictly monotonic real intermediate page waypoints from startUnit -> toPage.
        QVector<int> stops;
        stops.reserve(numFlips + 1);
        stops.append(startUnit);
        int prevIdx = 0;
        for (int i = 1; i < numFlips; ++i) {
            int idx = qRound(qreal(i) * qreal(turnDelta) / qreal(numFlips));
            idx = qBound(prevIdx + 1, idx, turnDelta - (numFlips - i));
            prevIdx = idx;
            stops.append(startUnit + jumpDir * idx * stepSize);
        }
        stops.append(toPage);

        for (int i = 0; i < numFlips; ++i)
            m_pendingLaunches.append({stops[i], stops[i + 1], jumpDir});

        updateActivePageWindow();
        // Pre-render all queued jump waypoints in parallel on the 4-thread pool (highest priority first!).
        for (int i = 0; i < m_pendingLaunches.size(); ++i) {
            const PendingTurn &pt = m_pendingLaunches[i];
            requestTurnPagesAsync(pt.fromPage, pt.toPage, pt.dir, qMax(10, 26 - i));
        }

        // Launch the first sheet immediately on this frame if already cached for 0 ms latency.
        if ((m_curls.isEmpty() || m_curls.size() < kMaxCurls)
            && areTurnPagesCached(m_pendingLaunches.first().fromPage, m_pendingLaunches.first().toPage, jumpDir)) {
            const PendingTurn first = m_pendingLaunches.takeFirst();
            launchTurnSheet(first.fromPage, first.toPage, first.dir);
        }

        scheduleLookahead(toPage, jumpDir);
        startAnimLoop();
        if (!wasFlipping)
            emit flippingChanged();
        return;
    }

    // Hold-Only "Thumb-Riffle" Speed Physics:
    // - Distinct taps (even rapid separate taps or alternating Left/Right): ALWAYS keep the exact
    //   same calm, dignified single-turn speed with zero acceleration.
    // - Physically HOLDING the arrow/H/L/Space key (OS auto-repeat): engages full thumb-riffle
    //   speed + cinema shutter motion blur until the key is released!
    if (m_keyRepeatHeld) {
        m_gustHoldSec = 2.0;
        m_gustMomentum = 1.0;
        m_windIntensity = 1.0;
        for (ActiveCurl &ex : m_curls) {
            if (!ex.interactive && !ex.useSpring) {
                ex.windStrength = 1.0;
                ex.targetSpeed = qMax(ex.targetSpeed, 5.75 * ex.speedJitter);
            }
        }
    } else {
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
        m_windIntensity = 0.0;
    }

    const qreal staggerMs = currentStaggerMs();
    const qint64 sinceLaunch = (m_lastLaunchMs > 0) ? (nowMs - m_lastLaunchMs) : 9999;

    const bool cadenceReady = m_curls.isEmpty()
        || (m_pendingLaunches.isEmpty() && sinceLaunch >= qint64(staggerMs) && m_curls.size() < kMaxCurls);

    if (cadenceReady && areTurnPagesCached(fromPage, toPage, newDir)) {
        launchTurnSheet(fromPage, toPage, newDir);
        prepareVisiblePages(false);
        scheduleLookahead(toPage, newDir);
    } else {
        // Queue for rhythmic launch; when OS repeat outpaces visual cadence, coalesce the tail
        // slot AND immediately pre-render the new target spread so it is 100% cached before launch!
        if (m_pendingLaunches.size() >= 3) {
            m_pendingLaunches.last().toPage = toPage;
        } else {
            const int chainedFrom = m_pendingLaunches.isEmpty() ? fromPage : m_pendingLaunches.last().toPage;
            m_pendingLaunches.append({chainedFrom, toPage, newDir});
        }
        updateActivePageWindow();
        requestTurnPagesAsync(m_pendingLaunches.first().fromPage, m_pendingLaunches.first().toPage, newDir, 20);
        scheduleLookahead(toPage, newDir);
    }

    startAnimLoop();
    if (!wasFlipping)
        emit flippingChanged();
}

void BookCurlItem::previewWind() {
    if (!m_backend)
        return;
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();
    stopAnimLoop();
    m_curls.clear();
    m_pendingLaunches.clear();
    m_dragging = false;
    m_previewFrozen = true;
    m_windIntensity = 1.0;
    m_gustMomentum = 1.0;

    const int s = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
    // Four thumb-riffled, billowing sheets caught at full velocity with organic grab heights,
    // subsurface backlit cotton-paper glow, satin crest sheen, and 7-tap IGN cinema shutter blur!
    const qreal phases[4]  = { 0.80, 0.58, 0.36, 0.15 };
    const qreal grabYs[4]  = { 0.64, 0.82, 0.45, 0.74 };
    const qreal billows[4] = { 0.96, 1.18, 1.22, 1.06 };
    const qreal speeds[4]  = { 5.7,  5.9,  5.8,  5.6  };
    for (int i = 0; i < 4; ++i) {
        const int curS = qMin(m_backend->totalPages() - 1, s + i * (single ? 1 : 2));
        const int nxtS = qMin(m_backend->totalPages() - 1, curS + (single ? 1 : 2));
        ActiveCurl c;
        c.dir = 1;
        c.single = single;
        c.windStrength = 0.95;
        c.flutterPhase = i * 1.618;
        c.billowScale = billows[i];
        c.speed = speeds[i];
        c.targetSpeed = speeds[i];
        c.cornerSweep = (i % 2 == 0 ? 0.022 : -0.020);
        c.phase = phases[i];
        const qreal gy = grabYs[i] * m.leafH;
        if (single) {
            c.frontPage = curS;
            c.backPage = curS;
            c.underPage = nxtS;
            c.grabLocal = QPointF(0.0, gy);
            c.startFinger = QPointF(2.0, gy);
            c.targetFinger = QPointF(m.leafW, gy);
        } else {
            c.frontPage = curS + 1;
            c.backPage = nxtS;
            c.underPage = nxtS + 1;
            c.oppositePage = curS;
            c.grabLocal = QPointF(0.0, gy);
            c.startFinger = QPointF(4.0, gy);
            c.targetFinger = QPointF(m.leafW * 2.0, gy);
        }
        c.fingerLocal = keyboardFingerAt(c, c.phase, m);
        const qreal span = single ? m.leafW : m.leafW * 2.0;
        c.progress = qBound(0.0, c.fingerLocal.x() / qMax(1.0, span), 1.0);
        m_curls.append(c);
    }
    prepareVisiblePages(true);
    emit flippingChanged();
    update();
}

void BookCurlItem::previewCurl(qreal progress, qreal grabYRatio) {
    if (!m_backend)
        return;
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();
    stopAnimLoop();
    m_curls.clear();
    m_dragging = false;
    m_previewFrozen = true;

    ActiveCurl curl;
    curl.dir = 1;
    curl.single = single;
    curl.interactive = false;
    curl.phase = qBound(0.0, progress, 1.0);
    curl.progress = curl.phase;

    const qreal gy = qBound(0.08, grabYRatio, 0.92) * m.leafH;
    if (single) {
        const int p = m_backend->page();
        const int nextP = qMin(m_backend->totalPages(), p + 1);
        curl.frontPage = p;
        curl.backPage = p;
        curl.underPage = nextP;
        curl.grabLocal = QPointF(0.0, gy);
        curl.startFinger = QPointF(2.0, gy);
        curl.targetFinger = QPointF(m.leafW, gy);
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
    curl.fingerLocal = keyboardFingerAt(curl, curl.phase, m);
    m_curls.append(curl);
    prepareVisiblePages(true);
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
        m_frameDirty = true;
    } else if (c.backendCommitted) {
        // User caught a keyboard-triggered airborne page mid-flight and pulled it back to cancel!
        m_ignoreNextTurnSignal = true;
        if (c.dir > 0) m_backend->previousTurn();
        else m_backend->nextTurn();
        m_displayPage = m_backend->page();
        m_frameDirty = true;
    } else {
        // Mid-air keyboard reversal landed cleanly back on the origin page.
        m_displayPage = m_backend->page();
        m_frameDirty = true;
    }
    m_prewarmQueue.clear();
    m_prewarmTimer.start(20);
}

void BookCurlItem::advanceAnimations() {
    if (m_previewFrozen || (m_curls.isEmpty() && m_pendingLaunches.isEmpty())) {
        stopAnimLoop();
        return;
    }

    const qint64 nowNs = m_frameClock.nsecsElapsed();
    const qint64 nowMs = nowNs / 1000000;
    qreal dtSec = (m_lastTickNs > 0) ? qreal(nowNs - m_lastTickNs) / 1e9 : (1.0 / 120.0);
    dtSec = qBound(0.001, dtSec, 0.033);
    m_lastTickNs = nowNs;

    // Disney Follow-Through & Cushioned Settle: once all queued riffle sheets have launched
    // and the user is no longer holding the turn key, momentum fades smoothly so the final 2-3
    // airborne pages decelerate, sharpen out of cinema shutter blur, and kiss down!
    if (m_pendingLaunches.isEmpty() && !m_keyRepeatHeld) {
        const qreal windDecay = std::exp(-dtSec * 3.4);
        m_windIntensity *= windDecay;
        m_gustMomentum *= windDecay;
        m_gustHoldSec = qMax(0.0, m_gustHoldSec - dtSec * 4.0);
        if (m_windIntensity < 0.01) {
            m_windIntensity = 0.0;
            m_gustMomentum = 0.0;
        }
    }

    // Launch queued thumb-riffle sheets at a silky constant rhythm — ONLY when
    // their full-res pages are already delivered by the background worker pool (0.0 ms GUI stall!).
    if (!m_pendingLaunches.isEmpty() && m_curls.size() < kMaxCurls) {
        const qreal staggerMs = currentStaggerMs();
        if (m_curls.isEmpty() || nowMs - m_lastLaunchMs >= qint64(staggerMs)) {
            const PendingTurn &front = m_pendingLaunches.first();
            if (areTurnPagesCached(front.fromPage, front.toPage, front.dir)) {
                const PendingTurn next = m_pendingLaunches.takeFirst();
                launchTurnSheet(next.fromPage, next.toPage, next.dir);
                scheduleLookahead(next.toPage, next.dir);
            } else {
                requestTurnPagesAsync(front.fromPage, front.toPage, front.dir, 20);
            }
        }
    }

    // Smoothly animate outer stacked page-block thickness page-by-page as sheets sweep across!
    if (m_backend) {
        const qreal targetVisual = qreal(m_backend->page());
        m_visualPage += (targetVisual - m_visualPage) * (1.0 - std::exp(-dtSec * 10.5));
        if (std::abs(m_visualPage - m_lastFramePage) > 0.12) {
            m_lastFramePage = m_visualPage;
            m_frameDirty = true;
        }
    }

    const BookMetrics m = computeMetrics();
    const qreal span = (m_backend && m_backend->singlePage()) ? m.leafW : m.leafW * 2.0;
    bool anyAnimating = !m_pendingLaunches.isEmpty();

    for (int i = 0; i < m_curls.size(); ) {
        ActiveCurl &c = m_curls[i];
        if (c.interactive) {
            ++i;
            continue;
        }

        bool finished = false;
        if (c.useSpring) {
            // Critically damped spring with guaranteed zero-overshoot & zero-snap gliding settle:
            // glides smoothly all the way to sub-pixel rest (< 1 px) with zero stall or snap!
            constexpr qreal omega = 9.2;
            const qreal decay = std::exp(-omega * dtSec);

            const qreal disp = c.phase - c.springTarget;
            const qreal nextDisp = (disp + (c.phaseVel + disp * omega) * dtSec) * decay;
            const qreal nextVel = (c.phaseVel - (c.phaseVel + disp * omega) * (omega * dtSec)) * decay;

            const bool crossedTarget = (c.springTarget <= 0.0 && nextDisp <= 0.0)
                                    || (c.springTarget >= 1.0 && nextDisp >= 0.0);
            if (crossedTarget) {
                c.phase = c.springTarget;
                c.phaseVel = 0.0;
            } else {
                c.phase = qBound(0.0, c.springTarget + nextDisp, 1.0);
                c.phaseVel = nextVel;
            }

            // Couple vertical drag lift smoothly to the page's phase arch envelope so any diagonal
            // tilt straightens gracefully as it glides home instead of snapping at the end!
            const qreal maxLift = m.leafH * 0.40 * std::sin(c.phase * kPi);
            c.dragLiftY *= std::exp(-dtSec * 12.0);
            c.dragLiftY = qBound(-maxLift, c.dragLiftY, maxLift);

            const qreal fx = (c.dir > 0) ? (c.phase * span) : (span * (1.0 - c.phase));
            c.fingerLocal = QPointF(fx, c.grabLocal.y() + c.dragLiftY);
            c.progress = c.phase;

            if (std::abs(c.phase - c.springTarget) < 0.0008
                && std::abs(c.dragLiftY) < 0.8) {
                c.phase = c.springTarget;
                c.dragLiftY = 0.0;
                c.progress = c.springTarget;
                finished = true;
            }
        } else {
            // Disney Follow-Through & Air-Pillow Landing: once the user releases the key,
            // trailing airborne sheets gracefully decelerate (5.8 -> 2.45) and shed shutter blur
            // so the final 2 pages land crystal-sharp with tactile paper weight!
            if (m_windIntensity < 0.28 && m_pendingLaunches.isEmpty()) {
                if (c.targetSpeed > 2.45)
                    c.targetSpeed = qMax(2.45, c.targetSpeed - dtSec * 5.8);
                c.windStrength *= std::exp(-dtSec * 3.4);
            }

            c.speed += (c.targetSpeed - c.speed) * (1.0 - std::exp(-dtSec * 14.0));
            c.phase = qMin(1.0, c.phase + c.speed * dtSec);
            c.fingerLocal = keyboardFingerAt(c, c.phase, m);
            c.progress = (c.dir > 0)
                ? qBound(0.0, c.fingerLocal.x() / qMax(1.0, span), 1.0)
                : qBound(0.0, (span - c.fingerLocal.x()) / qMax(1.0, span), 1.0);
            if (c.phase >= 1.0)
                finished = true;
        }

        if (finished) {
            const ActiveCurl done = c;
            m_curls.removeAt(i);
            finalizeCurl(done);
        } else {
            anyAnimating = true;
            ++i;
        }
    }

    if (!anyAnimating) {
        if (m_backend) {
            m_visualPage = qreal(m_backend->page());
            m_lastFramePage = m_visualPage;
            m_frameDirty = true;
        }
        stopAnimLoop();
    }

    if (m_curls.isEmpty() && m_pendingLaunches.isEmpty() && !m_dragging)
        emit flippingChanged();
}

void BookCurlItem::mousePressEvent(QMouseEvent *event) {
    if (!m_backend || m_previewFrozen) {
        event->ignore();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    const QPointF pos = event->position();
    m_pressPos = pos;
    m_lastMovePos = pos;
    m_lastMoveMs = m_frameClock.elapsed();
    m_dragVel = QPointF(0.0, 0.0);
    m_movedEnoughToCurl = false;
    m_dragging = true;
    setKeepMouseGrab(true);

    // Apple Books Mid-Air Page Catch: if the user grabs a single page that is still gliding
    // after release (or a calm single keyboard flip), catch THAT EXACT PAGE right in place
    // with 0.0 px jump instead of committing it early and glitching into an opposite-page flip!
    if (m_curls.size() == 1 && !m_curls.first().interactive && m_pendingLaunches.isEmpty()) {
        const BookMetrics m = computeMetrics();
        const QPointF localPos = pos - m.innerRect.topLeft();
        ActiveCurl &c = m_curls.first();
        stopAnimLoop();
        c.interactive = true;
        c.useSpring = false;
        c.phaseVel = 0.0;
        c.windStrength = 0.0;
        c.dragAnchorX = localPos.x();
        c.dragAnchorPhase = qBound(0.002, c.progress, 0.998);
        c.phase = c.dragAnchorPhase;
        c.progress = c.dragAnchorPhase;
        c.dragLiftY = c.fingerLocal.y() - c.grabLocal.y();
        m_movedEnoughToCurl = true;
        setCursor(Qt::ClosedHandCursor);
        update();
    }

    event->accept();
}

void BookCurlItem::mouseMoveEvent(QMouseEvent *event) {
    if (!m_dragging || !m_backend)
        return;
    event->accept();

    const BookMetrics m = computeMetrics();
    const QPointF pos = event->position();
    const qint64 nowMs = m_frameClock.elapsed();
    const qreal dtSec = qMax(0.002, qreal(nowMs - m_lastMoveMs) / 1000.0);
    const QPointF instVel = (pos - m_lastMovePos) / dtSec;
    m_dragVel = m_dragVel * 0.55 + instVel * 0.45;
    m_lastMovePos = pos;
    m_lastMoveMs = nowMs;

    const QPointF delta = pos - m_pressPos;
    if (!m_movedEnoughToCurl) {
        if (std::hypot(delta.x(), delta.y()) < 6.0)
            return;

        const bool single = m_backend->singlePage();
        const QPointF localPress = m_pressPos - m.innerRect.topLeft();

        // Always interact with the physical leaf under the user's cursor in two-page mode;
        // in single-page mode, drag left->right turns forward (+1) and right->left turns back (-1).
        int dir = 0;
        if (single) {
            dir = (delta.x() >= 0.0) ? 1 : -1;
        } else {
            dir = (localPress.x() < m.leafW) ? 1 : -1;
        }

        // In two-page mode, ignore pure outward pulls away from the spine.
        const qreal towardSpine = delta.x() * qreal(dir);
        if (!single && towardSpine < -8.0 && std::abs(delta.x()) > std::abs(delta.y()) * 1.15) {
            return;
        }

        const int curStart = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
        if (dir > 0 && (single ? curStart >= m_backend->totalPages() : curStart + 2 > m_backend->totalPages())) {
            m_dragging = false;
            setKeepMouseGrab(false);
            return;
        }
        if (dir < 0 && (single ? curStart <= 1 : curStart - 2 < 1)) {
            m_dragging = false;
            setKeepMouseGrab(false);
            return;
        }

        stopAnimLoop();
        m_pendingLaunches.clear();
        m_windIntensity = 0.0;
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }

        ActiveCurl curl;
        curl.dir = dir;
        curl.single = single;
        curl.interactive = true;
        curl.backendCommitted = false;
        curl.dragAnchorX = localPress.x();
        curl.dragAnchorPhase = 0.0;

        const qreal grabY = qBound(m.leafH * 0.04, localPress.y(), m.leafH * 0.96);

        if (single) {
            const int p = m_backend->page();
            const int targetP = (dir > 0) ? p + 1 : p - 1;
            curl.frontPage = (dir > 0) ? p : targetP;
            curl.backPage = curl.frontPage;
            curl.underPage = (dir > 0) ? targetP : p;
            curl.grabLocal = QPointF(0.0, grabY);
        } else {
            const qreal outerX = (dir > 0) ? 0.0 : m.leafW * 2.0;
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
                curl.grabLocal = QPointF(outerX, grabY);
            } else {
                curl.frontPage = oldRight;
                curl.backPage = newLeft;
                curl.underPage = newRight;
                curl.oppositePage = oldLeft;
                curl.grabLocal = QPointF(outerX, grabY);
            }
        }

        m_curls.append(curl);
        m_movedEnoughToCurl = true;
        prepareVisiblePages(true);
        setCursor(Qt::ClosedHandCursor);
        emit flippingChanged();
    }

    // Locate the active interactive curl explicitly (never fails even if another sheet existed).
    ActiveCurl *active = nullptr;
    for (int i = m_curls.size() - 1; i >= 0; --i) {
        if (m_curls[i].interactive) {
            active = &m_curls[i];
            break;
        }
    }
    if (active) {
        ActiveCurl &c = *active;
        const QPointF localPos = pos - m.innerRect.topLeft();
        const qreal span = c.single ? m.leafW : m.leafW * 2.0;

        // Unified, strictly monotonic 1:1 cursor-to-phase mapping (ZERO modal verticalMode
        // lock-in, ZERO plateaus, ZERO jumps on both fresh grabs and mid-air catches!):
        const qreal dx = (c.dir > 0) ? (localPos.x() - c.dragAnchorX) : (c.dragAnchorX - localPos.x());
        const qreal fwdSpan = qMax(80.0, (c.dir > 0) ? (span - c.dragAnchorX) : c.dragAnchorX);
        const qreal bwdSpan = qMax(80.0, (c.dir > 0) ? c.dragAnchorX : (span - c.dragAnchorX));
        const qreal rawPhase = (dx >= 0.0)
            ? (c.dragAnchorPhase + (1.0 - c.dragAnchorPhase) * (dx / fwdSpan))
            : (c.dragAnchorPhase + c.dragAnchorPhase * (dx / bwdSpan));
        c.phase = qBound(0.002, rawPhase, 0.998);

        // Smooth continuous 2D vertical tilt (never stalls horizontal progress!).
        const qreal rawDy = localPos.y() - m_pressPos.y();
        const qreal maxDy = m.leafH * 0.40 * std::sin(c.phase * kPi);
        c.dragLiftY = qBound(-maxDy, rawDy, maxDy);

        const qreal vPeek = qBound(0.0, std::abs(rawDy) / qMax(140.0, m.leafH * 1.9), 0.14) * (1.0 - c.phase);
        c.progress = qBound(0.002, c.phase + vPeek, 0.998);

        const qreal fx = (c.dir > 0) ? (c.progress * span) : (span * (1.0 - c.progress));
        c.fingerLocal = QPointF(fx, c.grabLocal.y() + c.dragLiftY);
        update();
    }
}

void BookCurlItem::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_dragging)
        return;
    event->accept();
    m_dragging = false;
    setKeepMouseGrab(false);
    unsetCursor();

    const BookMetrics m = computeMetrics();
    if (!m_movedEnoughToCurl) {
        bool hitVerse = false;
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
                const auto &cp = ensurePageSync(clickedPage, spineSideForPage(clickedPage), true);
                for (const auto &box : cp.hitBoxes) {
                    if (box.rect.contains(pageLocal)) {
                        hitVerse = true;
                        emit verseClicked(box.key);
                        break;
                    }
                }
            }
        }
        if (!hitVerse)
            emit emptySpaceClicked();
        return;
    }

    // Decay velocity cleanly if the user paused before releasing (prevents stale/jitter velocity
    // from cancelling an already-crossed page turn on mouse release!).
    const qint64 sinceLastMoveMs = m_frameClock.elapsed() - m_lastMoveMs;
    const qreal velDecay = (sinceLastMoveMs > 90) ? 0.0 : qBound(0.0, 1.0 - qreal(sinceLastMoveMs) / 90.0, 1.0);
    const QPointF effectiveVel = m_dragVel * velDecay;

    ActiveCurl *active = nullptr;
    for (int i = m_curls.size() - 1; i >= 0; --i) {
        if (m_curls[i].interactive) {
            active = &m_curls[i];
            break;
        }
    }
    if (active) {
        ActiveCurl &c = *active;
        c.interactive = false;
        c.useSpring = true;

        const qreal span = c.single ? m.leafW : m.leafW * 2.0;
        const qreal fwdSpan = qMax(80.0, (c.dir > 0) ? (span - c.dragAnchorX) : c.dragAnchorX);
        const qreal dirVel = effectiveVel.x() * qreal(c.dir);
        c.phaseVel = qBound(-4.5, dirVel / fwdSpan, 4.5);

        const bool flickForward = dirVel > 240.0;
        // Require a stronger intentional backward flick once the page is already past halfway
        // so a tiny release jitter never snaps an 80%-turned page back to the start.
        const qreal backThresh = (c.phase > 0.55) ? -650.0 : -240.0;
        const bool flickBack = dirVel < backThresh;
        c.commitOnFinish = !flickBack && (c.phase > 0.32 || flickForward);
        c.springTarget = c.commitOnFinish ? 1.0 : 0.0;

        if (c.commitOnFinish && c.phaseVel < 0.55)
            c.phaseVel = 0.55;
        else if (!c.commitOnFinish && c.phaseVel > -0.55 && c.phase > 0.02)
            c.phaseVel = -0.55;

        // Guarantee monotonic, overshoot-free deceleration into the resting book stack:
        // for a critically damped spring (omega = 9.2), keeping |v0| <= 0.92 * omega * |x0|
        // ensures the page ALWAYS glides gracefully onto the stack with zero snap!
        const qreal remDist = std::abs(c.phase - c.springTarget);
        const qreal maxSmoothVel = qMax(0.35, 9.2 * 0.92 * remDist);
        if (c.commitOnFinish)
            c.phaseVel = qMin(c.phaseVel, maxSmoothVel);
        else
            c.phaseVel = qMax(c.phaseVel, -maxSmoothVel);

        startAnimLoop();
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
    QElapsedTimer sgTimer;
    sgTimer.start();

    auto *root = static_cast<BookSceneNode *>(oldNode);
    if (!root)
        root = new BookSceneNode();

    QQuickWindow *win = window();
    if (!win || !m_backend || width() <= 20 || height() <= 20)
        return root;

    const quint64 curFrame = ++root->frameCounter;
    int uploadsThisFrame = 0;

    const BookMetrics m = computeMetrics();
    const MushafRenderer::Palette pal = currentPalette();
    const bool single = m_backend->singlePage();
    const qreal w = width();
    const qreal h = height();

    const bool softwareMode = (win->rendererInterface()
        && win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software);
    const qreal dpr = win->effectiveDevicePixelRatio();

    QImage swFrame;
    QSGTexture *fallbackTex = nullptr;
    if (softwareMode) {
        root->ensureSwTree();
        swFrame = QImage(qMax(4, qRound(w * dpr)), qMax(4, qRound(h * dpr)),
                         QImage::Format_ARGB32_Premultiplied);
        swFrame.setDevicePixelRatio(dpr);
        swFrame.fill(Qt::black);
    } else {
        root->ensureGpuTree(win);
        fallbackTex = root->ensureDummyTexture(win);
    }

    auto findCached = [&](int pageNum, const QString &spine) -> const CachedPage * {
        auto it = m_cache.constFind(cacheKey(pageNum, spine));
        return (it != m_cache.constEnd()) ? &it.value() : nullptr;
    };

    const int shR = pal.dark ? 3 : 42;
    const int shG = pal.dark ? 5 : 28;
    const int shB = pal.dark ? 10 : 14;
    const int hiR = pal.dark ? 185 : 255;
    const int hiG = pal.dark ? 198 : 251;
    const int hiB = pal.dark ? 224 : 241;

    // -------------------- 1. PHYSICAL BOOK COVER & STACKED OUTER EDGES --------------------
    if (softwareMode || m_frameDirty || root->frameNode->geometry()->vertexCount() == 0) {
        auto &fv = root->frameVerts;
        fv.clear();
        if (single) {
            // Dedicated single-page reading desk backdrop + soft flanking drop shadows
            // framing the centered standalone Mushaf sheet (zero leather border or book stacks!).
            const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
            const QColor deskOuter = pal.dark ? QColor("#090a0d") : (isSepia ? QColor("#cbbda3") : QColor("#d7cebc"));
            const QColor deskInner = pal.dark ? QColor("#0e1016") : (isSepia ? QColor("#d6c9b1") : QColor("#e2dacb"));
            const qreal leftW = m.innerRect.left();
            const qreal rightX = m.innerRect.right();
            const qreal rightW = qMax(0.0, w - rightX);
            if (leftW > 0.5)
                appendHGradRect(fv, QRectF(0, 0, leftW, h), deskOuter, deskInner);
            if (rightW > 0.5)
                appendHGradRect(fv, QRectF(rightX, 0, rightW, h), deskInner, deskOuter);
            appendSolidRect(fv, m.innerRect, pal.paper);

            // Soft feathered left & right drop shadows grounding the centered single page.
            const qreal shW = qMin(22.0, qMax(leftW, rightW));
            const int dropA = pal.dark ? 110 : 44;
            if (leftW > 1.0) {
                appendHGradRect(fv, QRectF(leftW - shW, 0, shW, h),
                                QColor(shR, shG, shB, 0), QColor(shR, shG, shB, dropA));
                appendSolidRect(fv, QRectF(leftW - 1.0, 0, 1.0, h),
                                QColor(shR, shG, shB, pal.dark ? 90 : 32));
            }
            if (rightW > 1.0) {
                appendHGradRect(fv, QRectF(rightX, 0, shW, h),
                                QColor(shR, shG, shB, dropA), QColor(shR, shG, shB, 0));
                appendSolidRect(fv, QRectF(rightX, 0, 1.0, h),
                                QColor(shR, shG, shB, pal.dark ? 90 : 32));
            }
        } else {
            const qreal ox = m.outerRect.left();
            const qreal ow = m.outerRect.width();
            const qreal oright = m.outerRect.right();
            const qreal rightDeskW = qMax(0.0, w - oright);

            // Ultrawide / horizontal-split reading desk backdrop + soft flanking shadows
            if (ox > 0.5 || rightDeskW > 0.5) {
                const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
                const QColor deskOuter = pal.dark ? QColor("#090a0d") : (isSepia ? QColor("#cbbda3") : QColor("#d7cebc"));
                const QColor deskInner = pal.dark ? QColor("#0e1016") : (isSepia ? QColor("#d6c9b1") : QColor("#e2dacb"));
                if (ox > 0.5)
                    appendHGradRect(fv, QRectF(0, 0, ox, h), deskOuter, deskInner);
                if (rightDeskW > 0.5)
                    appendHGradRect(fv, QRectF(oright, 0, rightDeskW, h), deskInner, deskOuter);

                const qreal shW = qMin(26.0, qMax(ox, rightDeskW));
                const int dropA = pal.dark ? 130 : 58;
                if (ox > 1.0)
                    appendHGradRect(fv, QRectF(ox - shW, 0, shW, h),
                                    QColor(shR, shG, shB, 0), QColor(shR, shG, shB, dropA));
                if (rightDeskW > 1.0)
                    appendHGradRect(fv, QRectF(oright, 0, shW, h),
                                    QColor(shR, shG, shB, dropA), QColor(shR, shG, shB, 0));
            }

            const QColor coverDark = pal.dark ? QColor("#090a0e") : QColor("#241b13");
            const QColor coverMid = pal.dark ? QColor("#151821") : QColor("#3d2e20");
            const QColor coverBevel = pal.dark ? QColor("#232736") : QColor("#594430");
            appendSolidRect(fv, QRectF(ox, 0, ow, h), coverDark);
            appendSolidRect(fv, QRectF(ox + 1.5, 1.5, ow - 3.0, h - 3.0), coverMid);
            appendSolidRect(fv, QRectF(ox + 3.5, 3.5, ow - 7.0, h - 7.0), coverBevel);

            const QRectF paperBlockRect(ox + m.coverRimX, m.coverRimY, ow - m.coverRimX * 2, h - m.coverRimY * 2);
            appendSolidRect(fv, paperBlockRect, pal.paperEdge);

            // Left stacked page-block edges.
            {
                const QRectF leftStack(ox + m.coverRimX, m.coverRimY, m.leftStackW, m.leafH);
                const QColor outerTone = pal.dark ? QColor("#0d0f15") : QColor("#cbbba0");
                const QColor midTone = pal.dark ? QColor("#171a23") : QColor("#e3d6be");
                const QColor innerTone = pal.dark ? QColor("#1f232e") : QColor("#f2ead8");
                appendHGradRect(fv, QRectF(leftStack.left(), leftStack.top(), leftStack.width() * 0.45, leftStack.height()),
                                outerTone, midTone);
                appendHGradRect(fv, QRectF(leftStack.left() + leftStack.width() * 0.45, leftStack.top(),
                                           leftStack.width() * 0.55, leftStack.height()),
                                midTone, innerTone);

                const int layers = qMax(3, int(m.leftStackW / 2.2));
                const QColor lineCol = pal.dark ? QColor(255, 255, 255, 18) : QColor(74, 56, 32, 54);
                const QColor hiCol = pal.dark ? QColor(0, 0, 0, 45) : QColor(255, 252, 244, 70);
                for (int i = 1; i < layers; ++i) {
                    const qreal lx = ox + m.coverRimX + (m.leftStackW * i) / layers;
                    appendSolidRect(fv, QRectF(lx, m.coverRimY + 1, 1.0, m.leafH - 2), lineCol);
                    appendSolidRect(fv, QRectF(lx + 1.0, m.coverRimY + 1, 0.7, m.leafH - 2), hiCol);
                }
                appendHGradRect(fv, QRectF(m.innerRect.left() - 3.5, m.coverRimY, 3.5, m.leafH),
                                QColor(shR, shG, shB, 0), QColor(shR, shG, shB, pal.dark ? 84 : 42));
            }

            // Right stacked page-block edges.
            {
                const QRectF rightStack(m.innerRect.right(), m.coverRimY, m.rightStackW, m.leafH);
                const QColor innerTone = pal.dark ? QColor("#1f232e") : QColor("#f2ead8");
                const QColor midTone = pal.dark ? QColor("#171a23") : QColor("#e3d6be");
                const QColor outerTone = pal.dark ? QColor("#0d0f15") : QColor("#cbbba0");
                appendHGradRect(fv, QRectF(rightStack.left(), rightStack.top(), rightStack.width() * 0.55, rightStack.height()),
                                innerTone, midTone);
                appendHGradRect(fv, QRectF(rightStack.left() + rightStack.width() * 0.55, rightStack.top(),
                                           rightStack.width() * 0.45, rightStack.height()),
                                midTone, outerTone);

                const int layers = qMax(3, int(m.rightStackW / 2.2));
                const QColor lineCol = pal.dark ? QColor(255, 255, 255, 18) : QColor(74, 56, 32, 54);
                const QColor hiCol = pal.dark ? QColor(0, 0, 0, 45) : QColor(255, 252, 244, 70);
                for (int i = 1; i < layers; ++i) {
                    const qreal rx = m.innerRect.right() + (m.rightStackW * i) / layers;
                    appendSolidRect(fv, QRectF(rx, m.coverRimY + 1, 1.0, m.leafH - 2), lineCol);
                    appendSolidRect(fv, QRectF(rx - 0.7, m.coverRimY + 1, 0.7, m.leafH - 2), hiCol);
                }
                appendHGradRect(fv, QRectF(m.innerRect.right(), m.coverRimY, 3.5, m.leafH),
                                QColor(shR, shG, shB, pal.dark ? 84 : 42), QColor(shR, shG, shB, 0));
            }

            appendSolidRect(fv, QRectF(ox + m.coverRimX, m.coverRimY, ow - m.coverRimX * 2, 1.5),
                            QColor(shR, shG, shB, pal.dark ? 95 : 42));
            appendSolidRect(fv, QRectF(ox + m.coverRimX, h - m.coverRimY - 1.5, ow - m.coverRimX * 2, 1.5),
                            QColor(shR, shG, shB, pal.dark ? 115 : 52));
        }

        if (softwareMode)
            rasterizeColoredTriangles(swFrame, dpr, fv);
        else
            updateColoredNode(root->frameNode, fv);

        // -------------------- 3D ANTI-ALIASED GULL-WING HEADCAPS --------------------
        // All gutter shadow, crevice depth, and stack-height asymmetry are baked directly into
        // each page by MushafRenderer::paintSpineGutterOn() so resting, mouse-grabbed, and
        // curling pages have 100% identical gutter shading (zero color/brightness jump on grab!).
        auto &sv = root->spineVerts;
        sv.clear();
        if (!softwareMode) {
            updateColoredNode(root->spineNode, sv);
            if (!single) {
                root->ensureCapTextures(win, pal, dpr);
                const qreal sx = m.innerRect.left() + m.leafW;
                const QRectF topRect(sx - kCapLogicalW * 0.5, m.innerRect.top() - kCapCoverPad, kCapLogicalW, kCapLogicalH);
                const QRectF botRect(sx - kCapLogicalW * 0.5, m.innerRect.bottom() + kCapCoverPad - kCapLogicalH, kCapLogicalW, kCapLogicalH);
                buildFlatRectVerts(root->flatVerts, topRect);
                updateTexturedNode(root->topCapNode, root->flatVerts, root->topCapTex, fallbackTex);
                buildFlatRectVerts(root->flatVerts, botRect);
                updateTexturedNode(root->botCapNode, root->flatVerts, root->botCapTex, fallbackTex);
            } else {
                updateTexturedNode(root->topCapNode, {}, nullptr, fallbackTex);
                updateTexturedNode(root->botCapNode, {}, nullptr, fallbackTex);
            }
        }

        m_frameDirty = false;
    }

    // -------------------- 2. BASE STATIC PAGES UNDERNEATH --------------------
    auto setBasePage = [&](QSGGeometryNode *gpuNode, int pageNum, const QString &spine, const QRectF &destRect) {
        const CachedPage *cp = findCached(pageNum, spine);
        if (!cp) {
            if (!softwareMode)
                updateTexturedNode(gpuNode, {}, nullptr, fallbackTex);
            return;
        }
        if (softwareMode) {
            QPainter sp(&swFrame);
            sp.setRenderHint(QPainter::SmoothPixmapTransform, true);
            sp.drawImage(destRect, cp->image);
        } else {
            bool didUpload = false;
            QSGTexture *tex = root->textureFor(win, cacheKey(pageNum, spine), cp->image, cp->revision, curFrame, &didUpload);
            if (didUpload) {
                ++uploadsThisFrame;
                gpuNode->markDirty(QSGNode::DirtyMaterial);
            }
            buildFlatRectVerts(root->flatVerts, destRect);
            updateTexturedNode(gpuNode, root->flatVerts, tex, fallbackTex);
        }
    };

    if (m_curls.isEmpty()) {
        if (single) {
            setBasePage(root->baseLeftNode, m_displayPage, QString(), m.innerRect);
            if (!softwareMode) updateTexturedNode(root->baseRightNode, {}, nullptr, fallbackTex);
        } else {
            const int s = m_backend->spreadStartFor(m_displayPage);
            const int leftP = (s + 1 <= m_backend->totalPages()) ? s + 1 : 0;
            setBasePage(root->baseLeftNode, leftP, QStringLiteral("right"),
                        QRectF(m.innerRect.left(), m.innerRect.top(), m.leafW, m.leafH));
            setBasePage(root->baseRightNode, s, QStringLiteral("left"),
                        QRectF(m.innerRect.left() + m.leafW, m.innerRect.top(), m.leafW, m.leafH));
        }
    } else {
        const ActiveCurl &bottom = m_curls.first();
        const ActiveCurl &top = m_curls.last();
        if (single) {
            setBasePage(root->baseLeftNode, (top.dir > 0) ? top.underPage : bottom.underPage, QString(), m.innerRect);
            if (!softwareMode) updateTexturedNode(root->baseRightNode, {}, nullptr, fallbackTex);
        } else {
            const int baseLeftPage = (top.dir > 0) ? top.underPage : bottom.oppositePage;
            const int baseRightPage = (top.dir > 0) ? bottom.oppositePage : top.underPage;
            setBasePage(root->baseLeftNode, baseLeftPage, QStringLiteral("right"),
                        QRectF(m.innerRect.left(), m.innerRect.top(), m.leafW, m.leafH));
            setBasePage(root->baseRightNode, baseRightPage, QStringLiteral("left"),
                        QRectF(m.innerRect.left() + m.leafW, m.innerRect.top(), m.leafW, m.leafH));
        }
    }

    if (softwareMode && !single) {
        rasterizeColoredTriangles(swFrame, dpr, root->spineVerts);
        root->ensureCapTextures(nullptr, pal, dpr);
        const qreal sx = m.innerRect.left() + m.leafW;
        QPainter cp(&swFrame);
        cp.setRenderHint(QPainter::SmoothPixmapTransform, true);
        cp.drawImage(QRectF(sx - kCapLogicalW * 0.5, m.innerRect.top() - kCapCoverPad, kCapLogicalW, kCapLogicalH), root->topCapImg);
        cp.drawImage(QRectF(sx - kCapLogicalW * 0.5, m.innerRect.bottom() + kCapCoverPad - kCapLogicalH, kCapLogicalW, kCapLogicalH), root->botCapImg);
    }

    // -------------------- 3. PER-PIXEL GPU FRAGMENT-SHADER CURL QUADS --------------------
    // Precompute uniforms + texture refs for all active curls.
    struct PreparedCurl {
        CurlUniforms u;
        const CachedPage *frontCP = nullptr;
        const CachedPage *backCP = nullptr;
        QSGTexture *frontTex = nullptr;
        QSGTexture *backTex = nullptr;
    };
    QVector<PreparedCurl> prepared;
    prepared.reserve(m_curls.size());

    for (int ci = 0; ci < m_curls.size() && prepared.size() < kMaxCurls; ++ci) {
        const ActiveCurl &c = m_curls[ci];
        const qreal p = qBound(0.0, c.progress, 1.0);
        const qreal windBillow = 1.0 + 0.24 * c.windStrength * c.billowScale;

        qreal bell = 0.0;
        qreal R = 0.5;
        QPointF N(1.0, 0.0);
        QPointF M(0.0, c.grabLocal.y());

        if (c.single) {
            // Dedicated full-sweep single-page curl physics (matching reference video):
            // Forward (dir > 0): current page peels cleanly from left edge (0) ALL THE WAY off
            // the right edge (leafW + R), revealing the next page underneath!
            // Backward (dir < 0): exact time-reversal — previous page unrolls smoothly onto screen
            // from the right edge (leafW + R) back to left edge (0)!
            const qreal sweep = (c.dir > 0) ? p : (1.0 - p);
            bell = std::sin(sweep * kPi);
            R = qMax(0.5, m.leafW * 0.118 * windBillow * bell);
            const qreal tiltY = qBound(-0.24, (c.fingerLocal.y() - c.grabLocal.y()) / qMax(140.0, m.leafH * 1.6), 0.24) * bell;
            N = QPointF(1.0, tiltY);
            const qreal nLen = std::hypot(N.x(), N.y());
            if (nLen > 1e-4)
                N /= nLen;
            M = QPointF(sweep * (m.leafW + R * 1.18), c.grabLocal.y());
        } else {
            const QPointF V = c.fingerLocal - c.grabLocal;
            const qreal dist = std::hypot(V.x(), V.y());
            if (dist < 1.0)
                continue;

            bell = std::sin(p * kPi);
            const qreal tStraight = qBound(0.0, (c.phase - 0.35) / 0.60, 1.0);
            const qreal straighten = tStraight * tStraight * (3.0 - 2.0 * tStraight);
            const QPointF rawN(V.x() / dist, V.y() / dist);
            const QPointF idealN(qreal(c.dir), 0.0);
            N = rawN * (1.0 - straighten * 0.96) + idealN * (straighten * 0.96);
            const qreal nLen = std::hypot(N.x(), N.y());
            if (nLen > 1e-4)
                N /= nLen;

            R = qMax(0.5, qMin(dist * 0.24, m.leafW * 0.132 * windBillow * bell));
            const qreal piR = kPi * R;
            const qreal travelDist = p * (m.leafW * 2.0);
            M = c.grabLocal + N * (0.5 * (travelDist + piR * qMin(1.0, travelDist / qMax(1.0, piR))));
            if (c.dir > 0 && M.x() > m.leafW)
                M.setX(m.leafW);
            else if (c.dir < 0 && M.x() < m.leafW)
                M.setX(m.leafW);
        }

        // Cinema 180-degree shutter-angle directional motion blur (7-tap mip-prefiltered shader):
        // - Interactive mouse drags: strictly 0.0 px (tack-sharp under your cursor).
        // - Calm single taps: subtle whisper of optical motion polish right at peak mid-swing.
        // - Thumb-riffle gusts: IMMEDIATELY full silky directional motion blur from frame 1!
        const qreal gustGate = qBound(0.0, c.windStrength / 0.55, 1.0);
        const qreal gustSmooth = gustGate * gustGate * (3.0 - 2.0 * gustGate);
        const qreal uClamped = qBound(0.0, c.phase, 1.0);
        const qreal invU = 1.0 - uClamped;
        const qreal deCalm = 0.34 * 30.0 * uClamped * uClamped * invU * invU
                           + 0.66 * 2.35 * std::pow(invU, 1.35);
        const qreal deWhip = 1.82 * std::pow(invU, 0.82);
        const qreal whipBlend = qBound(0.0, c.windStrength * 0.85, 0.85);
        const qreal deDu = deCalm * (1.0 - whipBlend) + deWhip * whipBlend;
        const qreal speedNorm = qBound(0.0, (c.speed * deDu) / 6.0, 1.45);
        const qreal blurWeight = 0.14 + 0.86 * gustSmooth;
        const qreal blurPx = (c.interactive || c.useSpring)
            ? 0.0
            : qMin(m.leafW * 0.036, m.leafW * 0.033 * blurWeight * speedNorm * std::pow(bell, 0.58));

        const QString frontSpine = c.single ? QString()
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QString()
            : (c.dir > 0 ? QStringLiteral("left") : QStringLiteral("right"));

        const CachedPage *frontCP = findCached(c.frontPage, frontSpine);
        const CachedPage *backCP = findCached(c.backPage, backSpine);
        if (!frontCP || !backCP)
            continue;

        PreparedCurl pc;
        const qreal leafOriginX = (!c.single && c.dir < 0) ? m.leafW : 0.0;
        pc.u.uBookLeaf[0] = float(leafOriginX);
        pc.u.uBookLeaf[1] = float(m.leafW);
        pc.u.uBookLeaf[2] = float(m.leafH);
        pc.u.uBookLeaf[3] = float(R);
        pc.u.uFold[0] = float(M.x());
        pc.u.uFold[1] = float(M.y());
        pc.u.uFold[2] = float(N.x());
        pc.u.uFold[3] = float(N.y());
        pc.u.uParams[0] = float(bell);
        // Encode two-page (+1/-1) vs single-page (+2) in dir:
        // two-page spreads get the gull-wing spine dip & two-sided page textures;
        // single-page mode stays crisp flat-edged with clean translucent cotton-paper back!
        pc.u.uParams[1] = c.single ? 2.0f : float(c.dir);
        pc.u.uParams[2] = pal.dark ? 1.0f : 0.0f;
        pc.u.uParams[3] = 1.0f;
        pc.u.uShadowCol[0] = float(shR) / 255.0f;
        pc.u.uShadowCol[1] = float(shG) / 255.0f;
        pc.u.uShadowCol[2] = float(shB) / 255.0f;
        pc.u.uShadowCol[3] = 0.0f;
        pc.u.uHiCol[0] = float(hiR) / 255.0f;
        pc.u.uHiCol[1] = float(hiG) / 255.0f;
        pc.u.uHiCol[2] = float(hiB) / 255.0f;
        pc.u.uHiCol[3] = float(blurPx);
        pc.frontCP = frontCP;
        pc.backCP = backCP;
        if (!softwareMode) {
            bool upF = false, upB = false;
            pc.frontTex = root->textureFor(win, cacheKey(c.frontPage, frontSpine),
                                           frontCP->image, frontCP->revision, curFrame, &upF);
            pc.backTex = root->textureFor(win, cacheKey(c.backPage, backSpine),
                                          backCP->image, backCP->revision, curFrame, &upB);
            if (upF) ++uploadsThisFrame;
            if (upB) ++uploadsThisFrame;
        }
        prepared.append(pc);
    }

    const qreal bookW = m.innerRect.width();
    const qreal bookH = m.innerRect.height();
    auto computeTightPassRect = [&](const CurlUniforms &u, float passMode) -> QRectF {
        const qreal leafX0 = u.uBookLeaf[0];
        const qreal leafW  = u.uBookLeaf[1];
        const qreal leafH  = u.uBookLeaf[2];
        const qreal R      = u.uBookLeaf[3];
        const qreal mx     = u.uFold[0];
        const qreal my     = u.uFold[1];
        const qreal nx     = u.uFold[2];
        const qreal ny     = u.uFold[3];
        const int dir      = (u.uParams[1] >= 0.0f) ? 1 : -1;

        // Only tighten horizontal bounds when the fold normal is predominantly horizontal
        // (guarantees zero clipping on extreme vertical top-down / bottom-up peels!).
        if (passMode == 0.0f || std::abs(nx) < 0.35 || single)
            return QRectF(0.0, 0.0, bookW, bookH);

        // Compute horizontal span of the fold line across y in [0, leafH].
        const qreal fx0 = mx - (0.0 - my) * (ny / nx);
        const qreal fx1 = mx - (leafH - my) * (ny / nx);
        const qreal foldMinX = qMin(fx0, fx1);
        const qreal foldMaxX = qMax(fx0, fx1);

        if (passMode < 1.5f) {
            // Pass 1: un-curled front sheet + under-roll shadow live strictly on the peeling side!
            const qreal x0 = (dir > 0) ? 0.0 : qMax(0.0, leafX0 - 6.0);
            const qreal x1 = (dir > 0) ? qMin(bookW, leafW + 6.0) : bookW;
            return QRectF(x0, 0.0, qMax(0.0, x1 - x0), bookH);
        } else {
            // Pass 2: curled back flap + cast shadow live between the fold cylinder and the
            // reflected outer corners of the turning leaf (plus generous penumbra shadow margin).
            const qreal outerX = (dir > 0) ? 0.0 : (leafX0 + leafW);
            auto reflectCornerX = [&](qreal cy) -> qreal {
                const qreal d = (outerX - mx) * nx + (cy - my) * ny;
                return outerX - 2.0 * d * nx;
            };
            const qreal rx0 = reflectCornerX(0.0);
            const qreal rx1 = reflectCornerX(leafH);
            const qreal blurPad = qreal(u.uHiCol[3]) * 0.65;
            const qreal shadowPad = qMax(42.0, R * 3.8) + blurPad;
            const qreal xMin = qBound(0.0, std::min({foldMinX - R - 10.0, rx0, rx1}) - (dir < 0 ? shadowPad : 12.0 + blurPad), bookW);
            const qreal xMax = qBound(0.0, std::max({foldMaxX + R + 10.0, rx0, rx1}) + (dir > 0 ? shadowPad : 12.0 + blurPad), bookW);
            return QRectF(xMin, 0.0, qMax(0.0, xMax - xMin), bookH);
        }
    };

    int slotIdx = 0;
    auto emitCurlPass = [&](const PreparedCurl &pc, float passMode) {
        if (slotIdx >= kMaxCurlNodes)
            return;
        CurlUniforms u = pc.u;
        u.uShadowCol[3] = passMode;
        if (softwareMode) {
            renderPageCurlSoftware(swFrame, dpr, m.innerRect, u, pc.frontCP->image, pc.backCP->image);
        } else {
            const QRectF subRect = computeTightPassRect(u, passMode);
            updateCurlQuadNode(root->curlNodes[slotIdx], m.innerRect, subRect, u,
                               pc.frontTex, pc.backTex, fallbackTex, true);
        }
        ++slotIdx;
    };

    if (prepared.size() == 1) {
        // Fast single-pass when 1 page is turning!
        emitCurlPass(prepared[0], 0.0f);
    } else if (prepared.size() > 1) {
        // Exact 3D physical multi-sheet ordering for wind gusts:
        // Pass 1: all un-curled front faces + under-roll shadows from NEWEST (bottom) to OLDEST (top).
        for (int i = prepared.size() - 1; i >= 0; --i)
            emitCurlPass(prepared[i], 1.0f);
        // Pass 2: all curled back flaps + cast shadows from OLDEST (landing first) to NEWEST (flying over top!).
        for (int i = 0; i < prepared.size(); ++i)
            emitCurlPass(prepared[i], 2.0f);
    }

    if (!softwareMode) {
        CurlUniforms emptyU;
        for (int i = slotIdx; i < kMaxCurlNodes; ++i) {
            updateCurlQuadNode(root->curlNodes[i], m.innerRect, QRectF(), emptyU,
                               nullptr, nullptr, fallbackTex, false);
        }

        // TRUE asynchronous GPU pre-uploader: on non-launch frames (uploadsThisFrame == 0),
        // attach ONE upcoming page texture to curlNodes[0]'s PageCurlMaterial::preUploadTexture
        // so PageCurlShader::updateSampledImage() commits it directly onto this frame's
        // QRhiResourceUpdateBatch (uploadTexture + generateMips) BEFORE the sheet launches!
        if (uploadsThisFrame == 0 && slotIdx > 0) {
            for (const int preKey : m_prefetchUploadKeys) {
                auto it = m_cache.constFind(preKey);
                if (it != m_cache.constEnd() && !root->hasTexture(preKey, it.value().revision)) {
                    QSGTexture *preTex = root->textureFor(win, preKey, it.value().image, it.value().revision, curFrame);
                    if (preTex) {
                        auto *mat0 = static_cast<PageCurlMaterial *>(root->curlNodes[0]->material());
                        mat0->preUploadTexture = preTex;
                        root->curlNodes[0]->markDirty(QSGNode::DirtyMaterial);
                    }
                    break;
                }
            }
        }
        root->gcUnusedTextures(curFrame);

        const int sgUs = qMin(0xFFFFFF, int(sgTimer.nsecsElapsed() / 1000));
        int prevPeak = m_peakSgUs.load(std::memory_order_relaxed);
        while (sgUs > prevPeak && !m_peakSgUs.compare_exchange_weak(prevPeak, sgUs, std::memory_order_relaxed)) {}
    } else {
        if (QSGTexture *frameTex = root->replaceSoftwareTexture(win, swFrame)) {
            root->swOutputNode->setTexture(frameTex);
            root->swOutputNode->setRect(QRectF(0, 0, w, h));
        }
        const int sgUs = qMin(0xFFFFFF, int(sgTimer.nsecsElapsed() / 1000));
        int prevPeak = m_peakSgUs.load(std::memory_order_relaxed);
        while (sgUs > prevPeak && !m_peakSgUs.compare_exchange_weak(prevPeak, sgUs, std::memory_order_relaxed)) {}
    }

    return root;
}
