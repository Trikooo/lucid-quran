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
constexpr int kMaxCurls = 3;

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

// Updates a persistent colored QSGGeometryNode in-place with zero buffer churn.
void updateColoredNode(QSGGeometryNode *node, const QVector<QSGGeometry::ColoredPoint2D> &verts) {
    QSGGeometry *geom = node->geometry();
    const int n = verts.size();
    if (n == 0) {
        if (geom->vertexCount() != 0) {
            geom->setVertexCount(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }
    if (geom->vertexCount() < n)
        geom->allocate(n);
    else if (geom->vertexCount() != n)
        geom->setVertexCount(n);
    memcpy(geom->vertexData(), verts.constData(), size_t(n) * sizeof(QSGGeometry::ColoredPoint2D));
    node->markDirty(QSGNode::DirtyGeometry);
}

// Updates a persistent textured QSGGeometryNode in-place with 4x anisotropic mipmapped filtering.
// Always binds a valid non-null texture (dummyTex when cleared) so QSGOpaqueTextureMaterial
// never dereferences a null or evicted QSGTexture*.
void updateTexturedNode(QSGGeometryNode *node,
                        const QVector<QSGGeometry::TexturedPoint2D> &verts,
                        QSGTexture *tex,
                        QSGTexture *fallbackTex) {
    QSGGeometry *geom = node->geometry();
    QSGTexture *safeTex = tex ? tex : fallbackTex;
    const int n = (tex && !verts.isEmpty()) ? verts.size() : 0;

    auto *mat = static_cast<QSGTextureMaterial *>(node->material());
    if (safeTex && mat->texture() != safeTex) {
        mat->setTexture(safeTex);
        node->markDirty(QSGNode::DirtyMaterial);
    }

    if (n == 0) {
        if (geom->vertexCount() != 0) {
            geom->setVertexCount(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }

    if (geom->vertexCount() < n)
        geom->allocate(n);
    else if (geom->vertexCount() != n)
        geom->setVertexCount(n);
    memcpy(geom->vertexData(), verts.constData(), size_t(n) * sizeof(QSGGeometry::TexturedPoint2D));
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

QSGGeometryNode *createPersistentTexturedNode() {
    auto *node = new QSGGeometryNode();
    auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 0);
    geom->setDrawingMode(QSGGeometry::DrawTriangles);
    geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
    node->setGeometry(geom);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *mat = new QSGTextureMaterial();
    mat->setFiltering(QSGTexture::Linear);
    mat->setMipmapFiltering(QSGTexture::Linear);
    mat->setAnisotropyLevel(QSGTexture::Anisotropy4x);
    mat->setFlag(QSGMaterial::Blending, false);
    node->setMaterial(mat);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

struct GridPt {
    QPointF pos;
    float u = 0;
    float v = 0;
    qreal s = 0;
    qreal zNorm = 0;
    bool isBack = false;
    float shadeAlpha = 0.0f;
    int shadeR = 0;
    int shadeG = 0;
    int shadeB = 0;
};

// Persistent GPU Scene Graph root node: owns mipmapped GPU textures AND reusable
// geometry node pools so page flips execute with ZERO per-frame node allocations!
class BookSceneNode : public QSGNode {
public:
    struct TexEntry {
        QSGTexture *texture = nullptr;
        quint64 revision = 0;
        quint64 lastFrame = 0;
    };

    struct CurlSlot {
        QSGClipNode *underShadowClip = nullptr;
        QSGGeometryNode *underShadowNode = nullptr;
        QSGGeometryNode *frontNode = nullptr;
        QSGGeometryNode *frontShadeNode = nullptr;
        QSGClipNode *flapShadowClip = nullptr;
        QSGGeometryNode *flapShadowNode = nullptr;
        QSGGeometryNode *backNode = nullptr;
        QSGGeometryNode *backShadeNode = nullptr;
        QSGGeometryNode *edgeRimNode = nullptr;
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
        delete softwareFrameTex;
        softwareFrameTex = nullptr;
        delete dummyTex;
        dummyTex = nullptr;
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

        for (int i = 0; i < kMaxCurls; ++i) {
            CurlSlot &s = curlSlots[i];
            s.underShadowClip = new QSGClipNode();
            s.underShadowClip->setIsRectangular(true);
            s.underShadowNode = createPersistentColoredNode(QSGGeometry::DynamicPattern);
            s.underShadowClip->appendChildNode(s.underShadowNode);
            appendChildNode(s.underShadowClip);

            s.frontNode = createPersistentTexturedNode();
            if (fallback) static_cast<QSGTextureMaterial *>(s.frontNode->material())->setTexture(fallback);
            appendChildNode(s.frontNode);

            s.frontShadeNode = createPersistentColoredNode(QSGGeometry::DynamicPattern);
            appendChildNode(s.frontShadeNode);

            s.flapShadowClip = new QSGClipNode();
            s.flapShadowClip->setIsRectangular(true);
            s.flapShadowNode = createPersistentColoredNode(QSGGeometry::DynamicPattern);
            s.flapShadowClip->appendChildNode(s.flapShadowNode);
            appendChildNode(s.flapShadowClip);

            s.backNode = createPersistentTexturedNode();
            if (fallback) static_cast<QSGTextureMaterial *>(s.backNode->material())->setTexture(fallback);
            appendChildNode(s.backNode);

            s.backShadeNode = createPersistentColoredNode(QSGGeometry::DynamicPattern);
            appendChildNode(s.backShadeNode);

            s.edgeRimNode = createPersistentColoredNode(QSGGeometry::DynamicPattern);
            appendChildNode(s.edgeRimNode);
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
        frameNode = spineNode = baseLeftNode = baseRightNode = nullptr;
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

    // Never evicts inside textureFor() — guarantees zero use-after-free mid-frame!
    QSGTexture *textureFor(QQuickWindow *win, int key, const QImage &img, quint64 rev, quint64 curFrame) {
        if (img.isNull())
            return nullptr;
        auto it = textures.find(key);
        if (it != textures.end() && it.value().revision == rev && it.value().texture) {
            it.value().lastFrame = curFrame;
            return it.value().texture;
        }
        if (it != textures.end()) {
            // Defer deletion of replaced texture until end-of-frame gc if needed; safe if not bound.
            retiredTextures.append({it.value().texture, curFrame});
            it.value().texture = nullptr;
        }
        QSGTexture *tex = win->createTextureFromImage(img, QQuickWindow::TextureHasMipmaps);
        if (tex) {
            tex->setFiltering(QSGTexture::Linear);
            tex->setMipmapFiltering(QSGTexture::Linear);
            tex->setAnisotropyLevel(QSGTexture::Anisotropy4x);
            tex->setHorizontalWrapMode(QSGTexture::ClampToEdge);
            tex->setVerticalWrapMode(QSGTexture::ClampToEdge);
        }
        textures.insert(key, {tex, rev, curFrame});
        return tex;
    }

    // Safe post-frame garbage collection: ONLY frees textures not referenced by ANY
    // material for at least 3 frames, preventing any dangling QSGTexture* pointer!
    void gcUnusedTextures(quint64 curFrame) {
        for (int i = retiredTextures.size() - 1; i >= 0; --i) {
            if (curFrame > retiredTextures[i].second + 2) {
                delete retiredTextures[i].first;
                retiredTextures.removeAt(i);
            }
        }
        if (textures.size() <= 36)
            return;
        for (auto it = textures.begin(); it != textures.end() && textures.size() > 28; ) {
            if (curFrame > it.value().lastFrame + 2) {
                delete it.value().texture;
                it = textures.erase(it);
            } else {
                ++it;
            }
        }
    }

    QHash<int, TexEntry> textures;
    QVector<QPair<QSGTexture *, quint64>> retiredTextures;
    QSGTexture *softwareFrameTex = nullptr;
    QSGTexture *dummyTex = nullptr;
    quint64 frameCounter = 0;

    bool gpuTreeBuilt = false;
    bool swTreeBuilt = false;

    QSGGeometryNode *frameNode = nullptr;
    QSGGeometryNode *baseLeftNode = nullptr;
    QSGGeometryNode *baseRightNode = nullptr;
    QSGGeometryNode *spineNode = nullptr;
    CurlSlot curlSlots[kMaxCurls];
    QSGSimpleTextureNode *swOutputNode = nullptr;

    // Reusable scratch vertex buffers (zero heap churn per animation frame!).
    QVector<QSGGeometry::ColoredPoint2D> frameVerts;
    QVector<QSGGeometry::ColoredPoint2D> spineVerts;
    QVector<QSGGeometry::TexturedPoint2D> flatVerts;
    QVector<GridPt> grid;
    QVector<QSGGeometry::ColoredPoint2D> underShadowVerts;
    QVector<QSGGeometry::TexturedPoint2D> frontVerts;
    QVector<QSGGeometry::ColoredPoint2D> frontShadeVerts;
    QVector<QSGGeometry::ColoredPoint2D> flapShadowVerts;
    QVector<QSGGeometry::TexturedPoint2D> backVerts;
    QVector<QSGGeometry::ColoredPoint2D> backShadeVerts;
    QVector<QSGGeometry::ColoredPoint2D> edgeRimVerts;
};

// Exact software scanline triangle rasterizers used ONLY when Qt Quick runs on
// QSGRendererInterface::Software (headless --screenshot or software fallback).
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

} // namespace

BookCurlItem::BookCurlItem(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    m_frameClock.start();
    m_animTimer.setTimerType(Qt::PreciseTimer);
    m_animTimer.setInterval(8); // 120Hz GUI-thread animation driver (zero render-thread races!)
    connect(&m_animTimer, &QTimer::timeout, this, &BookCurlItem::onAnimationTick);
    m_prewarmTimer.setSingleShot(true);
    m_prewarmTimer.setInterval(20);
    connect(&m_prewarmTimer, &QTimer::timeout, this, &BookCurlItem::prewarmAdjacent);
}

BookCurlItem::~BookCurlItem() = default;

void BookCurlItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange && value.window) {
        prepareVisiblePages();
        update();
    }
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
        connect(m_backend, &Backend::turned, this, &BookCurlItem::onTurned);
        connect(m_backend, &Backend::viewModeChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::selectionChanged, this, &BookCurlItem::onBackendStateChanged);
        connect(m_backend, &Backend::bookmarksChanged, this, &BookCurlItem::onBackendStateChanged);
    }
    invalidateCache();
    emit backendChanged();
    prepareVisiblePages();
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
    prepareVisiblePages();
    update();
}

void BookCurlItem::setFontFamily(const QString &family) {
    if (family == m_fontFamily)
        return;
    m_fontFamily = family;
    invalidateCache();
    emit appearanceChanged();
    prepareVisiblePages();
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
    return (pageNum % 2 == 1) ? QStringLiteral("left") : QStringLiteral("right");
}

void BookCurlItem::invalidateCache() {
    m_cache.clear();
    m_prewarmQueue.clear();
    m_frameDirty = true;
    m_revisionCounter++;
    m_prewarmTimer.start(35);
}

void BookCurlItem::trimCache() {
    while (m_cache.size() > 24) {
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
    // Supersample at >= 1.5x on 1x displays so mipmapped curved Arabic script has zero pixelation!
    const qreal winDpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const qreal dpr = qBound(1.5, winDpr, 2.5);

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
    // Never steal CPU from an active animation frame!
    if (!m_curls.isEmpty() || m_dragging) {
        m_prewarmTimer.start(60);
        return;
    }

    if (m_prewarmQueue.isEmpty()) {
        const bool single = m_backend->singlePage();
        const int base = single ? m_displayPage : m_backend->spreadStartFor(m_displayPage);
        QList<int> candidates;
        if (single)
            candidates << base + 1 << base - 1 << base + 2 << base + 3 << base - 2;
        else
            candidates << base + 2 << base + 3 << base - 2 << base - 1 << base + 4 << base + 5;
        for (int p : candidates) {
            if (p >= 1 && p <= m_backend->totalPages()) {
                const QString sp = spineSideForPage(p);
                if (!m_cache.contains(cacheKey(p, sp)))
                    m_prewarmQueue.append(p);
            }
        }
    }

    if (!m_prewarmQueue.isEmpty()) {
        const int p = m_prewarmQueue.takeFirst();
        ensurePage(p, spineSideForPage(p));
        if (!m_prewarmQueue.isEmpty())
            m_prewarmTimer.start(18); // Staggered 1-page-per-tick warming keeps UI butter smooth!
    }
}

void BookCurlItem::prepareVisiblePages() {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    const bool single = m_backend->singlePage();
    if (m_curls.isEmpty()) {
        if (single) {
            ensurePage(m_displayPage, QStringLiteral("right"));
        } else {
            const int s = m_backend->spreadStartFor(m_displayPage);
            const int leftP = (s + 1 <= m_backend->totalPages()) ? s + 1 : 0;
            ensurePage(leftP, QStringLiteral("right"));
            ensurePage(s, QStringLiteral("left"));
        }
        return;
    }

    const ActiveCurl &bottom = m_curls.first();
    const ActiveCurl &top = m_curls.last();
    if (single) {
        ensurePage(top.underPage, QStringLiteral("right"));
    } else {
        const int baseLeftPage = (top.dir > 0) ? top.underPage : bottom.oppositePage;
        const int baseRightPage = (top.dir > 0) ? bottom.oppositePage : top.underPage;
        ensurePage(baseLeftPage, QStringLiteral("right"));
        ensurePage(baseRightPage, QStringLiteral("left"));
    }
    for (const ActiveCurl &c : m_curls) {
        const QString frontSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("left") : QStringLiteral("right"));
        ensurePage(c.frontPage, frontSpine);
        ensurePage(c.backPage, backSpine);
    }
}

void BookCurlItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        invalidateCache();
        prepareVisiblePages();
        update();
    }
}

void BookCurlItem::onThemeChanged() {
    invalidateCache();
    prepareVisiblePages();
    update();
}

void BookCurlItem::onBackendStateChanged() {
    if (m_backend)
        m_displayPage = m_backend->page();
    invalidateCache();
    prepareVisiblePages();
    update();
}

void BookCurlItem::onAnimationTick() {
    advanceAnimations();
    prepareVisiblePages();
    update();
}

QPointF BookCurlItem::constrainFinger(const QPointF &grab, const QPointF &raw,
                                      int dir, const BookMetrics &m) const {
    const bool single = m_backend && m_backend->singlePage();
    const qreal spineX = m.leafW;

    QPointF f = raw;
    f.setY(qBound(-m.leafH * 0.16, f.y(), m.leafH * 1.16));

    if (dir > 0)
        f.setX(qBound(2.0, f.x(), single ? m.leafW * 1.98 : m.leafW * 2.0));
    else
        f.setX(qBound(0.0, f.x(), m.leafW * 2.0 - 2.0));

    // Spine hinge circle constraints keep the bound sheet firmly attached to the book spine.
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

QPointF BookCurlItem::keyboardFingerAt(const ActiveCurl &c, qreal t, const BookMetrics &m) const {
    // Crisp, responsive paper-flick curve: immediate smooth lift-off, swift arc
    // across the spine, and whisper-soft deceleration into the resting page.
    const qreal u = qBound(0.0, t, 1.0);
    const qreal e = (u < 0.09)
        ? (u / 0.09) * (u / 0.09) * 0.13
        : 0.13 + 0.87 * (1.0 - std::pow(1.0 - (u - 0.09) / 0.91, 2.35));
    const qreal arcLift = std::sin(e * kPi) * m.leafH * 0.105;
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
    const int newDir = direction >= 0 ? 1 : -1;

    // If the user reverses direction mid-flight (or jumps non-adjacently), cleanly
    // settle in-flight curls first so opposite-direction sheets never collide or glitch!
    if (!m_curls.isEmpty() && m_curls.first().dir != newDir) {
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }
    }

    // Rapid same-direction flips accelerate older sheets and peel the new leaf right behind!
    for (ActiveCurl &existing : m_curls) {
        existing.durationMs = qMin(existing.durationMs, 155.0);
    }
    while (m_curls.size() >= kMaxCurls) {
        finalizeCurl(m_curls.first());
        m_curls.removeFirst();
    }

    ActiveCurl curl;
    curl.dir = newDir;
    curl.single = single;
    curl.interactive = false;
    curl.commitOnFinish = true;
    curl.backendCommitted = true;
    curl.durationMs = m_curls.isEmpty() ? 295.0 : 175.0;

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
            m_frameDirty = true;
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
            curl.grabLocal = QPointF(0.0, m.leafH * 0.78);
            curl.startFinger = QPointF(4.0, m.leafH * 0.78);
            curl.targetFinger = QPointF(m.leafW * 2.0, m.leafH * 0.78);
        } else {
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

    if (curl.frontPage > 0) ensurePage(curl.frontPage, spineSideForPage(curl.frontPage));
    if (curl.backPage > 0) ensurePage(curl.backPage, spineSideForPage(curl.backPage));
    if (curl.underPage > 0) ensurePage(curl.underPage, spineSideForPage(curl.underPage));
    if (curl.oppositePage > 0) ensurePage(curl.oppositePage, spineSideForPage(curl.oppositePage));

    m_curls.append(curl);
    prepareVisiblePages();
    m_lastTickNs = m_frameClock.nsecsElapsed();
    if (!m_animTimer.isActive())
        m_animTimer.start();
    if (!wasFlipping)
        emit flippingChanged();
    update();
}

void BookCurlItem::previewCurl(qreal progress, qreal grabYRatio) {
    if (!m_backend)
        return;
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();
    m_animTimer.stop();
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
    prepareVisiblePages();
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
    }
    m_prewarmQueue.clear();
    m_prewarmTimer.start(25);
}

void BookCurlItem::advanceAnimations() {
    if (m_previewFrozen || m_curls.isEmpty()) {
        m_animTimer.stop();
        return;
    }

    const qint64 nowNs = m_frameClock.nsecsElapsed();
    qreal dtMs = (m_lastTickNs > 0) ? qreal(nowNs - m_lastTickNs) / 1e6 : 8.0;
    dtMs = qBound(1.0, dtMs, 36.0);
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

    if (!anyAnimating)
        m_animTimer.stop();

    if (m_curls.isEmpty() && !m_dragging)
        emit flippingChanged();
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

        const bool single = m_backend->singlePage();
        const QPointF localPress = m_pressPos - m.innerRect.topLeft();
        int dir = 0;
        if (single) {
            dir = (delta.x() >= 0) ? 1 : -1;
        } else {
            if (localPress.x() < m.leafW && delta.x() >= -6.0)
                dir = 1;
            else if (localPress.x() >= m.leafW && delta.x() <= 6.0)
                dir = -1;
            else
                dir = (delta.x() >= 0) ? 1 : -1;
        }

        const int curStart = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
        if (dir > 0 && (single ? curStart >= m_backend->totalPages() : curStart + 2 > m_backend->totalPages())) {
            m_dragging = false;
            return;
        }
        if (dir < 0 && (single ? curStart <= 1 : curStart - 2 < 1)) {
            m_dragging = false;
            return;
        }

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
        prepareVisiblePages();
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
        const bool flickForward = (c.dir > 0 && m_dragVelX > 280.0) || (c.dir < 0 && m_dragVelX < -280.0);
        const bool flickBack = (c.dir > 0 && m_dragVelX < -280.0) || (c.dir < 0 && m_dragVelX > 280.0);
        c.commitOnFinish = !flickBack && (c.progress > 0.28 || flickForward);

        c.startFinger = c.fingerLocal;
        if (c.commitOnFinish) {
            const qreal targetX = (c.dir > 0) ? (c.single ? m.leafW * 1.96 : m.leafW * 2.0) : 0.0;
            c.targetFinger = QPointF(targetX, c.grabLocal.y());
            c.durationMs = qBound(135.0, (1.0 - c.progress) * 310.0, 290.0);
        } else {
            const qreal returnX = (c.dir > 0) ? 2.0 : (c.single ? 2.0 : m.leafW * 2.0 - 2.0);
            c.targetFinger = QPointF(returnX, c.grabLocal.y());
            c.durationMs = qBound(125.0, c.progress * 260.0, 240.0);
        }
        c.elapsedMs = 0.0;
        m_lastTickNs = m_frameClock.nsecsElapsed();
        if (!m_animTimer.isActive())
            m_animTimer.start();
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

    QQuickWindow *win = window();
    if (!win || !m_backend || width() <= 20 || height() <= 20)
        return root;

    const quint64 curFrame = ++root->frameCounter;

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

    // Read-only lookup into the GUI-thread-populated page image cache (zero QFont/QPainter on render thread!).
    auto findCached = [&](int pageNum, const QString &spine) -> const CachedPage * {
        auto it = m_cache.constFind(cacheKey(pageNum, spine));
        return (it != m_cache.constEnd()) ? &it.value() : nullptr;
    };

    // Warm paper-bounce umbra color (avoids muddy artificial pure-black shadows!).
    const int shR = pal.dark ? 4 : 42;
    const int shG = pal.dark ? 6 : 28;
    const int shB = pal.dark ? 12 : 14;
    // Luminous warm cellulose paper highlight / Fresnel sheen color.
    const int hiR = pal.dark ? 185 : 255;
    const int hiG = pal.dark ? 198 : 250;
    const int hiB = pal.dark ? 224 : 238;

    // -------------------- 1. PHYSICAL BOOK COVER & STACKED OUTER EDGES --------------------
    if (softwareMode || m_frameDirty || root->frameNode->geometry()->vertexCount() == 0) {
        auto &fv = root->frameVerts;
        fv.clear();
        const QColor coverDark = pal.dark ? QColor("#090a0e") : QColor("#241b13");
        const QColor coverMid = pal.dark ? QColor("#151821") : QColor("#3d2e20");
        const QColor coverBevel = pal.dark ? QColor("#232736") : QColor("#594430");
        appendSolidRect(fv, QRectF(0, 0, w, h), coverDark);
        appendSolidRect(fv, QRectF(1.5, 1.5, w - 3.0, h - 3.0), coverMid);
        appendSolidRect(fv, QRectF(3.5, 3.5, w - 7.0, h - 7.0), coverBevel);

        const QRectF paperBlockRect(m.coverRimX, m.coverRimY, w - m.coverRimX * 2, h - m.coverRimY * 2);
        appendSolidRect(fv, paperBlockRect, pal.paperEdge);

        // Left stacked page-block edges (dynamic thickness proportional to remaining pages).
        {
            const QRectF leftStack(m.coverRimX, m.coverRimY, m.leftStackW, m.leafH);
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
                const qreal lx = m.coverRimX + (m.leftStackW * i) / layers;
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

        appendSolidRect(fv, QRectF(m.coverRimX, m.coverRimY, w - m.coverRimX * 2, 1.5),
                        QColor(shR, shG, shB, pal.dark ? 95 : 42));
        appendSolidRect(fv, QRectF(m.coverRimX, h - m.coverRimY - 1.5, w - m.coverRimX * 2, 1.5),
                        QColor(shR, shG, shB, pal.dark ? 115 : 52));

        if (softwareMode)
            rasterizeColoredTriangles(swFrame, dpr, fv);
        else
            updateColoredNode(root->frameNode, fv);

        // Center hairline crease at the spine.
        auto &sv = root->spineVerts;
        sv.clear();
        if (!single) {
            appendSolidRect(sv, QRectF(m.innerRect.left() + m.leafW - 0.75, m.innerRect.top(), 1.5, m.leafH),
                            QColor(shR, shG, shB, pal.dark ? 155 : 64));
        }
        if (!softwareMode)
            updateColoredNode(root->spineNode, sv);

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
            QSGTexture *tex = root->textureFor(win, cacheKey(pageNum, spine), cp->image, cp->revision, curFrame);
            buildFlatRectVerts(root->flatVerts, destRect);
            updateTexturedNode(gpuNode, root->flatVerts, tex, fallbackTex);
        }
    };

    if (m_curls.isEmpty()) {
        if (single) {
            setBasePage(root->baseLeftNode, m_displayPage, QStringLiteral("right"), m.innerRect);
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
            setBasePage(root->baseLeftNode, top.underPage, QStringLiteral("right"), m.innerRect);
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

    if (softwareMode && !single)
        rasterizeColoredTriangles(swFrame, dpr, root->spineVerts);

    // -------------------- 3. PBR CYLINDRICAL PAGE-CURL MESHES --------------------
    // Draw from newest (back) to oldest (front) into persistent GPU node pool!
    int slotIdx = 0;
    for (int ci = m_curls.size() - 1; ci >= 0 && slotIdx < kMaxCurls; --ci) {
        const ActiveCurl &c = m_curls[ci];
        const QPointF V = c.fingerLocal - c.grabLocal;
        const qreal dist = std::hypot(V.x(), V.y());
        if (dist < 1.0)
            continue;

        const QPointF N(V.x() / dist, V.y() / dist); // Unit curl direction vector
        const QPointF T(-N.y(), N.x());              // Tangent along the fold line

        const qreal bell = std::sin(qBound(0.0, c.progress, 1.0) * kPi);
        qreal R = qMax(1.8, m.leafW * (0.040 + 0.096 * bell));
        qreal piR = kPi * R;

        QPointF M = c.grabLocal + N * (0.5 * (dist + piR * qMin(1.0, dist / qMax(1.0, piR))));

        // Guarantee bound spine edge never detaches from the spine hinge.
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

        const CachedPage *frontCP = findCached(c.frontPage, frontSpine);
        const CachedPage *backCP = findCached(c.backPage, backSpine);
        if (!frontCP || !backCP)
            continue;
        QSGTexture *frontTex = softwareMode ? nullptr
            : root->textureFor(win, cacheKey(c.frontPage, frontSpine), frontCP->image, frontCP->revision, curFrame);
        QSGTexture *backTex = softwareMode ? nullptr
            : root->textureFor(win, cacheKey(c.backPage, backSpine), backCP->image, backCP->revision, curFrame);
        if (!softwareMode && (!frontTex || !backTex))
            continue;

        const qreal leafOriginX = (!c.single && c.dir < 0) ? m.leafW : 0.0;
        const QPointF bookOrig = m.innerRect.topLeft();
        const QPointF bookCenter(m.innerRect.width() * 0.5, m.innerRect.height() * 0.5);

        // ---- 3a. 7-stop Contact-Hardening Umbra + Gaussian Penumbra Under-Page Shadow ----
        auto &underShadow = root->underShadowVerts;
        underShadow.clear();
        {
            const qreal halfLen = std::hypot(m.innerRect.width(), m.innerRect.height());
            const QPointF pA = M - T * halfLen;
            const QPointF pB = M + T * halfLen;

            // Tight dark umbra tucked right under the outer roll silhouette (s ≈ R),
            // transitioning smoothly through a wide soft penumbra out to 2.75R!
            const float peakAlpha = float((pal.dark ? 0.68 : 0.40) * qBound(0.22, bell * 1.30, 1.0));
            const qreal stops[7] = {
                R * 0.45, R * 0.88, R * 1.02, R * 1.24, R * 1.62, R * 2.15, R * 2.75
            };
            const float alphas[7] = {
                peakAlpha * 0.55f, peakAlpha * 0.96f, peakAlpha,
                peakAlpha * 0.56f, peakAlpha * 0.24f, peakAlpha * 0.07f, 0.0f
            };

            for (int si = 0; si < 6; ++si) {
                const QPointF q00 = bookOrig + pA - N * stops[si];
                const QPointF q10 = bookOrig + pA - N * stops[si + 1];
                const QPointF q01 = bookOrig + pB - N * stops[si];
                const QPointF q11 = bookOrig + pB - N * stops[si + 1];
                appendColoredQuad(underShadow, q00, q10, q01, q11,
                                  shR, shG, shB, alphas[si],
                                  shR, shG, shB, alphas[si + 1],
                                  shR, shG, shB, alphas[si],
                                  shR, shG, shB, alphas[si + 1]);
            }
        }

        // ---- 3b. Evaluate 60x18 PBR Cylindrical Page-Curl Mesh (reusing scratch memory!) ----
        constexpr int NX = 60;
        constexpr int NY = 18;
        auto &grid = root->grid;
        grid.resize((NX + 1) * (NY + 1));

        // Overhead reading lamp direction in curl-frame (s-axis, z-axis):
        // slightly angled along -N so the outer rolling crest catches luminous satin paper sheen!
        constexpr qreal Lx = -0.34;
        constexpr qreal Lz = 0.94;
        // Blinn-Phong half-vector H = normalize(L + V) with V = (0, 1).
        const qreal hxRaw = Lx;
        const qreal hzRaw = Lz + 1.0;
        const qreal hInv = 1.0 / std::hypot(hxRaw, hzRaw);
        const qreal Hx = hxRaw * hInv;
        const qreal Hz = hzRaw * hInv;

        for (int iy = 0; iy <= NY; ++iy) {
            const qreal v = qreal(iy) / NY;
            for (int ix = 0; ix <= NX; ++ix) {
                const qreal u = qreal(ix) / NX;
                const QPointF P(leafOriginX + u * m.leafW, v * m.leafH);
                const qreal s = QPointF::dotProduct(M - P, N);

                GridPt &gp = grid[iy * (NX + 1) + ix];
                gp.u = float(u);
                gp.v = float(v);
                gp.s = s;

                QPointF Q = P;
                qreal zLift = 0.0;
                if (s <= 0.0) {
                    Q = P;
                    gp.isBack = false;
                    // Subtle ambient occlusion feathering just before the page begins to curl.
                    const qreal preAo = std::exp(s / qMax(1.0, R * 0.45));
                    gp.shadeR = shR; gp.shadeG = shG; gp.shadeB = shB;
                    gp.shadeAlpha = float(0.055 * preAo * bell);
                } else if (s <= piR) {
                    const qreal ang = s / R;
                    const QPointF P0 = P + N * s;
                    Q = P0 - N * (R * std::sin(ang));
                    zLift = R * (1.0 - std::cos(ang));

                    if (ang <= kPi * 0.5) {
                        gp.isBack = false;
                        // Front surface normal tilts away from viewer as paper curves up into roll.
                        const qreal nx = -std::sin(ang);
                        const qreal nz = std::cos(ang);
                        const qreal ndotl = qMax(0.0, nx * Lx + nz * Lz);
                        const qreal shade = (1.0 - ndotl) * 0.24 + 0.06 * std::sin(ang * 2.0);
                        gp.shadeR = shR; gp.shadeG = shG; gp.shadeB = shB;
                        gp.shadeAlpha = float(shade * bell);
                    } else {
                        gp.isBack = true;
                        // Back surface normal sweeps from grazing (-1, 0) at ang=pi/2 up to (0, 1) at ang=pi!
                        const qreal nx = -std::sin(ang);
                        const qreal nz = -std::cos(ang);
                        const qreal ndotl = qMax(0.0, nx * Lx + nz * Lz);
                        const qreal ndoth = qMax(0.0, nx * Hx + nz * Hz);

                        // Microfacet satin cellulose sheen + Fresnel grazing rim reflection!
                        const qreal spec = std::pow(ndoth, 11.0);
                        const qreal fresnel = std::pow(1.0 - qBound(0.0, nz, 1.0), 2.6) * std::sin(ang);
                        const qreal highlight = spec * (pal.dark ? 0.14 : 0.34) + fresnel * (pal.dark ? 0.07 : 0.14);

                        // Crease Ambient Occlusion (tight fold edges block ambient light).
                        const qreal lipAo = std::exp(-std::pow((ang - kPi * 0.50) / 0.11, 2.0)) * 0.30;
                        const qreal exitAo = std::exp(-std::pow((ang - kPi) / 0.26, 2.0)) * 0.22;
                        const qreal diffDark = (1.0 - ndotl) * 0.16;
                        const qreal totalDark = lipAo + exitAo + diffDark;

                        if (highlight > totalDark * 0.92) {
                            gp.shadeR = hiR; gp.shadeG = hiG; gp.shadeB = hiB;
                            gp.shadeAlpha = float(qMin(0.42, (highlight - totalDark * 0.45)) * bell);
                        } else {
                            gp.shadeR = shR; gp.shadeG = shG; gp.shadeB = shB;
                            gp.shadeAlpha = float(qMin(0.45, totalDark - highlight * 0.35) * bell);
                        }
                    }
                } else {
                    const QPointF P0 = P + N * s;
                    Q = P0 + N * (s - piR);
                    const qreal past = s - piR;
                    zLift = 2.0 * R * std::exp(-past / qMax(1.0, m.leafW * 0.30));
                    gp.isBack = true;
                    // Smooth ambient occlusion fading out as the flipped page lays flat.
                    const qreal exitAo = std::exp(-past / qMax(1.0, R * 1.55));
                    gp.shadeR = shR; gp.shadeG = shG; gp.shadeB = shB;
                    gp.shadeAlpha = float(0.19 * exitAo * bell);
                }

                gp.zNorm = qBound(0.0, zLift / qMax(1.0, 2.0 * R), 1.0);
                const QPointF persp = (Q - bookCenter) * (zLift / 3800.0);
                gp.pos = bookOrig + Q + persp;
            }
        }

        auto &frontVerts = root->frontVerts;
        auto &frontShadeVerts = root->frontShadeVerts;
        auto &flapShadowVerts = root->flapShadowVerts;
        auto &backVerts = root->backVerts;
        auto &backShadeVerts = root->backShadeVerts;
        auto &edgeRimVerts = root->edgeRimVerts;

        frontVerts.clear();
        frontShadeVerts.clear();
        flapShadowVerts.clear();
        backVerts.clear();
        backShadeVerts.clear();
        edgeRimVerts.clear();

        // Two-layer umbra + wide penumbra offset vectors along directional light!
        const QPointF penumbraShift = N * (R * 0.44 * bell) + QPointF(0, R * 0.16 * bell);
        const QPointF umbraShift = N * (R * 0.19 * bell) + QPointF(0, R * 0.06 * bell);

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

        const float umbraPeak = float((pal.dark ? 0.30 : 0.18) * bell);
        const float penumbraPeak = float((pal.dark ? 0.18 : 0.105) * bell);

        for (int iy = 0; iy < NY; ++iy) {
            for (int ix = 0; ix < NX; ++ix) {
                const GridPt &a = grid[iy * (NX + 1) + ix];
                const GridPt &b = grid[iy * (NX + 1) + ix + 1];
                const GridPt &cPt = grid[(iy + 1) * (NX + 1) + ix];
                const GridPt &d = grid[(iy + 1) * (NX + 1) + ix + 1];

                const int backCount = int(a.isBack) + int(b.isBack) + int(cPt.isBack) + int(d.isBack);

                if (backCount <= 2) {
                    pushTexQuad(frontVerts, a, b, cPt, d, false);
                    if (a.shadeAlpha > 0.005f || b.shadeAlpha > 0.005f
                        || cPt.shadeAlpha > 0.005f || d.shadeAlpha > 0.005f) {
                        appendColoredQuad(frontShadeVerts, a.pos, b.pos, cPt.pos, d.pos,
                                          a.shadeR, a.shadeG, a.shadeB, a.shadeAlpha,
                                          b.shadeR, b.shadeG, b.shadeB, b.shadeAlpha,
                                          cPt.shadeR, cPt.shadeG, cPt.shadeB, cPt.shadeAlpha,
                                          d.shadeR, d.shadeG, d.shadeB, d.shadeAlpha);
                    }
                }

                if (backCount >= 2) {
                    // Wide soft penumbra layer (grows softer & offset further as page rises higher).
                    const float pa = penumbraPeak * float(std::sqrt(a.zNorm));
                    const float pb = penumbraPeak * float(std::sqrt(b.zNorm));
                    const float pc = penumbraPeak * float(std::sqrt(cPt.zNorm));
                    const float pd = penumbraPeak * float(std::sqrt(d.zNorm));
                    if (pa > 0.006f || pb > 0.006f || pc > 0.006f || pd > 0.006f) {
                        appendColoredQuad(flapShadowVerts,
                                          a.pos + penumbraShift * a.zNorm,
                                          b.pos + penumbraShift * b.zNorm,
                                          cPt.pos + penumbraShift * cPt.zNorm,
                                          d.pos + penumbraShift * d.zNorm,
                                          shR, shG, shB, pa, shR, shG, shB, pb,
                                          shR, shG, shB, pc, shR, shG, shB, pd);
                    }
                    // Tighter warm contact-hardening umbra core beneath the curled flap.
                    const float ua = umbraPeak * float(a.zNorm);
                    const float ub = umbraPeak * float(b.zNorm);
                    const float uc = umbraPeak * float(cPt.zNorm);
                    const float ud = umbraPeak * float(d.zNorm);
                    if (ua > 0.006f || ub > 0.006f || uc > 0.006f || ud > 0.006f) {
                        appendColoredQuad(flapShadowVerts,
                                          a.pos + umbraShift * a.zNorm,
                                          b.pos + umbraShift * b.zNorm,
                                          cPt.pos + umbraShift * cPt.zNorm,
                                          d.pos + umbraShift * d.zNorm,
                                          shR, shG, shB, ua, shR, shG, shB, ub,
                                          shR, shG, shB, uc, shR, shG, shB, ud);
                    }

                    pushTexQuad(backVerts, a, b, cPt, d, true);
                    if (a.shadeAlpha > 0.005f || b.shadeAlpha > 0.005f
                        || cPt.shadeAlpha > 0.005f || d.shadeAlpha > 0.005f) {
                        appendColoredQuad(backShadeVerts, a.pos, b.pos, cPt.pos, d.pos,
                                          a.shadeR, a.shadeG, a.shadeB, a.shadeAlpha,
                                          b.shadeR, b.shadeG, b.shadeB, b.shadeAlpha,
                                          cPt.shadeR, cPt.shadeG, cPt.shadeB, cPt.shadeAlpha,
                                          d.shadeR, d.shadeG, d.shadeB, d.shadeAlpha);
                    }
                }
            }
        }

        // ---- 3c. Crisp Paper-Thickness Edge Highlight + Soft Subpixel Edge Anti-Aliasing ----
        {
            const auto addFeatheredEdge = [&](const GridPt &p0, const GridPt &p1, const GridPt &inner0, const GridPt &inner1) {
                if (!p0.isBack && !p1.isBack)
                    return;
                QPointF out0 = p0.pos - inner0.pos;
                QPointF out1 = p1.pos - inner1.pos;
                const qreal l0 = std::hypot(out0.x(), out0.y());
                const qreal l1 = std::hypot(out1.x(), out1.y());
                if (l0 < 1e-3 || l1 < 1e-3)
                    return;
                out0 /= l0;
                out1 /= l1;
                // 1.3px paper-edge rim fading cleanly to 0 alpha outward -> zero jaggies even without MSAA!
                const float rimA = float((pal.dark ? 0.22 : 0.42) * bell);
                const QColor ec = pal.dark ? QColor("#363b4d") : QColor("#fffaf0");
                appendColoredQuad(edgeRimVerts,
                                  p0.pos, p1.pos,
                                  p0.pos + out0 * 1.4, p1.pos + out1 * 1.4,
                                  ec.red(), ec.green(), ec.blue(), rimA,
                                  ec.red(), ec.green(), ec.blue(), rimA,
                                  ec.red(), ec.green(), ec.blue(), 0.0f,
                                  ec.red(), ec.green(), ec.blue(), 0.0f);
            };

            // Outer vertical edge of the curled sheet (ix=0 for dir>0, ix=NX for dir<0).
            const int outerIx = (c.dir > 0) ? 0 : NX;
            const int innerIx = (c.dir > 0) ? 1 : (NX - 1);
            for (int iy = 0; iy < NY; ++iy) {
                addFeatheredEdge(grid[iy * (NX + 1) + outerIx], grid[(iy + 1) * (NX + 1) + outerIx],
                                 grid[iy * (NX + 1) + innerIx], grid[(iy + 1) * (NX + 1) + innerIx]);
            }
            // Top & bottom curled borders.
            for (int ix = 0; ix < NX; ++ix) {
                addFeatheredEdge(grid[0 * (NX + 1) + ix], grid[0 * (NX + 1) + ix + 1],
                                 grid[1 * (NX + 1) + ix], grid[1 * (NX + 1) + ix + 1]);
                addFeatheredEdge(grid[NY * (NX + 1) + ix], grid[NY * (NX + 1) + ix + 1],
                                 grid[(NY - 1) * (NX + 1) + ix], grid[(NY - 1) * (NX + 1) + ix + 1]);
            }
        }

        if (softwareMode) {
            rasterizeColoredTriangles(swFrame, dpr, underShadow, m.innerRect);
            rasterizeTexturedTriangles(swFrame, dpr, frontVerts, frontCP->image);
            rasterizeColoredTriangles(swFrame, dpr, frontShadeVerts);
            rasterizeColoredTriangles(swFrame, dpr, flapShadowVerts, m.innerRect);
            rasterizeTexturedTriangles(swFrame, dpr, backVerts, backCP->image);
            rasterizeColoredTriangles(swFrame, dpr, backShadeVerts);
            rasterizeColoredTriangles(swFrame, dpr, edgeRimVerts);
        } else {
            BookSceneNode::CurlSlot &slot = root->curlSlots[slotIdx];
            slot.underShadowClip->setClipRect(m.innerRect);
            updateColoredNode(slot.underShadowNode, underShadow);
            updateTexturedNode(slot.frontNode, frontVerts, frontTex, fallbackTex);
            updateColoredNode(slot.frontShadeNode, frontShadeVerts);
            slot.flapShadowClip->setClipRect(m.innerRect);
            updateColoredNode(slot.flapShadowNode, flapShadowVerts);
            updateTexturedNode(slot.backNode, backVerts, backTex, fallbackTex);
            updateColoredNode(slot.backShadeNode, backShadeVerts);
            updateColoredNode(slot.edgeRimNode, edgeRimVerts);
        }
        ++slotIdx;
    }

    // Clear unused persistent GPU curl slots cleanly with zero deletions,
    // then safely GC any textures unreferenced for > 2 full frames!
    if (!softwareMode) {
        for (int i = slotIdx; i < kMaxCurls; ++i) {
            BookSceneNode::CurlSlot &slot = root->curlSlots[i];
            updateColoredNode(slot.underShadowNode, {});
            updateTexturedNode(slot.frontNode, {}, nullptr, fallbackTex);
            updateColoredNode(slot.frontShadeNode, {});
            updateColoredNode(slot.flapShadowNode, {});
            updateTexturedNode(slot.backNode, {}, nullptr, fallbackTex);
            updateColoredNode(slot.backShadeNode, {});
            updateColoredNode(slot.edgeRimNode, {});
        }
        root->gcUnusedTextures(curFrame);
    } else {
        if (QSGTexture *frameTex = root->replaceSoftwareTexture(win, swFrame)) {
            root->swOutputNode->setTexture(frameTex);
            root->swOutputNode->setRect(QRectF(0, 0, w, h));
        }
    }

    return root;
}
