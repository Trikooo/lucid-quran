#include "bookcurlitem.h"

#include <QClipboard>
#include <QCursor>
#include <QFile>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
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
#include <QTextStream>
#include <QThread>
#include <rhi/qrhi.h>
#include <algorithm>
#include <cmath>

#include "backend.h"
#include "pagecurlmaterial.h"
#include "theme.h"

namespace {

constexpr qreal kPi = 3.14159265358979323846;
constexpr int kMaxCurls = 5;
constexpr int kMaxCurlNodes = kMaxCurls * 2; // 2-pass physical 3D ordering for multi-sheet wind gusts!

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
    mat->uniforms = u;
    node->markDirty(QSGNode::DirtyMaterial);

    QSGGeometry *geom = node->geometry();
    if (!active || !frontTex || !backTex || localSubRect.width() < 1.0 || localSubRect.height() < 1.0) {
        if (geom->vertexCount() != 0) {
            geom->setVertexCount(0);
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return;
    }

    if (geom->vertexCount() < 6)
        geom->allocate(6);
    else if (geom->vertexCount() != 6)
        geom->setVertexCount(6);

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
    PooledPageTexture(QSize pixelSize, std::atomic<int> *commitCounter)
        : m_size(pixelSize), m_commitCounter(commitCounter) {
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
            if (m_commitCounter)
                m_commitCounter->fetch_add(1, std::memory_order_relaxed);
        }
    }

private:
    QRhiTexture *m_rhiTex = nullptr;
    QSize m_size;
    QImage m_pendingImage;
    bool m_dirty = false;
    std::atomic<int> *m_commitCounter = nullptr;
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

        // One single 2-triangle GPU fragment-shader quad per curl pass (up to 6 simultaneous 2-pass wind sheets!).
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
        frameNode = spineNode = baseLeftNode = baseRightNode = nullptr;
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
                           std::atomic<int> *createdCounter,
                           std::atomic<int> *recycledCounter,
                           std::atomic<int> *commitCounter,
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
                if (recycledCounter)
                    recycledCounter->fetch_add(1, std::memory_order_relaxed);
                break;
            }
        }
        if (!tex) {
            tex = new PooledPageTexture(pxSz, commitCounter);
            if (createdCounter)
                createdCounter->fetch_add(1, std::memory_order_relaxed);
        }

        const QImage rgba = (img.format() == QImage::Format_RGBA8888_Premultiplied)
            ? img : img.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        tex->scheduleUpload(rgba);
        if (outUploaded)
            *outUploaded = true;
        textures.insert(key, {tex, rev, curFrame});
        return tex;
    }

    void gcUnusedTextures(quint64 curFrame, std::atomic<int> *deletedCounter) {
        // Move textures unused for >2 frames into freePool for zero-allocation in-place reuse.
        auto recycleOrDelete = [&](PooledPageTexture *pt) {
            if (!pt)
                return;
            if (freePool.size() < 24) {
                freePool.append(pt);
            } else {
                delete pt;
                if (deletedCounter)
                    deletedCounter->fetch_add(1, std::memory_order_relaxed);
            }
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
    quint64 frameCounter = 0;

    bool gpuTreeBuilt = false;
    bool swTreeBuilt = false;

    QSGGeometryNode *frameNode = nullptr;
    QSGGeometryNode *baseLeftNode = nullptr;
    QSGGeometryNode *baseRightNode = nullptr;
    QSGGeometryNode *spineNode = nullptr;
    QSGGeometryNode *curlNodes[kMaxCurlNodes] = {};
    QSGSimpleTextureNode *swOutputNode = nullptr;

    QVector<QSGGeometry::ColoredPoint2D> frameVerts;
    QVector<QSGGeometry::ColoredPoint2D> spineVerts;
    QVector<QSGGeometry::TexturedPoint2D> flatVerts;
};

} // namespace

BookCurlItem::BookCurlItem(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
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
    if (m_beforeRenderConn)
        disconnect(m_beforeRenderConn);
    if (m_afterRenderConn)
        disconnect(m_afterRenderConn);
}

void BookCurlItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        if (m_vsyncConn)
            disconnect(m_vsyncConn);
        if (m_perfSwapConn)
            disconnect(m_perfSwapConn);
        if (m_beforeRenderConn)
            disconnect(m_beforeRenderConn);
        if (m_afterRenderConn)
            disconnect(m_afterRenderConn);
        if (value.window) {
            m_perfSwapConn = connect(value.window, &QQuickWindow::frameSwapped,
                                     this, [this]() {
                const qint64 nowNs = m_frameClock.nsecsElapsed();
                m_rawSwapEmitNs.store(nowNs, std::memory_order_release);
                const qint64 endNs = m_renderEndNs.load(std::memory_order_relaxed);
                if (endNs > 0 && nowNs >= endNs)
                    m_lastSwapWaitUs.store(int((nowNs - endNs) / 1000), std::memory_order_release);
                QMetaObject::invokeMethod(this, &BookCurlItem::onFrameSwapped, Qt::QueuedConnection);
            }, Qt::DirectConnection);
            m_beforeRenderConn = connect(value.window, &QQuickWindow::beforeRendering,
                                         this, [this]() {
                m_renderStartNs.store(m_frameClock.nsecsElapsed(), std::memory_order_relaxed);
            }, Qt::DirectConnection);
            m_afterRenderConn = connect(value.window, &QQuickWindow::afterRendering,
                                        this, [this]() {
                const qint64 nowNs = m_frameClock.nsecsElapsed();
                m_renderEndNs.store(nowNs, std::memory_order_relaxed);
                const qint64 t0 = m_renderStartNs.load(std::memory_order_relaxed);
                if (t0 > 0 && nowNs >= t0)
                    m_lastGpuSubmitUs.store(int((nowNs - t0) / 1000), std::memory_order_release);
            }, Qt::DirectConnection);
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
    const bool curFlipping = flipping();

    // Measure exact render-thread frameSwapped -> GUI-thread wakeup latency!
    const qint64 emitNs = m_rawSwapEmitNs.load(std::memory_order_acquire);
    const float swapToGuiMs = (emitNs > 0 && nowNs >= emitNs)
        ? float(nowNs - emitNs) / 1e6f : 0.0f;

    // Drain lock-free render-thread SG, GPU submit, and swap/VSync wait samples.
    const int gpuUs = m_lastGpuSubmitUs.exchange(-1, std::memory_order_acquire);
    const float gpuSubmitMs = (gpuUs >= 0) ? (float(gpuUs) / 1000.0f) : 0.0f;
    const int swapWaitUs = m_lastSwapWaitUs.exchange(-1, std::memory_order_acquire);
    const float swapWaitMs = (swapWaitUs >= 0) ? (float(swapWaitUs) / 1000.0f) : 0.0f;
    if (m_bench.active && curFlipping) {
        if (gpuUs >= 0)
            m_bench.gpuRenderDts.append(gpuSubmitMs);
        if (swapWaitUs >= 0)
            m_bench.swapWaitDts.append(swapWaitMs);
        m_bench.swapToGuiDts.append(swapToGuiMs);
    }

    const quint64 packed = m_lastSgPacked.exchange(0, std::memory_order_acquire);
    int frameUploads = 0;
    float sgMs = 0.0f;
    if (m_bench.active && (packed & (quint64(1) << 63))) {
        sgMs = float(packed & 0xFFFFFFu) / 1000.0f;
        const int demandUp = int((packed >> 24) & 0xFFu);
        const int preUp = int((packed >> 32) & 0xFFu);
        const int gpuTex = int((packed >> 40) & 0xFFFu);
        frameUploads = demandUp + preUp;
        m_bench.demandGpuUploads += demandUp;
        m_bench.preGpuUploads += preUp;
        if (gpuTex > m_bench.peakGpuTextures)
            m_bench.peakGpuTextures = gpuTex;
        if (demandUp > 0 || preUp > 0)
            m_bench.sgUploadDts.append(sgMs);
        else
            m_bench.sgCleanDts.append(sgMs);
    }

    if (m_lastSwapNs > 0) {
        const double dtMs = double(nowNs - m_lastSwapNs) / 1e6;
        if (dtMs > 0.5 && dtMs < 250.0) {
            m_perfDtSumMs += dtMs;
            m_perfFramesInWin++;
        }
        // Only record continuous animation frames (BOTH previous & current swap were actively
        // flipping) so OS key-repeat initial delay / intentional idle pauses are NEVER miscounted!
        if (m_bench.active && m_wasFlippingOnPrevSwap && curFlipping && dtMs > 0.5 && dtMs < 500.0) {
            m_bench.frameDts.append(float(dtMs));
            if (m_curls.size() > m_bench.peakAirborneSheets)
                m_bench.peakAirborneSheets = m_curls.size();
            if (m_cache.size() > m_bench.peakCpuCachePages)
                m_bench.peakCpuCachePages = m_cache.size();

            const double budgetMs = 1000.0 / double(qMax(30, m_displayHz));
            const bool isSlow = (dtMs > budgetMs * 1.15);
            const bool isTop5 = (m_bench.worstFrames.size() < 5 || float(dtMs) > m_bench.worstFrames.last().dtMs);
            if (isSlow || isTop5) {
                BenchFrameEvent ev;
                ev.tSec = float(nowNs - m_bench.startWallNs) / 1e9f;
                ev.dtMs = float(dtMs);
                ev.swapToGuiMs = swapToGuiMs;
                ev.guiMs = m_bench.lastGuiTickMs;
                ev.sgMs = sgMs;
                ev.gpuSubmitMs = gpuSubmitMs;
                ev.swapWaitMs = swapWaitMs;
                ev.page = m_backend ? m_backend->page() : 0;
                ev.sheets = int(m_curls.size());
                ev.uploads = frameUploads;
                ev.inFlight = int(m_inFlightKeys.size());
                ev.pendingQ = int(m_pendingLaunches.size());

                if (isSlow && m_bench.slowFrames.size() < 80)
                    m_bench.slowFrames.append(ev);
                if (isTop5) {
                    m_bench.worstFrames.append(ev);
                    std::sort(m_bench.worstFrames.begin(), m_bench.worstFrames.end(),
                              [](const BenchFrameEvent &a, const BenchFrameEvent &b) { return a.dtMs > b.dtMs; });
                    if (m_bench.worstFrames.size() > 5)
                        m_bench.worstFrames.resize(5);
                }
            }
        }
    }
    m_wasFlippingOnPrevSwap = curFlipping;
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
    // Telemetry-only callback: animation stepping is now driven natively inside
    // QSGThreadedRenderLoop::polishAndSync() via QML FrameAnimation (zero post-swap round-trip!).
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
        connect(m_backend, &Backend::selectionChanged, this, &BookCurlItem::onBackendStateChanged);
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

    m.coverRimX = 6.0;
    m.coverRimY = 5.0;

    if (single) {
        m.leftStackW = 5.0 + 11.0 * (1.0 - progress);
        m.rightStackW = 4.0 + 11.0 * progress;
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
        m_cache.remove(oldestKey);
        if (m_bench.active)
            m_bench.cacheEvictions++;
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
    const qint64 t0Ns = m_frameClock.nsecsElapsed();
    entry.image = MushafRenderer::renderPage(
        data, m_cachedLeafSize, m_cachedDpr, m_fontFamily, spineSide, currentPalette(),
        m_backend ? m_backend->selectedKey() : QString(),
        m_backend ? m_backend->bookmarkKeys() : QStringList(),
        needHitBoxes ? &entry.hitBoxes : nullptr);
    const double rMs = double(m_frameClock.nsecsElapsed() - t0Ns) / 1e6;
    if (rMs > m_perfPeakRenderMs)
        m_perfPeakRenderMs = rMs;
    if (m_bench.active) {
        m_bench.guiSyncRenders++;
        if (float(rMs) > m_bench.maxGuiSyncRenderMs)
            m_bench.maxGuiSyncRenderMs = float(rMs);
    }
    entry.revision = ++m_revisionCounter;
    entry.lastUsed = ++m_cacheTick;
    entry.hitBoxesReady = needHitBoxes;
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
    if (m_bench.active)
        m_bench.workerDispatched++;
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
    QPointer<BookCurlItem> self(this);

    m_renderPool.start([self, pageNum, key, gen, priority, data, logicalSize, renderDpr, fontFamily,
                        spineSide, pal, selectedKey, bookmarkKeys]() {
        auto dropAndRelease = [&](bool skippedByWin) {
            QMetaObject::invokeMethod(self, [self, key, gen, skippedByWin]() {
                if (self && gen == self->m_cacheGen.load()) {
                    self->m_inFlightKeys.remove(key);
                    if (skippedByWin && self->m_bench.active)
                        self->m_bench.workerSkippedWindow++;
                }
            }, Qt::QueuedConnection);
        };
        if (!self || self->m_cacheGen.load() != gen)
            return;
        // Instantly skip obsolete pages the user has already blown past during a fast gust!
        if (priority < 18 && pageNum >= 1) {
            const int lo = self->m_windowMinPage.load(std::memory_order_relaxed);
            const int hi = self->m_windowMaxPage.load(std::memory_order_relaxed);
            if (pageNum < lo || pageNum > hi) {
                dropAndRelease(true);
                return;
            }
        }
        // Renders at 100% FULL HiDPI resolution + RGBA8888_Premultiplied completely OFF the GUI thread!
        QElapsedTimer wt;
        wt.start();
        QImage img = MushafRenderer::renderPage(
            data, logicalSize, renderDpr, fontFamily, spineSide, pal,
            selectedKey, bookmarkKeys, nullptr);
        const float workerMs = float(wt.nsecsElapsed()) / 1e6f;
        if (!self || self->m_cacheGen.load() != gen)
            return;
        QMetaObject::invokeMethod(self, [self, key, gen, workerMs, img = std::move(img)]() mutable {
            if (self)
                self->onAsyncPageReady(key, gen, workerMs, std::move(img));
        }, Qt::QueuedConnection);
    }, priority);
}

void BookCurlItem::onAsyncPageReady(int key, quint64 gen, float workerMs, QImage image) {
    m_inFlightKeys.remove(key);
    if (gen != m_cacheGen.load() || image.isNull())
        return;

    if (m_bench.active)
        m_bench.workerDts.append(workerMs);

    if (!m_cache.contains(key)) {
        CachedPage entry;
        entry.image = std::move(image);
        entry.revision = ++m_revisionCounter;
        entry.lastUsed = ++m_cacheTick;
        entry.hitBoxesReady = false;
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
        const int bP = (dir > 0) ? toPage : fromPage;
        return m_cache.contains(cacheKey(fP, QStringLiteral("right")))
            && m_cache.contains(cacheKey(bP, QStringLiteral("right")));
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
        const int bP = (dir > 0) ? toPage : fromPage;
        requestPageAsync(fP, QStringLiteral("right"), priority);
        requestPageAsync(bP, QStringLiteral("right"), priority);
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
        // Lean wind lookahead: ONLY render m_pendingLaunches[0] (the next guaranteed sheet)
        // plus 1 spread ahead — keeps 100% cache hits with ~40% less background CPU load!
        if (!m_pendingLaunches.isEmpty()) {
            const PendingTurn &pt = m_pendingLaunches.first();
            requestTurnPagesAsync(pt.fromPage, pt.toPage, pt.dir, 18);
        }
        const int step = single ? windDir : (windDir * 2);
        const int s = base + step;
        queuePage(s, 8);
        if (!single)
            queuePage(s + 1, 8);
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

    // STRICT pre-upload discipline: ONLY pre-upload m_pendingLaunches[0] (the single next
    // sheet guaranteed to launch — NEVER trailing coalesced slots whose toPage mutates!).
    if (!m_pendingLaunches.isEmpty()) {
        const PendingTurn &next = m_pendingLaunches.first();
        const int s = single ? next.toPage : m_backend->spreadStartFor(next.toPage);
        addIfCached(s);
        if (!single)
            addIfCached(s + 1);
    } else if (m_curls.isEmpty()) {
        // When completely resting, pre-upload the single immediate next spread.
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
            needPage(m_displayPage, QStringLiteral("right"));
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
        needPage(top.underPage, QStringLiteral("right"));
    } else {
        const int baseLeftPage = (top.dir > 0) ? top.underPage : bottom.oppositePage;
        const int baseRightPage = (top.dir > 0) ? bottom.oppositePage : top.underPage;
        needPage(baseLeftPage, QStringLiteral("right"));
        needPage(baseRightPage, QStringLiteral("left"));
    }
    for (const ActiveCurl &c : m_curls) {
        const QString frontSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QStringLiteral("right")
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
    if (m_bench.active)
        cancelBenchSession();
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
    const qint64 t0 = m_frameClock.nsecsElapsed();
    advanceAnimations();
    prepareVisiblePages(false);
    update();
    if (m_bench.active) {
        const float guiMs = float(m_frameClock.nsecsElapsed() - t0) / 1e6f;
        m_bench.lastGuiTickMs = guiMs;
        m_bench.guiTickDts.append(guiMs);
    }
}

void BookCurlItem::startBenchSession(int dir, int startPage) {
    m_bench = BenchSession{};
    m_bench.active = true;
    m_bench.dir = dir;
    m_bench.startPage = startPage;
    m_bench.minPageSeen = startPage;
    m_bench.maxPageSeen = startPage;
    m_bench.startWallNs = m_frameClock.nsecsElapsed();
    m_bench.frameDts.reserve(8192);
    m_bench.swapToGuiDts.reserve(8192);
    m_bench.guiTickDts.reserve(8192);
    m_bench.sgUploadDts.reserve(1024);
    m_bench.sgCleanDts.reserve(8192);
    m_bench.gpuRenderDts.reserve(8192);
    m_bench.swapWaitDts.reserve(8192);
    m_bench.workerDts.reserve(1024);
    m_bench.slowFrames.reserve(80);
    m_bench.poolCreatedStart = m_poolCreatedCount.load(std::memory_order_relaxed);
    m_bench.poolRecycledStart = m_poolRecycledCount.load(std::memory_order_relaxed);
    m_bench.poolDeletedStart = m_poolDeletedCount.load(std::memory_order_relaxed);
    m_bench.poolCommitsStart = m_poolCommitCount.load(std::memory_order_relaxed);
    m_benchReportVisible = false;
    emit benchChanged();
}

void BookCurlItem::cancelBenchSession() {
    if (!m_bench.active)
        return;
    m_bench.active = false;
    emit benchChanged();
}

void BookCurlItem::dismissBenchReport() {
    if (!m_benchReportVisible)
        return;
    m_benchReportVisible = false;
    emit benchChanged();
}

bool BookCurlItem::copyBenchReport() const {
    const QString txt = m_benchReport.value(QStringLiteral("plainText")).toString();
    if (txt.isEmpty())
        return false;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(txt);
        return true;
    }
    return false;
}

void BookCurlItem::finalizeBenchSession() {
    if (!m_bench.active)
        return;
    m_bench.active = false;

    const int n = m_bench.frameDts.size();
    if (n < 5) {
        emit benchChanged();
        return;
    }

    auto statsOf = [](const QVector<float> &v, double &avg, double &p99, double &maxV) {
        if (v.isEmpty()) {
            avg = p99 = maxV = 0.0;
            return;
        }
        QVector<float> s = v;
        std::sort(s.begin(), s.end(), std::greater<float>());
        double sum = 0.0;
        for (float x : s)
            sum += double(x);
        avg = sum / double(s.size());
        maxV = double(s.first());
        const int idx99 = qBound(0, int(std::ceil(s.size() * 0.01)) - 1, s.size() - 1);
        p99 = double(s[idx99]);
    };

    QVector<float> sorted = m_bench.frameDts;
    std::sort(sorted.begin(), sorted.end(), std::greater<float>()); // worst (slowest) first

    double totalAnimMs = 0.0;
    const double budgetMs = 1000.0 / double(qMax(30, m_displayHz));
    int dropsVsync = 0;
    int drops33 = 0;
    int drops50 = 0;
    for (float dt : sorted) {
        totalAnimMs += double(dt);
        if (dt > budgetMs * 1.15) ++dropsVsync;
        if (dt > 33.33) ++drops33;
        if (dt > 50.0) ++drops50;
    }

    const double avgDt = totalAnimMs / double(n);
    const double avgFps = 1000.0 / qMax(0.1, avgDt);
    const double p50Dt = double(sorted[n / 2]);
    const double medianFps = 1000.0 / qMax(0.1, p50Dt);

    // Industry-standard 1% low & 0.1% low FPS = 1000 / mean(slowest 1% or 0.1% of frames).
    const int n1 = qMax(1, int(std::ceil(n * 0.01)));
    double sum1 = 0.0;
    for (int i = 0; i < n1; ++i)
        sum1 += double(sorted[i]);
    const double low1Dt = sum1 / double(n1);
    const double low1Fps = 1000.0 / qMax(0.1, low1Dt);
    const double p99Ms = double(sorted[qMin(n - 1, n1 - 1)]);

    const int n01 = qMax(1, int(std::ceil(n * 0.001)));
    double sum01 = 0.0;
    for (int i = 0; i < n01; ++i)
        sum01 += double(sorted[i]);
    const double low01Dt = sum01 / double(n01);
    const double low01Fps = 1000.0 / qMax(0.1, low01Dt);
    const double p999Ms = double(sorted[qMin(n - 1, n01 - 1)]);
    const double maxFrameMs = double(sorted.first());

    double guiAvg = 0, guiP99 = 0, guiMax = 0;
    statsOf(m_bench.guiTickDts, guiAvg, guiP99, guiMax);

    double sgUpAvg = 0, sgUpP99 = 0, sgUpMax = 0;
    statsOf(m_bench.sgUploadDts, sgUpAvg, sgUpP99, sgUpMax);

    double sgCleanAvg = 0, sgCleanP99 = 0, sgCleanMax = 0;
    statsOf(m_bench.sgCleanDts, sgCleanAvg, sgCleanP99, sgCleanMax);

    double gpuAvg = 0, gpuP99 = 0, gpuMax = 0;
    statsOf(m_bench.gpuRenderDts, gpuAvg, gpuP99, gpuMax);

    double swapWaitAvg = 0, swapWaitP99 = 0, swapWaitMax = 0;
    statsOf(m_bench.swapWaitDts, swapWaitAvg, swapWaitP99, swapWaitMax);

    double swapToGuiAvg = 0, swapToGuiP99 = 0, swapToGuiMax = 0;
    statsOf(m_bench.swapToGuiDts, swapToGuiAvg, swapToGuiP99, swapToGuiMax);

    double wrkAvg = 0, wrkP99 = 0, wrkMax = 0;
    statsOf(m_bench.workerDts, wrkAvg, wrkP99, wrkMax);

    int hUnder17 = 0, h17_19 = 0, h19_25 = 0, h25_33 = 0, h33_50 = 0, hOver50 = 0;
    for (float dt : sorted) {
        if (dt < 17.0f) ++hUnder17;
        else if (dt < 19.2f) ++h17_19;
        else if (dt < 25.0f) ++h19_25;
        else if (dt < 33.33f) ++h25_33;
        else if (dt <= 50.0f) ++h33_50;
        else ++hOver50;
    }

    const int poolCreated = m_poolCreatedCount.load(std::memory_order_relaxed) - m_bench.poolCreatedStart;
    const int poolRecycled = m_poolRecycledCount.load(std::memory_order_relaxed) - m_bench.poolRecycledStart;
    const int poolDeleted = m_poolDeletedCount.load(std::memory_order_relaxed) - m_bench.poolDeletedStart;
    const int poolCommits = m_poolCommitCount.load(std::memory_order_relaxed) - m_bench.poolCommitsStart;

    const double wallSec = qMax(0.01, double(m_frameClock.nsecsElapsed() - m_bench.startWallNs) / 1e9);
    const int pagesCovered = qMax(1, m_bench.maxPageSeen - m_bench.minPageSeen + 1);
    const double pagesPerSec = double(pagesCovered) / wallSec;
    const double winDpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QString resStr = QString("%1×%2 @ %3× (leaf %4×%5 @ %6×)")
        .arg(qRound(width() * winDpr))
        .arg(qRound(height() * winDpr))
        .arg(QString::number(winDpr, 'f', 1))
        .arg(qRound(m_cachedLeafSize.width() * m_cachedDpr))
        .arg(qRound(m_cachedLeafSize.height() * m_cachedDpr))
        .arg(QString::number(m_cachedDpr, 'f', 1));

    const int totalLaunches = m_bench.cacheHitsOnLaunch + m_bench.cacheMissWaits;
    const double hitRate = (totalLaunches > 0)
        ? (100.0 * double(m_bench.cacheHitsOnLaunch) / double(totalLaunches))
        : 100.0;

    QString plain;
    plain += QString("Full-Mushaf Benchmark (%1 -> %2, %3 pages)\n")
        .arg(m_bench.dir > 0 ? 1 : 604).arg(m_bench.dir > 0 ? 604 : 1).arg(pagesCovered);
    plain += QString("Display: %1 · %2 Hz · %3\n").arg(m_graphicsApi).arg(m_displayHz).arg(resStr);
    plain += QString("Sweep: %1 s wall (%2 pages/s) · %3 frames · %4 turns / %5 sheets (peak %6 airborne)\n")
        .arg(wallSec, 0, 'f', 2).arg(pagesPerSec, 0, 'f', 1).arg(n)
        .arg(m_bench.turnRequests).arg(m_bench.sheetsLaunched).arg(m_bench.peakAirborneSheets);
    plain += QString("FPS: Avg %1 | Median %2 | 1% Low %3 | 0.1% Low %4\n")
        .arg(avgFps, 0, 'f', 1).arg(medianFps, 0, 'f', 1).arg(low1Fps, 0, 'f', 1).arg(low01Fps, 0, 'f', 1);
    plain += QString("Frame ms: Avg %1 | P50 %2 | P99 %3 | P99.9 %4 | Max %5\n")
        .arg(avgDt, 0, 'f', 2).arg(p50Dt, 0, 'f', 2).arg(p99Ms, 0, 'f', 2).arg(p999Ms, 0, 'f', 2).arg(maxFrameMs, 0, 'f', 2);
    plain += QString("Drops: >VSync(%1ms)=%2 (%3%) | >33.3ms=%4 | >50ms=%5\n")
        .arg(budgetMs * 1.15, 0, 'f', 1).arg(dropsVsync)
        .arg(100.0 * double(dropsVsync) / double(n), 0, 'f', 1)
        .arg(drops33).arg(drops50);
    plain += QString("Histogram: <17ms=%1 | 17-19.2=%2 | 19.2-25=%3 | 25-33.3=%4 | 33.3-50=%5 | >50=%6\n")
        .arg(hUnder17).arg(h17_19).arg(h19_25).arg(h25_33).arg(h33_50).arg(hOver50);
    plain += QString("Swap->GUI Wake ms: Avg %1 | P99 %2 | Max %3\n")
        .arg(swapToGuiAvg, 0, 'f', 2).arg(swapToGuiP99, 0, 'f', 2).arg(swapToGuiMax, 0, 'f', 2);
    plain += QString("GUI Tick ms: Avg %1 | P99 %2 | Max %3 (sync renders: %4, max %5 ms)\n")
        .arg(guiAvg, 0, 'f', 2).arg(guiP99, 0, 'f', 2).arg(guiMax, 0, 'f', 2)
        .arg(m_bench.guiSyncRenders).arg(m_bench.maxGuiSyncRenderMs, 0, 'f', 1);
    plain += QString("SceneGraph ms (upload=%1): Avg %2 | P99 %3 | Max %4 || (clean=%5): Avg %6 | Max %7\n")
        .arg(m_bench.sgUploadDts.size()).arg(sgUpAvg, 0, 'f', 2).arg(sgUpP99, 0, 'f', 2).arg(sgUpMax, 0, 'f', 2)
        .arg(m_bench.sgCleanDts.size()).arg(sgCleanAvg, 0, 'f', 2).arg(sgCleanMax, 0, 'f', 2);
    plain += QString("GPU Submit ms: Avg %1 | P99 %2 | Max %3 || Swap/VSync Wait ms: Avg %4 | P99 %5 | Max %6\n")
        .arg(gpuAvg, 0, 'f', 2).arg(gpuP99, 0, 'f', 2).arg(gpuMax, 0, 'f', 2)
        .arg(swapWaitAvg, 0, 'f', 2).arg(swapWaitP99, 0, 'f', 2).arg(swapWaitMax, 0, 'f', 2);
    plain += QString("GPU Pool: created=%1 | recycled=%2 | deleted=%3 | commits=%4 | preUp=%5 | demandUp=%6 | peakTex=%7\n")
        .arg(poolCreated).arg(poolRecycled).arg(poolDeleted).arg(poolCommits)
        .arg(m_bench.preGpuUploads).arg(m_bench.demandGpuUploads).arg(m_bench.peakGpuTextures);
    plain += QString("Worker Pool (%1T): dispatched=%2 | completed=%3 | skippedWin=%4 | evict=%5 | avg=%6ms | max=%7ms | hit=%8% (%9 waits)\n")
        .arg(m_renderPool.maxThreadCount()).arg(m_bench.workerDispatched).arg(m_bench.workerDts.size())
        .arg(m_bench.workerSkippedWindow).arg(m_bench.cacheEvictions)
        .arg(wrkAvg, 0, 'f', 1).arg(wrkMax, 0, 'f', 1).arg(hitRate, 0, 'f', 1).arg(m_bench.cacheMissWaits);
    plain += QString("Coalescer: turns=%1 | coalesced=%2 | launched=%3 | peakAirborne=%4 | peakCpuCache=%5\n")
        .arg(m_bench.turnRequests).arg(m_bench.turnsCoalesced).arg(m_bench.sheetsLaunched)
        .arg(m_bench.peakAirborneSheets).arg(m_bench.peakCpuCachePages);
    if (!m_bench.worstFrames.isEmpty()) {
        QStringList parts;
        for (const auto &sp : m_bench.worstFrames) {
            parts << QString("%1ms(wake=%2,gui=%3,sg=%4,sub=%5,swap=%6,p=%7,sh=%8,up=%9,inF=%10)")
                .arg(sp.dtMs, 0, 'f', 1).arg(sp.swapToGuiMs, 0, 'f', 1).arg(sp.guiMs, 0, 'f', 1)
                .arg(sp.sgMs, 0, 'f', 1).arg(sp.gpuSubmitMs, 0, 'f', 1).arg(sp.swapWaitMs, 0, 'f', 1)
                .arg(sp.page).arg(sp.sheets).arg(sp.uploads).arg(sp.inFlight);
        }
        plain += QString("Worst 5 frames:\n  %1\n").arg(parts.join(QStringLiteral("\n  ")));
    }
    plain += QString("Detailed flight log: /tmp/quran_bench_latest.log\n");

    // Dump full algorithm flight-recorder log (all slow frames + summary) to /tmp/quran_bench_latest.log!
    QFile logFile(QStringLiteral("/tmp/quran_bench_latest.log"));
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream out(&logFile);
        out << plain << "\n--- Slow Frames (>VSync, first " << m_bench.slowFrames.size() << ") ---\n";
        out << "tSec, dtMs, wakeMs, guiMs, sgMs, gpuSubmitMs, swapWaitMs, page, sheets, uploads, inFlight, pendingQ\n";
        for (const auto &ev : m_bench.slowFrames) {
            out << QString::number(ev.tSec, 'f', 3) << ", "
                << QString::number(ev.dtMs, 'f', 2) << ", "
                << QString::number(ev.swapToGuiMs, 'f', 2) << ", "
                << QString::number(ev.guiMs, 'f', 2) << ", "
                << QString::number(ev.sgMs, 'f', 2) << ", "
                << QString::number(ev.gpuSubmitMs, 'f', 2) << ", "
                << QString::number(ev.swapWaitMs, 'f', 2) << ", "
                << ev.page << ", " << ev.sheets << ", " << ev.uploads << ", "
                << ev.inFlight << ", " << ev.pendingQ << "\n";
        }
    }

    QVariantMap rep;
    rep.insert(QStringLiteral("direction"), m_bench.dir > 0 ? QStringLiteral("1 → 604") : QStringLiteral("604 → 1"));
    rep.insert(QStringLiteral("pagesCovered"), pagesCovered);
    rep.insert(QStringLiteral("totalFrames"), n);
    rep.insert(QStringLiteral("wallSec"), wallSec);
    rep.insert(QStringLiteral("pagesPerSec"), pagesPerSec);
    rep.insert(QStringLiteral("avgFps"), avgFps);
    rep.insert(QStringLiteral("medianFps"), medianFps);
    rep.insert(QStringLiteral("low1Fps"), low1Fps);
    rep.insert(QStringLiteral("low01Fps"), low01Fps);
    rep.insert(QStringLiteral("avgMs"), avgDt);
    rep.insert(QStringLiteral("p50Ms"), p50Dt);
    rep.insert(QStringLiteral("p99Ms"), p99Ms);
    rep.insert(QStringLiteral("p999Ms"), p999Ms);
    rep.insert(QStringLiteral("maxFrameMs"), maxFrameMs);
    rep.insert(QStringLiteral("dropsVsync"), dropsVsync);
    rep.insert(QStringLiteral("dropsVsyncPct"), 100.0 * double(dropsVsync) / double(n));
    rep.insert(QStringLiteral("drops33"), drops33);
    rep.insert(QStringLiteral("drops50"), drops50);
    rep.insert(QStringLiteral("guiAvgMs"), guiAvg);
    rep.insert(QStringLiteral("guiP99Ms"), guiP99);
    rep.insert(QStringLiteral("guiMaxMs"), guiMax);
    rep.insert(QStringLiteral("guiSyncRenders"), m_bench.guiSyncRenders);
    rep.insert(QStringLiteral("sgUpCount"), m_bench.sgUploadDts.size());
    rep.insert(QStringLiteral("sgUpAvgMs"), sgUpAvg);
    rep.insert(QStringLiteral("sgUpMaxMs"), sgUpMax);
    rep.insert(QStringLiteral("sgCleanCount"), m_bench.sgCleanDts.size());
    rep.insert(QStringLiteral("sgCleanAvgMs"), sgCleanAvg);
    rep.insert(QStringLiteral("sgCleanMaxMs"), sgCleanMax);
    rep.insert(QStringLiteral("gpuAvgMs"), gpuAvg);
    rep.insert(QStringLiteral("gpuP99Ms"), gpuP99);
    rep.insert(QStringLiteral("gpuMaxMs"), gpuMax);
    rep.insert(QStringLiteral("preGpuUploads"), m_bench.preGpuUploads);
    rep.insert(QStringLiteral("demandGpuUploads"), m_bench.demandGpuUploads);
    rep.insert(QStringLiteral("workerThreads"), m_renderPool.maxThreadCount());
    rep.insert(QStringLiteral("workerCount"), m_bench.workerDts.size());
    rep.insert(QStringLiteral("workerAvgMs"), wrkAvg);
    rep.insert(QStringLiteral("workerMaxMs"), wrkMax);
    rep.insert(QStringLiteral("cacheHitPct"), hitRate);
    rep.insert(QStringLiteral("cacheMissWaits"), m_bench.cacheMissWaits);
    rep.insert(QStringLiteral("sheetsLaunched"), m_bench.sheetsLaunched);
    rep.insert(QStringLiteral("peakAirborneSheets"), m_bench.peakAirborneSheets);
    rep.insert(QStringLiteral("peakCpuCachePages"), m_bench.peakCpuCachePages);
    rep.insert(QStringLiteral("peakGpuTextures"), m_bench.peakGpuTextures);
    rep.insert(QStringLiteral("displayHz"), m_displayHz);
    rep.insert(QStringLiteral("graphicsApi"), m_graphicsApi);
    rep.insert(QStringLiteral("resolution"), resStr);
    rep.insert(QStringLiteral("plainText"), plain);

    m_benchReport = rep;
    m_benchReportVisible = true;
    emit benchChanged();
}

void BookCurlItem::previewBenchReport() {
    startBenchSession(1, 1);
    m_bench.minPageSeen = 1;
    m_bench.maxPageSeen = 604;
    m_bench.turnRequests = 301;
    m_bench.sheetsLaunched = 295;
    m_bench.peakAirborneSheets = 5;
    m_bench.cacheHitsOnLaunch = 294;
    m_bench.cacheMissWaits = 1;
    m_bench.demandGpuUploads = 18;
    m_bench.preGpuUploads = 582;
    m_bench.peakCpuCachePages = 56;
    m_bench.peakGpuTextures = 54;
    for (int i = 0; i < 600; ++i) {
        const float dt = (i == 0) ? 24.5f : (i < 6 ? 18.8f : 16.65f);
        m_bench.frameDts.append(dt);
        m_bench.guiTickDts.append(0.18f);
        if (i % 4 == 0)
            m_bench.sgUploadDts.append(2.4f);
        else
            m_bench.sgCleanDts.append(0.35f);
    }
    for (int i = 0; i < 600; ++i)
        m_bench.workerDts.append(9.2f);
    finalizeBenchSession();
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
    // Silky C2 Apple Books arc with realistic dual-harmonic aeroelastic paper flutter!
    const qreal u = qBound(0.0, phase, 1.0);
    const qreal sCurve = u * u * u * (u * (u * 6.0 - 15.0) + 10.0);
    const qreal easeOut = 1.0 - std::pow(1.0 - u, 2.3);
    const qreal e = 0.42 * sCurve + 0.58 * easeOut;

    const qreal sinEnv = std::sin(e * kPi);
    // Calm single taps keep the exact classic 0.115 billow; wind gusts lift sheets
    // loftier with individualized organic billow & dual-frequency traveling paper flutter!
    const qreal mainBillow = sinEnv * m.leafH * (0.115 + 0.092 * c.windStrength * c.billowScale);
    const qreal flutter1 = std::sin(e * 2.0 * kPi + c.flutterPhase);
    const qreal flutter2 = 0.45 * std::sin(e * 3.0 * kPi + c.flutterPhase * 1.73);
    const qreal flutterWave = (flutter1 + flutter2) * sinEnv * m.leafH * (0.022 * c.windStrength);
    const qreal sweepDrift = c.cornerSweep * sinEnv * m.leafH;
    const qreal arcLift = mainBillow + flutterWave + sweepDrift;

    QPointF raw(c.startFinger.x() + (c.targetFinger.x() - c.startFinger.x()) * e,
                c.startFinger.y() + (c.targetFinger.y() - c.startFinger.y()) * e - arcLift);
    return constrainFinger(c.grabLocal, raw, c.dir, m);
}

qreal BookCurlItem::currentStaggerMs() const {
    // Progressive slow-in acceleration: deliberate ~106ms wake-up -> thrilling ~44ms crescendo!
    const qreal base = 106.0 - 62.0 * m_gustMomentum;
    if (m_gustMomentum < 0.20)
        return base;
    // Organic Venturi page-clustering: occasional pairs launch slightly tighter together
    // (as if briefly clinging via air suction) followed by a natural airy breather gap,
    // using irrational golden-angle frequencies so the cadence NEVER feels robotic!
    const qreal s = qreal(m_windSeq);
    const qreal clusterWave = 0.62 * std::sin(s * 2.3999632) + 0.38 * std::sin(s * 1.137);
    const qreal clusterMod = 1.0 + clusterWave * 0.26 * m_gustMomentum;
    return qBound(34.0, base * clusterMod, 125.0);
}

void BookCurlItem::launchTurnSheet(int fromPage, int toPage, int newDir) {
    const BookMetrics m = computeMetrics();
    const bool single = m_backend->singlePage();

    // Gently carry existing airborne sheets faster when a stronger gust overtakes them —
    // zero position teleport, purely continuous velocity acceleration!
    const qreal gustCurve = 3.35 + 2.45 * m_gustMomentum;
    for (int i = 0; i < m_curls.size(); ++i) {
        ActiveCurl &ex = m_curls[i];
        const qreal clearBoost = (i == 0 && m_curls.size() >= 4) ? 0.75 : 0.0;
        ex.targetSpeed = qMax(ex.targetSpeed, gustCurve * ex.speedJitter + clearBoost);
        ex.windStrength = qMax(ex.windStrength, m_windIntensity * 0.85);
    }
    while (m_curls.size() >= kMaxCurls) {
        finalizeCurl(m_curls.first());
        m_curls.removeFirst();
    }

    // Non-repeating irrational-harmonic variation gives every gust sheet its own paper
    // character (grab height, billow loftiness, weight/speed, corner sweep) while leaving
    // calm single taps (wind == 0) 100% identical to the classic lower-corner peel!
    const qreal wind = m_windIntensity;
    const qreal mom = m_gustMomentum;
    const int seq = ++m_windSeq;
    const qreal fSeq = qreal(seq);

    const qreal hWave = 0.60 * std::sin(fSeq * 2.3999632) + 0.40 * std::cos(fSeq * 1.4142135);
    const qreal grabYRatio = qBound(0.36, 0.76 - 0.14 * wind + hWave * 0.24 * wind, 0.90);
    const qreal gy = m.leafH * grabYRatio;

    // Gentle living breeze swell (~2.5s period) so sustained full-book holds breathe organically.
    const qreal nowSec = qreal(m_frameClock.elapsed()) * 0.001;
    const qreal breezeSwell = 1.0 + 0.065 * mom * std::sin(nowSec * 2.55);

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
    curl.billowScale = 1.0 + 0.22 * wind * bWave;
    curl.speedJitter = 1.0 + 0.095 * wind * vWave;
    curl.cornerSweep = 0.032 * wind * sWave;

    // Calm single tap: crisp ~305ms (2.55 -> 3.35) untouched!
    // Sustained gust: starts tactile & weighty (~3.4), builds smoothly up to an exhilarating
    // ~5.7 phase/s crescendo with living breeze swells and individualized sheet timing!
    curl.speed = (2.55 + 1.85 * mom) * curl.speedJitter * breezeSwell;
    curl.targetSpeed = (3.35 + 2.35 * mom) * curl.speedJitter * breezeSwell;

    if (single) {
        curl.frontPage = (curl.dir > 0) ? fromPage : toPage;
        curl.backPage = (curl.dir > 0) ? toPage : fromPage;
        curl.underPage = (curl.dir > 0) ? toPage : fromPage;
        curl.oppositePage = 0;
        curl.grabLocal = QPointF(0.0, gy);
        curl.startFinger = (curl.dir > 0) ? QPointF(4.0, gy) : QPointF(m.leafW * 1.92, gy);
        curl.targetFinger = (curl.dir > 0) ? QPointF(m.leafW * 1.96, gy) : QPointF(2.0, gy);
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
    if (m_bench.active) {
        m_bench.sheetsLaunched++;
        if (m_curls.size() > m_bench.peakAirborneSheets)
            m_bench.peakAirborneSheets = m_curls.size();
    }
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
    const qint64 gapMs = (m_lastTurnReqMs > 0) ? (nowMs - m_lastTurnReqMs) : 9999;
    m_lastTurnReqMs = nowMs;

    // Auto-detect Full-Mushaf benchmark sweep starting from either opening (1-2) or closing (603-604) spread!
    // Starting from page 1-2 forward (or 603-604 backward) always starts a clean fresh session.
    const int totalP = m_backend->totalPages();
    if (newDir > 0 && fromPage <= 2)
        startBenchSession(1, fromPage);
    else if (newDir < 0 && fromPage >= totalP - 1)
        startBenchSession(-1, fromPage);
    if (m_bench.active) {
        m_bench.turnRequests++;
        m_bench.minPageSeen = qMin(m_bench.minPageSeen, qMin(fromPage, toPage));
        m_bench.maxPageSeen = qMax(m_bench.maxPageSeen, qMax(fromPage, toPage));
    }

    // Cleanly settle opposite-direction curls & pending queue on direction reversals.
    if ((!m_curls.isEmpty() && m_curls.first().dir != newDir)
        || (!m_pendingLaunches.isEmpty() && m_pendingLaunches.first().dir != newDir)) {
        m_pendingLaunches.clear();
        m_windIntensity *= 0.25;
        m_gustHoldSec *= 0.25;
        m_gustMomentum *= 0.25;
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }
    }

    // Progressive 3-act aerodynamic momentum ramp:
    // Single taps stay at 0.0 (crisp, tack-sharp, zero blur); holding the arrow key builds
    // real tactile momentum smoothly over ~2.05 seconds (deliberate start -> accelerating gust -> crescendo!).
    if (gapMs < 340) {
        m_gustHoldSec = qMin(2.8, m_gustHoldSec + qBound(0.02, qreal(gapMs) / 1000.0, 0.22));
        const qreal t = qBound(0.0, m_gustHoldSec / 2.05, 1.0);
        m_gustMomentum = t * t * (3.0 - 2.0 * t);
        m_windIntensity = qBound(0.0, 0.14 + 0.86 * m_gustMomentum, 1.0);
    } else {
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
        m_windIntensity = 0.0;
    }

    // Aerodynamic stagger cadence: single taps launch at 0ms latency when cached; sustained holds
    // accelerate organically from ~106ms -> ~44ms with subtle Venturi page-clustering!
    const qreal staggerMs = currentStaggerMs();
    const qint64 sinceLaunch = (m_lastLaunchMs > 0) ? (nowMs - m_lastLaunchMs) : 9999;

    const bool cadenceReady = m_curls.isEmpty()
        || (m_pendingLaunches.isEmpty() && sinceLaunch >= qint64(staggerMs) && m_curls.size() < kMaxCurls);

    if (cadenceReady && areTurnPagesCached(fromPage, toPage, newDir)) {
        if (m_bench.active)
            m_bench.cacheHitsOnLaunch++;
        launchTurnSheet(fromPage, toPage, newDir);
        prepareVisiblePages(false);
        scheduleLookahead(toPage, newDir);
    } else {
        if (cadenceReady && m_bench.active)
            m_bench.cacheMissWaits++;
        // Queue for rhythmic launch (or wait ~6ms for the worker pool to deliver newly-jumped pages).
        bool coalesced = false;
        if (m_pendingLaunches.size() >= 4) {
            m_pendingLaunches.last().toPage = toPage;
            coalesced = true;
            if (m_bench.active)
                m_bench.turnsCoalesced++;
        } else {
            const int chainedFrom = m_pendingLaunches.isEmpty() ? fromPage : m_pendingLaunches.last().toPage;
            m_pendingLaunches.append({chainedFrom, toPage, newDir});
        }
        updateActivePageWindow();
        requestTurnPagesAsync(m_pendingLaunches.first().fromPage, m_pendingLaunches.first().toPage, newDir, 20);
        // Only trigger speculative lookahead when NOT coalescing excess key repeats
        // (prevents rendering 300+ skipped intermediate pages during fast gusts!).
        if (!coalesced && m_pendingLaunches.size() <= 2)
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
    m_windIntensity = 0.96;
    m_gustMomentum = 0.96;

    const int s = single ? m_backend->page() : m_backend->spreadStartFor(m_backend->page());
    // Five Venturi-clustered, billowing pages caught mid-crescendo with organic grab heights,
    // varied loftiness, and true velocity-driven 180-degree shutter motion blur!
    const qreal phases[5]  = { 0.85, 0.72, 0.50, 0.37, 0.16 };
    const qreal grabYs[5]  = { 0.62, 0.83, 0.44, 0.77, 0.54 };
    const qreal billows[5] = { 0.94, 1.18, 1.24, 0.90, 1.12 };
    const qreal speeds[5]  = { 5.4,  5.7,  5.5,  5.2,  4.8  };
    for (int i = 0; i < 5; ++i) {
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
            c.backPage = nxtS;
            c.underPage = nxtS;
            c.grabLocal = QPointF(0.0, gy);
            c.startFinger = QPointF(4.0, gy);
            c.targetFinger = QPointF(m.leafW * 1.96, gy);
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

    // Wind gust & momentum naturally die down the instant you lift your finger off the arrow key,
    // letting the final airborne pages decelerate, sharpen out of motion blur, and float softly down!
    if (nowMs - m_lastTurnReqMs > 170) {
        const qreal windDecay = std::exp(-dtSec * 2.5);
        m_windIntensity *= windDecay;
        m_gustMomentum *= windDecay;
        m_gustHoldSec = qMax(0.0, m_gustHoldSec - dtSec * 3.0);
        if (m_windIntensity < 0.01) {
            m_windIntensity = 0.0;
            m_gustMomentum = 0.0;
        }
    }

    // Launch queued wind-riffle sheets at a rhythmic aerodynamic stagger — ONLY when
    // their full-res pages are already delivered by the background worker pool (0.0 ms GUI stall!).
    if (!m_pendingLaunches.isEmpty() && m_curls.size() < kMaxCurls) {
        const qreal staggerMs = currentStaggerMs();
        if (m_curls.isEmpty() || nowMs - m_lastLaunchMs >= qint64(staggerMs)) {
            const PendingTurn &front = m_pendingLaunches.first();
            if (areTurnPagesCached(front.fromPage, front.toPage, front.dir)) {
                if (m_bench.active)
                    m_bench.cacheHitsOnLaunch++;
                const PendingTurn next = m_pendingLaunches.takeFirst();
                launchTurnSheet(next.fromPage, next.toPage, next.dir);
                scheduleLookahead(next.toPage, next.dir);
            } else {
                if (m_bench.active)
                    m_bench.cacheMissWaits++;
                requestTurnPagesAsync(front.fromPage, front.toPage, front.dir, 20);
            }
        }
    }

    // Smoothly animate outer stacked page-block thickness as wind blows pages across!
    if (m_backend) {
        const qreal targetVisual = qreal(m_backend->page());
        m_visualPage += (targetVisual - m_visualPage) * (1.0 - std::exp(-dtSec * 8.5));
        if (std::abs(m_visualPage - m_lastFramePage) > 0.35) {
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
            // Critically damped spring for BOTH horizontal turn phase AND vertical top/bottom
            // corner peel — gracefully glides to 1.0 (commit) or springs back flat to 0.0!
            constexpr qreal omega = 10.5;
            const qreal decay = std::exp(-omega * dtSec);

            const qreal disp = c.phase - c.springTarget;
            const qreal nextDisp = (disp + (c.phaseVel + disp * omega) * dtSec) * decay;
            const qreal nextVel = (c.phaseVel - (c.phaseVel + disp * omega) * (omega * dtSec)) * decay;
            c.phase = qBound(0.0, c.springTarget + nextDisp, 1.0);
            c.phaseVel = nextVel;

            const qreal vDisp = c.verticalPeel;
            c.verticalPeel = qMax(0.0, (vDisp + (c.verticalPeelVel + vDisp * omega) * dtSec) * decay);
            c.verticalPeelVel = (c.verticalPeelVel - (c.verticalPeelVel + vDisp * omega) * (omega * dtSec)) * decay;
            c.dragLiftY *= std::exp(-dtSec * 8.5);

            const qreal vPx = c.verticalPeel * m.leafH * 0.52;
            const qreal effHoriz = std::hypot(c.phase * span, vPx * 0.44);
            const qreal fx = (c.dir > 0) ? qMin(span, effHoriz) : qMax(0.0, span - effHoriz);
            const qreal fy = (c.verticalMode != 0)
                ? (c.grabLocal.y() + qreal(c.verticalMode) * vPx + c.dragLiftY * 0.25)
                : (c.grabLocal.y() + c.dragLiftY);
            c.fingerLocal = QPointF(fx, fy);
            c.progress = qBound(0.0, std::hypot(c.phase, c.verticalPeel * 0.38), 1.0);

            if (std::abs(c.phase - c.springTarget) < 0.0025
                && std::abs(c.phaseVel) < 0.025
                && c.verticalPeel < 0.003) {
                c.phase = c.springTarget;
                c.verticalPeel = 0.0;
                c.progress = c.springTarget;
                finished = true;
            }
        } else {
            // Aerodynamic follow-through & settle: as soon as you lift your finger off the key,
            // trailing airborne sheets gently decelerate and shed motion blur so the final pages
            // kiss down onto the Mushaf crystal-sharp with real physical weight!
            if (m_windIntensity < 0.22 && m_pendingLaunches.isEmpty()) {
                if (c.targetSpeed > 2.35)
                    c.targetSpeed = qMax(2.35, c.targetSpeed - dtSec * 4.4);
                c.windStrength *= std::exp(-dtSec * 2.6);
            }

            c.speed += (c.targetSpeed - c.speed) * (1.0 - std::exp(-dtSec * 11.5));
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
            if (m_bench.active) {
                const int totalP = m_backend->totalPages();
                const bool reachedEnd = (m_bench.dir > 0)
                    ? (m_backend->page() >= totalP - 1)
                    : (m_backend->page() <= 2);
                const int spanCovered = m_bench.maxPageSeen - m_bench.minPageSeen;
                if (reachedEnd && spanCovered >= 550)
                    finalizeBenchSession();
            }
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
    const QPointF pos = event->position();
    m_pressPos = pos;
    m_lastMovePos = pos;
    m_lastMoveMs = m_frameClock.elapsed();
    m_dragVel = QPointF(0.0, 0.0);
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
    const qreal dtSec = qMax(0.002, qreal(nowMs - m_lastMoveMs) / 1000.0);
    const QPointF instVel = (pos - m_lastMovePos) / dtSec;
    m_dragVel = m_dragVel * 0.55 + instVel * 0.45;
    m_lastMovePos = pos;
    m_lastMoveMs = nowMs;

    const QPointF delta = pos - m_pressPos;
    if (!m_movedEnoughToCurl) {
        if (std::hypot(delta.x(), delta.y()) < 8.0)
            return;

        const bool single = m_backend->singlePage();
        const QPointF localPress = m_pressPos - m.innerRect.topLeft();

        // Always interact with the physical leaf actually under the user's cursor!
        // Never hijack the opposite page when dragging vertically or outward.
        int dir = 0;
        if (single) {
            dir = (delta.x() >= -2.0) ? 1 : -1;
        } else {
            dir = (localPress.x() < m.leafW) ? 1 : -1;
        }

        // If the user is pulling purely OUTWARD away from the spine (impossible on a bound book),
        // ignore gracefully instead of glitching or hijacking the opposite leaf.
        const qreal towardSpine = delta.x() * qreal(dir);
        if (!single && towardSpine < -8.0 && std::abs(delta.x()) > std::abs(delta.y()) * 1.15) {
            return;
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

        stopAnimLoop();
        m_pendingLaunches.clear();
        m_windIntensity = 0.0;
        m_gustHoldSec = 0.0;
        m_gustMomentum = 0.0;
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }

        // Detect omnidirectional grab intent:
        // Only activate vertical top-down / bottom-up corner peel when the initial pull is
        // predominantly vertical (|dy| > |dx| * 1.65, within ~30 deg of vertical) — never on
        // diagonal page turns so slow diagonal mouse drags never freeze!
        int vMode = 0;
        if (std::abs(delta.y()) > std::abs(delta.x()) * 1.65) {
            if (delta.y() > 0 && localPress.y() < m.leafH * 0.55)
                vMode = 1;  // Top-down corner peel
            else if (delta.y() < 0 && localPress.y() > m.leafH * 0.45)
                vMode = -1; // Bottom-up corner peel
        }

        ActiveCurl curl;
        curl.dir = dir;
        curl.single = single;
        curl.interactive = true;
        curl.backendCommitted = false;
        curl.verticalMode = vMode;

        const qreal outerX = (single || dir > 0) ? 0.0 : m.leafW * 2.0;
        const qreal grabY = (vMode == 1) ? 0.0
            : (vMode == -1) ? m.leafH
            : qBound(m.leafH * 0.08, localPress.y(), m.leafH * 0.92);

        if (single) {
            const int p = m_backend->page();
            const int targetP = (dir > 0) ? p + 1 : p - 1;
            curl.frontPage = (dir > 0) ? p : targetP;
            curl.backPage = (dir > 0) ? targetP : p;
            curl.underPage = (dir > 0) ? targetP : p;
            curl.grabLocal = QPointF(0.0, grabY);
            curl.pressOffsetX = qBound(0.0, localPress.x(), m.leafW * 0.65);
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
                curl.grabLocal = QPointF(outerX, grabY);
                curl.pressOffsetX = qBound(0.0, localPress.x(), m.leafW * 0.72);
            } else {
                curl.frontPage = oldRight;
                curl.backPage = newLeft;
                curl.underPage = newRight;
                curl.oppositePage = oldLeft;
                curl.grabLocal = QPointF(outerX, grabY);
                curl.pressOffsetX = qBound(0.0, m.leafW * 2.0 - localPress.x(), m.leafW * 0.72);
            }
        }

        m_curls.append(curl);
        m_movedEnoughToCurl = true;
        prepareVisiblePages(true);
        setCursor(Qt::ClosedHandCursor);
        emit flippingChanged();
    }

    if (!m_curls.isEmpty() && m_curls.last().interactive) {
        ActiveCurl &c = m_curls.last();
        const QPointF localPos = pos - m.innerRect.topLeft();
        const qreal span = c.single ? m.leafW : m.leafW * 2.0;

        const qreal travelSpan = qMax(80.0, span - c.pressOffsetX);
        const qreal movedX = (c.dir > 0)
            ? (localPos.x() - c.pressOffsetX)
            : ((span - c.pressOffsetX) - localPos.x());
        c.phase = qBound(0.0, movedX / travelSpan, 0.996);

        if (c.verticalMode != 0) {
            // Elastic physical paper-tension peel: pulling straight down from top (or up from bottom)
            // peels the free corner smoothly inward & diagonally while bound to the spine!
            // If the user curves horizontally across the spine, verticalPeel fades seamlessly into a full turn!
            const qreal vDelta = qMax(0.0, qreal(c.verticalMode) * (pos.y() - m_pressPos.y()));
            const qreal elastic = 1.0 - std::exp(-vDelta / qMax(120.0, m.leafH * 0.58));
            const qreal turnBlend = 1.0 - qBound(0.0, (c.phase - 0.25) / 0.55, 1.0);
            c.verticalPeel = qBound(0.0, elastic * turnBlend, 0.95);
            c.dragLiftY = 0.0;

            // Smooth dead-zone-free Euclidean blend so EVERY pixel of mouse movement moves
            // the page continuously with zero plateau or freeze!
            const qreal vPx = c.verticalPeel * m.leafH * 0.52;
            const qreal effHoriz = std::hypot(c.phase * span, vPx * 0.44);
            const qreal fx = (c.dir > 0) ? qMin(span, effHoriz) : qMax(0.0, span - effHoriz);
            const qreal fy = c.grabLocal.y() + qreal(c.verticalMode) * vPx;
            c.fingerLocal = QPointF(fx, fy);
            c.progress = qBound(0.002, std::hypot(c.phase, c.verticalPeel * 0.38), 0.996);
        } else {
            c.verticalPeel = 0.0;
            c.phase = qBound(0.004, c.phase, 0.996);
            c.progress = c.phase;

            const qreal rawDy = localPos.y() - c.grabLocal.y();
            const qreal maxDy = m.leafH * 0.36 * std::sin(c.phase * kPi);
            c.dragLiftY = qBound(-maxDy, rawDy, maxDy);

            const qreal fx = (c.dir > 0) ? (c.phase * span) : (span * (1.0 - c.phase));
            c.fingerLocal = QPointF(fx, c.grabLocal.y() + c.dragLiftY);
        }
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
                const auto &cp = ensurePageSync(clickedPage, spineSideForPage(clickedPage), true);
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
        c.useSpring = true;

        const qreal span = c.single ? m.leafW : m.leafW * 2.0;
        const qreal travelSpan = qMax(80.0, span - c.pressOffsetX);
        const qreal dirVel = m_dragVel.x() * qreal(c.dir);
        c.phaseVel = qBound(-4.5, dirVel / travelSpan, 4.5);
        c.verticalPeelVel = (c.verticalMode != 0)
            ? qBound(-2.5, (m_dragVel.y() * qreal(c.verticalMode)) / qMax(120.0, m.leafH), 2.5)
            : 0.0;

        // Only commit a page turn if the user actually pulled horizontally across the page
        // (or flicked horizontally toward the spine) — vertical top/bottom peeks ALWAYS
        // spring gracefully back flat unless curved horizontally across the spine!
        const bool flickForward = dirVel > 260.0 && (c.verticalMode == 0 || c.phase > 0.14);
        const bool flickBack = dirVel < -240.0;
        c.commitOnFinish = !flickBack && (c.phase > 0.30 || flickForward);
        c.springTarget = c.commitOnFinish ? 1.0 : 0.0;

        if (c.commitOnFinish && c.phaseVel < 0.65)
            c.phaseVel = 0.65;
        else if (!c.commitOnFinish && c.phaseVel > -0.65 && c.phase > 0.02)
            c.phaseVel = -0.65;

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
        const QColor coverDark = pal.dark ? QColor("#090a0e") : QColor("#241b13");
        const QColor coverMid = pal.dark ? QColor("#151821") : QColor("#3d2e20");
        const QColor coverBevel = pal.dark ? QColor("#232736") : QColor("#594430");
        appendSolidRect(fv, QRectF(0, 0, w, h), coverDark);
        appendSolidRect(fv, QRectF(1.5, 1.5, w - 3.0, h - 3.0), coverMid);
        appendSolidRect(fv, QRectF(3.5, 3.5, w - 7.0, h - 7.0), coverBevel);

        const QRectF paperBlockRect(m.coverRimX, m.coverRimY, w - m.coverRimX * 2, h - m.coverRimY * 2);
        appendSolidRect(fv, paperBlockRect, pal.paperEdge);

        // Left stacked page-block edges.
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

        // Soft micro-shadow center crease (no harsh solid bar; the full PBR curved gutter
        // and convex page-arch highlight live seamlessly in MushafRenderer!).
        auto &sv = root->spineVerts;
        sv.clear();
        if (!single) {
            const qreal sx = m.innerRect.left() + m.leafW;
            const QColor cZero(shR, shG, shB, 0);
            const QColor cMid(shR, shG, shB, pal.dark ? 115 : 42);
            appendHGradRect(sv, QRectF(sx - 2.5, m.innerRect.top(), 2.5, m.leafH), cZero, cMid);
            appendHGradRect(sv, QRectF(sx, m.innerRect.top(), 2.5, m.leafH), cMid, cZero);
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
            bool didUpload = false;
            QSGTexture *tex = root->textureFor(win, cacheKey(pageNum, spine), cp->image, cp->revision, curFrame,
                                               &m_poolCreatedCount, &m_poolRecycledCount, &m_poolCommitCount, &didUpload);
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
        const QPointF V = c.fingerLocal - c.grabLocal;
        const qreal dist = std::hypot(V.x(), V.y());
        if (dist < 1.0)
            continue;

        const qreal p = qBound(0.0, c.progress, 1.0);
        const qreal bell = std::sin(p * kPi);

        const qreal tStraight = qBound(0.0, (c.phase - 0.35) / 0.60, 1.0);
        const qreal straighten = tStraight * tStraight * (3.0 - 2.0 * tStraight);
        const QPointF rawN(V.x() / dist, V.y() / dist);
        const QPointF idealN(qreal(c.dir), 0.0);
        QPointF N = rawN * (1.0 - straighten * 0.96) + idealN * (straighten * 0.96);
        const qreal nLen = std::hypot(N.x(), N.y());
        if (nLen > 1e-4)
            N /= nLen;

        const qreal windBillow = 1.0 + 0.24 * c.windStrength * c.billowScale;
        const qreal R = qMax(0.5, qMin(dist * 0.24, m.leafW * 0.132 * windBillow * bell));
        const qreal piR = kPi * R;

        // Velocity-driven 180-degree shutter-angle directional motion blur:
        // Strictly 0.0 px on calm single taps & interactive drags; blooms smoothly with
        // real sheet instantaneous velocity during rapid sweeps and tapers cleanly to 0 at landing!
        const qreal gustGate = qBound(0.0, (c.windStrength - 0.16) / 0.72, 1.0);
        const qreal gustSmooth = gustGate * gustGate * (3.0 - 2.0 * gustGate);
        const qreal uClamped = qBound(0.0, c.phase, 1.0);
        const qreal invU = 1.0 - uClamped;
        const qreal deDu = 0.42 * 30.0 * uClamped * uClamped * invU * invU
                         + 0.58 * 2.3 * std::pow(invU, 1.3);
        const qreal speedNorm = qBound(0.0, (c.speed * deDu) / 6.2, 1.35);
        const qreal blurPx = (c.interactive || c.useSpring)
            ? 0.0
            : qMin(m.leafW * 0.032, m.leafW * 0.029 * gustSmooth * speedNorm * std::pow(bell, 0.65));

        const qreal span = c.single ? m.leafW : m.leafW * 2.0;
        const qreal travelDist = p * span;
        QPointF M = c.grabLocal + N * (0.5 * (travelDist + piR * qMin(1.0, travelDist / qMax(1.0, piR))));
        if (!c.single) {
            if (c.dir > 0 && M.x() > m.leafW)
                M.setX(m.leafW);
            else if (c.dir < 0 && M.x() < m.leafW)
                M.setX(m.leafW);
        }

        const QString frontSpine = c.single ? QStringLiteral("right")
            : (c.dir > 0 ? QStringLiteral("right") : QStringLiteral("left"));
        const QString backSpine = c.single ? QStringLiteral("right")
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
        pc.u.uParams[1] = float(c.dir);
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
                                           frontCP->image, frontCP->revision, curFrame,
                                           &m_poolCreatedCount, &m_poolRecycledCount, &m_poolCommitCount, &upF);
            pc.backTex = root->textureFor(win, cacheKey(c.backPage, backSpine),
                                          backCP->image, backCP->revision, curFrame,
                                          &m_poolCreatedCount, &m_poolRecycledCount, &m_poolCommitCount, &upB);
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
            const qreal blurPad = qreal(u.uHiCol[3]) * 0.55;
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

        // Proactive idle-frame GPU texture pre-uploader: ONLY pre-upload guaranteed pending-launch pages!
        int preUploadsThisFrame = 0;
        if (uploadsThisFrame == 0) {
            for (const int preKey : m_prefetchUploadKeys) {
                auto it = m_cache.constFind(preKey);
                if (it != m_cache.constEnd() && !root->hasTexture(preKey, it.value().revision)) {
                    bool didPre = false;
                    root->textureFor(win, preKey, it.value().image, it.value().revision, curFrame,
                                     &m_poolCreatedCount, &m_poolRecycledCount, &m_poolCommitCount, &didPre);
                    if (didPre)
                        ++preUploadsThisFrame;
                    break;
                }
            }
        }
        root->gcUnusedTextures(curFrame, &m_poolDeletedCount);

        const int sgUs = qMin(0xFFFFFF, int(sgTimer.nsecsElapsed() / 1000));
        int prevPeak = m_peakSgUs.load(std::memory_order_relaxed);
        while (sgUs > prevPeak && !m_peakSgUs.compare_exchange_weak(prevPeak, sgUs, std::memory_order_relaxed)) {}

        const quint64 packed = (quint64(1) << 63)
            | (quint64(qMin(0xFFF, int(root->textures.size()))) << 40)
            | (quint64(qMin(0xFF, preUploadsThisFrame)) << 32)
            | (quint64(qMin(0xFF, uploadsThisFrame)) << 24)
            | quint64(sgUs);
        m_lastSgPacked.store(packed, std::memory_order_release);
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
