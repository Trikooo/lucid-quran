#include "bookcurlitem.h"

#include <QCursor>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickWindow>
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
#include "pagecurlmaterial.h"
#include "theme.h"

namespace {

constexpr qreal kPi = 3.14159265358979323846;
constexpr int kMaxCurls = 3;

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

// Builds a single 2-triangle quad covering bookInnerRect with texCoords = local book coordinates [0..W]x[0..H].
void updateCurlQuadNode(QSGGeometryNode *node,
                        const QRectF &bookRect,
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
    if (!active || !frontTex || !backTex) {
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
    const float x0 = float(bookRect.left());
    const float y0 = float(bookRect.top());
    const float x1 = float(bookRect.right());
    const float y1 = float(bookRect.bottom());
    const float bw = float(bookRect.width());
    const float bh = float(bookRect.height());

    v[0].set(x0, y0, 0.0f, 0.0f);
    v[1].set(x1, y0, bw,   0.0f);
    v[2].set(x1, y1, bw,   bh);
    v[3].set(x0, y0, 0.0f, 0.0f);
    v[4].set(x1, y1, bw,   bh);
    v[5].set(x0, y1, 0.0f, bh);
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

class BookSceneNode : public QSGNode {
public:
    struct TexEntry {
        QSGTexture *texture = nullptr;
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

        // One single 2-triangle GPU fragment-shader quad per active curl!
        for (int i = 0; i < kMaxCurls; ++i) {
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
        for (int i = 0; i < kMaxCurls; ++i)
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

    QSGTexture *textureFor(QQuickWindow *win, int key, const QImage &img, quint64 rev, quint64 curFrame) {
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

    void gcUnusedTextures(quint64 curFrame) {
        for (int i = retiredTextures.size() - 1; i >= 0; --i) {
            if (curFrame > retiredTextures[i].second + 2) {
                delete retiredTextures[i].first;
                retiredTextures.removeAt(i);
            }
        }
        if (textures.size() <= 48)
            return;
        for (auto it = textures.begin(); it != textures.end() && textures.size() > 38; ) {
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
    QSGGeometryNode *curlNodes[kMaxCurls] = {};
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

    m_prewarmTimer.setSingleShot(true);
    m_prewarmTimer.setInterval(16);
    connect(&m_prewarmTimer, &QTimer::timeout, this, &BookCurlItem::prewarmAdjacent);
}

BookCurlItem::~BookCurlItem() {
    stopAnimLoop();
}

void BookCurlItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        if (m_vsyncConn)
            disconnect(m_vsyncConn);
        if (value.window) {
            if (m_animActive)
                startAnimLoop();
            prepareVisiblePages();
            update();
        }
    }
}

void BookCurlItem::startAnimLoop() {
    m_animActive = true;
    m_lastTickNs = m_frameClock.nsecsElapsed();
    if (QQuickWindow *win = window()) {
        if (!m_vsyncConn) {
            // Hardware VSync lock on the GUI thread: frameSwapped fires exactly once per
            // compositor VSync swap (60/120/144Hz) with zero timer-vsync beat jitter!
            m_vsyncConn = connect(win, &QQuickWindow::frameSwapped,
                                  this, &BookCurlItem::onVsyncTick,
                                  static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::UniqueConnection));
        }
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
    update();
}

void BookCurlItem::stopAnimLoop() {
    m_animActive = false;
    if (m_vsyncConn) {
        disconnect(m_vsyncConn);
        m_vsyncConn = {};
    }
    m_fallbackTimer.stop();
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
    m_prewarmTimer.start(30);
}

void BookCurlItem::trimCache() {
    while (m_cache.size() > 48) {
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

void BookCurlItem::prewarmAdjacent() {
    if (!m_backend || width() <= 20 || height() <= 20)
        return;
    if (!m_curls.isEmpty() || m_dragging) {
        m_prewarmTimer.start(60);
        return;
    }

    if (m_prewarmQueue.isEmpty()) {
        const bool single = m_backend->singlePage();
        const int base = single ? m_displayPage : m_backend->spreadStartFor(m_displayPage);
        QList<int> candidates;
        if (single) {
            candidates << base + 1 << base - 1 << base + 2 << base + 3 << base + 4 << base + 5 << base - 2 << base - 3;
        } else {
            // Proactively warm 5 spreads ahead + 2 spreads behind so rapid keyboard flipping has ZERO render stalls!
            candidates << base + 2 << base + 3 << base - 2 << base - 1
                       << base + 4 << base + 5 << base + 6 << base + 7
                       << base + 8 << base + 9 << base - 4 << base - 3;
        }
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
            m_prewarmTimer.start(14);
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

void BookCurlItem::onVsyncTick() {
    if (!m_animActive)
        return;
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
    // Silky C2 Apple Books arc: smooth lift-off, crisp mid-spine sweep, feather-soft landing.
    const qreal u = qBound(0.0, phase, 1.0);
    // Quintic-blended ease-out-dominant S-curve (zero jerk at start & finish, responsive mid-sweep!)
    const qreal sCurve = u * u * u * (u * (u * 6.0 - 15.0) + 10.0);
    const qreal easeOut = 1.0 - std::pow(1.0 - u, 2.3);
    const qreal e = 0.42 * sCurve + 0.58 * easeOut;

    const qreal arcLift = std::sin(e * kPi) * m.leafH * 0.115;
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

    // Cleanly settle opposite-direction curls on rapid direction reversals so sheets never collide.
    if (!m_curls.isEmpty() && m_curls.first().dir != newDir) {
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }
    }

    // ZERO-TELEPORT continuous velocity ramp: NEVER mutate durationMs retroactively!
    // Instead smoothly raise targetSpeed on existing sheets so they glide gracefully faster
    // out of the way while the new sheet peels right behind them!
    for (int i = 0; i < m_curls.size(); ++i) {
        ActiveCurl &ex = m_curls[i];
        ex.targetSpeed = qMax(ex.targetSpeed, (i == 0 && m_curls.size() >= 2) ? 6.2 : 5.0);
    }
    while (m_curls.size() >= kMaxCurls) {
        finalizeCurl(m_curls.first());
        m_curls.removeFirst();
    }

    ActiveCurl curl;
    curl.dir = newDir;
    curl.single = single;
    curl.interactive = false;
    curl.useSpring = false;
    curl.commitOnFinish = true;
    curl.backendCommitted = true;
    curl.phase = 0.0;
    // Crisp ~305ms single flip; brisk cascading ~215ms on rapid multi-sheet turns!
    const bool rapid = !m_curls.isEmpty();
    curl.speed = rapid ? 3.4 : 2.5;
    curl.targetSpeed = rapid ? 4.6 : 3.35;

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

    m_curls.append(curl);
    prepareVisiblePages();
    startAnimLoop();
    if (!wasFlipping)
        emit flippingChanged();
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
    m_prewarmTimer.start(20);
}

void BookCurlItem::advanceAnimations() {
    if (m_previewFrozen || m_curls.isEmpty()) {
        stopAnimLoop();
        return;
    }

    const qint64 nowNs = m_frameClock.nsecsElapsed();
    qreal dtSec = (m_lastTickNs > 0) ? qreal(nowNs - m_lastTickNs) / 1e9 : (1.0 / 120.0);
    dtSec = qBound(0.001, dtSec, 0.033);
    m_lastTickNs = nowNs;

    const BookMetrics m = computeMetrics();
    const qreal span = (m_backend && m_backend->singlePage()) ? m.leafW : m.leafW * 2.0;
    bool anyAnimating = false;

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

            // Vertical peel always decays smoothly back to 0 as the sheet flattens or turns!
            const qreal vDisp = c.verticalPeel;
            c.verticalPeel = qMax(0.0, (vDisp + (c.verticalPeelVel + vDisp * omega) * dtSec) * decay);
            c.verticalPeelVel = (c.verticalPeelVel - (c.verticalPeelVel + vDisp * omega) * (omega * dtSec)) * decay;
            c.dragLiftY *= std::exp(-dtSec * 8.5);

            // Reconstruct physical 2D corner position smoothly from (phase, verticalPeel, dragLiftY).
            const qreal vPx = c.verticalPeel * m.leafH * 0.52;
            const qreal effHoriz = qMax(c.phase * span, vPx * 0.44);
            const qreal fx = (c.dir > 0) ? effHoriz : (span - effHoriz);
            const qreal fy = (c.verticalMode != 0)
                ? (c.grabLocal.y() + qreal(c.verticalMode) * vPx + c.dragLiftY * 0.25)
                : (c.grabLocal.y() + c.dragLiftY);
            c.fingerLocal = QPointF(fx, fy);
            c.progress = qBound(0.0, qMax(c.phase, c.verticalPeel * 0.42), 1.0);

            if (std::abs(c.phase - c.springTarget) < 0.0025
                && std::abs(c.phaseVel) < 0.025
                && c.verticalPeel < 0.003) {
                c.phase = c.springTarget;
                c.verticalPeel = 0.0;
                c.progress = c.springTarget;
                finished = true;
            }
        } else {
            // Smooth continuous velocity ramp (zero teleport when rapid flips stack!).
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

    if (!anyAnimating)
        stopAnimLoop();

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
        while (!m_curls.isEmpty()) {
            finalizeCurl(m_curls.first());
            m_curls.removeFirst();
        }

        // Detect omnidirectional grab intent:
        // - Top-edge / downward pull -> gracefully peels the top free corner downward!
        // - Bottom-edge / upward pull -> gracefully peels the bottom free corner upward!
        // - Horizontal / diagonal pull -> classic full-edge page turn across the spine!
        int vMode = 0;
        if (std::abs(delta.y()) > std::abs(delta.x()) * 1.05) {
            if (delta.y() > 0 && localPress.y() < m.leafH * 0.62)
                vMode = 1;  // Top-down corner peel
            else if (delta.y() < 0 && localPress.y() > m.leafH * 0.38)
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
        prepareVisiblePages();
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

            const qreal vPx = c.verticalPeel * m.leafH * 0.52;
            const qreal effHoriz = qMax(c.phase * span, vPx * 0.44);
            const qreal fx = (c.dir > 0) ? effHoriz : (span - effHoriz);
            const qreal fy = c.grabLocal.y() + qreal(c.verticalMode) * vPx;
            c.fingerLocal = QPointF(fx, fy);
            c.progress = qBound(0.002, qMax(c.phase, c.verticalPeel * 0.42), 0.996);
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

    // -------------------- 3. PER-PIXEL GPU FRAGMENT-SHADER CURL QUADS --------------------
    int slotIdx = 0;
    for (int ci = m_curls.size() - 1; ci >= 0 && slotIdx < kMaxCurls; --ci) {
        const ActiveCurl &c = m_curls[ci];
        const QPointF V = c.fingerLocal - c.grabLocal;
        const qreal dist = std::hypot(V.x(), V.y());
        if (dist < 1.0)
            continue;

        const qreal p = qBound(0.0, c.progress, 1.0);
        const qreal bell = std::sin(p * kPi);

        // Smooth spine-hinge straightening: allows lush diagonal corner curl and omnidirectional
        // top/bottom peels, then naturally straightens toward vertical as a full page turn
        // crosses the spine toward the facing page.
        const qreal tStraight = qBound(0.0, (c.phase - 0.35) / 0.60, 1.0);
        const qreal straighten = tStraight * tStraight * (3.0 - 2.0 * tStraight);
        const QPointF rawN(V.x() / dist, V.y() / dist);
        const QPointF idealN(qreal(c.dir), 0.0);
        QPointF N = rawN * (1.0 - straighten * 0.96) + idealN * (straighten * 0.96);
        const qreal nLen = std::hypot(N.x(), N.y());
        if (nLen > 1e-4)
            N /= nLen;

        // Cylinder radius follows pure sin(p * pi), scaling gently with actual peel distance
        // so both subtle top-down peeks and full turns flatten seamlessly to 0.5px at rest!
        const qreal R = qMax(0.5, qMin(dist * 0.24, m.leafW * 0.132 * bell));
        const qreal piR = kPi * R;

        // For vertical peels, use the true 2D peel distance `dist`; for horizontal turns,
        // use exact monotonic `travelDist` so M glides all the way to the spine with zero jump!
        const qreal span = c.single ? m.leafW : m.leafW * 2.0;
        const qreal travelDist = (c.verticalMode != 0 && c.verticalPeel > 0.01)
            ? qMax(dist, c.phase * span)
            : (p * span);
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

        CurlUniforms u;
        const qreal leafOriginX = (!c.single && c.dir < 0) ? m.leafW : 0.0;
        u.uBookLeaf[0] = float(leafOriginX);
        u.uBookLeaf[1] = float(m.leafW);
        u.uBookLeaf[2] = float(m.leafH);
        u.uBookLeaf[3] = float(R);
        u.uFold[0] = float(M.x());
        u.uFold[1] = float(M.y());
        u.uFold[2] = float(N.x());
        u.uFold[3] = float(N.y());
        u.uParams[0] = float(bell);
        u.uParams[1] = float(c.dir);
        u.uParams[2] = pal.dark ? 1.0f : 0.0f;
        u.uParams[3] = 1.0f;
        u.uShadowCol[0] = float(shR) / 255.0f;
        u.uShadowCol[1] = float(shG) / 255.0f;
        u.uShadowCol[2] = float(shB) / 255.0f;
        u.uShadowCol[3] = 0.0f;
        u.uHiCol[0] = float(hiR) / 255.0f;
        u.uHiCol[1] = float(hiG) / 255.0f;
        u.uHiCol[2] = float(hiB) / 255.0f;
        u.uHiCol[3] = 0.0f;

        if (softwareMode) {
            renderPageCurlSoftware(swFrame, dpr, m.innerRect, u, frontCP->image, backCP->image);
        } else {
            QSGTexture *frontTex = root->textureFor(win, cacheKey(c.frontPage, frontSpine),
                                                    frontCP->image, frontCP->revision, curFrame);
            QSGTexture *backTex = root->textureFor(win, cacheKey(c.backPage, backSpine),
                                                   backCP->image, backCP->revision, curFrame);
            updateCurlQuadNode(root->curlNodes[slotIdx], m.innerRect, u,
                               frontTex, backTex, fallbackTex, true);
        }
        ++slotIdx;
    }

    if (!softwareMode) {
        CurlUniforms emptyU;
        for (int i = slotIdx; i < kMaxCurls; ++i) {
            updateCurlQuadNode(root->curlNodes[i], m.innerRect, emptyU,
                               nullptr, nullptr, fallbackTex, false);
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
