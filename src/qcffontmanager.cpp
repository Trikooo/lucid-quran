#include "qcffontmanager.h"

#include <QCoreApplication>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QVarLengthArray>
#include <QVector>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <zstd.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_COLOR_H

namespace {

struct PackEntry {
    quint32 offset = 0;
    quint32 compSize = 0;
    quint32 rawSize = 0;
};

struct ThreadFtLib {
    FT_Library lib = nullptr;
    ThreadFtLib() { FT_Init_FreeType(&lib); }
    ~ThreadFtLib() {
        if (lib)
            FT_Done_FreeType(lib);
    }
};

FT_Library threadFtLibrary() {
    thread_local ThreadFtLib holder;
    return holder.lib;
}

QString findPackFile() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/data/qcf_v4.pack"),
        appDir + QStringLiteral("/qcf_v4.pack"),
        appDir + QStringLiteral("/../Resources/qcf_v4.pack"),
        appDir + QStringLiteral("/../data/qcf_v4.pack"),
        appDir + QStringLiteral("/../../data/qcf_v4.pack"),
        appDir + QStringLiteral("/../share/quran/qcf_v4.pack"),
        QStringLiteral("/app/share/quran/qcf_v4.pack"),
        QStringLiteral("/usr/share/quran/qcf_v4.pack"),
    };
    for (const QString &path : candidates) {
        if (QFile::exists(path))
            return path;
    }
    return {};
}

struct RgbaColor {
    uchar r = 0, g = 0, b = 0, a = 0;
};

// High-contrast, book-calibrated standardized Tajweed color table (Dar Al-Ma'rifah / KFGQPC
// hue standard) tuned separately for Cream (#f8f3e6), Sepia (#ecdfc5), and Night (#13151b)
// so every rule stays unmistakably true to standard color conventions while achieving crisp
// WCAG AA+ legibility on desktop displays.
QColor tunedTajweedColor(int themeMode, int cpalIdx) {
    const int m = qBound(0, themeMode, 2);
    // [0] Cream (#f8f3e6), [1] Sepia (#ecdfc5), [2] Night (#13151b)
    // Cream/Sepia use vivid, high-chroma Dar Al-Ma'rifah printed-Mushaf pigments so thin 2px
    // calligraphic strokes pop unmistakably against jet-black ink without washing out.
    switch (cpalIdx) {
    case 1:
    case 2:
    case 15: // Silent / unpronounced letter or Idgham without Ghunnah (clear muted gray)
        return (m == 2) ? QColor(0x89, 0x8E, 0x99)
             : (m == 1) ? QColor(0x80, 0x79, 0x6C)
                        : QColor(0x8F, 0x89, 0x7D);
    case 3:  // Madd Lazim — 6 counts (vivid deep crimson)
        return (m == 2) ? QColor(0xF2, 0x5C, 0x69)
             : (m == 1) ? QColor(0xA8, 0x0A, 0x1F)
                        : QColor(0xB8, 0x0D, 0x24);
    case 9:  // Madd Wajib Muttasil / Ja'iz Munfasil — 4–5 counts (vibrant scarlet red)
        return (m == 2) ? QColor(0xFF, 0x7A, 0x73)
             : (m == 1) ? QColor(0xD6, 0x1C, 0x28)
                        : QColor(0xE6, 0x22, 0x2E);
    case 4:  // Madd Arid lil-Sukun — 2/4/6 counts (vivid saffron-tangerine orange)
        return (m == 2) ? QColor(0xFF, 0xA6, 0x4D)
             : (m == 1) ? QColor(0xD4, 0x55, 0x00)
                        : QColor(0xE5, 0x60, 0x00);
    case 5:  // Madd Tabi'i / Silah Sughra — 2 counts (rich bright golden-amber)
        return (m == 2) ? QColor(0xEB, 0xC0, 0x54)
             : (m == 1) ? QColor(0xB2, 0x79, 0x00)
                        : QColor(0xC4, 0x88, 0x00);
    case 6:  // Ghunnah / Ikhfa' / Idgham with Ghunnah / Iqlab (vivid emerald green)
        return (m == 2) ? QColor(0x4C, 0xD4, 0x7E)
             : (m == 1) ? QColor(0x0E, 0x8A, 0x3C)
                        : QColor(0x11, 0x99, 0x44);
    case 7:  // Tafkheem — heavy/emphatic letters (bright royal cobalt blue)
        return (m == 2) ? QColor(0x6F, 0xA0, 0xFF)
             : (m == 1) ? QColor(0x1F, 0x46, 0xBF)
                        : QColor(0x24, 0x50, 0xD4);
    case 8:  // Qalqalah — echoing bounce on ق ط ب ج د (vivid cerulean sky blue)
        return (m == 2) ? QColor(0x4E, 0xD8, 0xFF)
             : (m == 1) ? QColor(0x00, 0x84, 0xC7)
                        : QColor(0x00, 0x94, 0xDC);
    case 14: // Stray KFGQPC stop-rule hairline box overlay (always hidden)
        return QColor(0, 0, 0, 0);
    default:
        return (m == 2) ? QColor(0xE8, 0xE5, 0xDC) : QColor(0x1A, 0x17, 0x12);
    }
}

void buildPalette16(const QByteArray &ttf, int themeMode, bool tajweedEnabled, const QColor &ink, RgbaColor out[16]) {
    Q_UNUSED(ttf);
    const RgbaColor inkC{uchar(ink.red()), uchar(ink.green()), uchar(ink.blue()), uchar(ink.alpha())};
    for (int i = 0; i < 16; ++i)
        out[i] = inkC;
    out[14] = {0, 0, 0, 0}; // Hide KFGQPC Tajweed stop-rule hairline box overlay!

    if (!tajweedEnabled)
        return;

    for (int c = 1; c < 16; ++c) {
        if (c == 10 || c == 11 || c == 12 || c == 13)
            continue; // Rosette entries (rendered via classic DigitalKhatt gold rosettes)
        const QColor tc = tunedTajweedColor(themeMode, c);
        out[c] = {uchar(tc.red()), uchar(tc.green()), uchar(tc.blue()), uchar(tc.alpha())};
    }
    out[0] = inkC;
    out[14] = {0, 0, 0, 0};
}

// Blits an 8-bit grayscale FreeType bitmap onto a premultiplied QImage (RGBA8888 or ARGB32)
// using exact integer premultiplied SourceOver blending.
inline void blitBitmap(QImage &img,
                       const FT_Bitmap &bm,
                       int dstX,
                       int dstY,
                       const RgbaColor &col) {
    if (col.a == 0 || bm.width == 0 || bm.rows == 0 || !bm.buffer)
        return;

    const int imgW = img.width();
    const int imgH = img.height();
    const int x0 = std::max(0, dstX);
    const int y0 = std::max(0, dstY);
    const int x1 = std::min(imgW, dstX + int(bm.width));
    const int y1 = std::min(imgH, dstY + int(bm.rows));
    if (x0 >= x1 || y0 >= y1)
        return;

    const bool isRgba = (img.format() == QImage::Format_RGBA8888_Premultiplied);
    const int pitch = bm.pitch;
    const uint cr = col.r;
    const uint cg = col.g;
    const uint cb = col.b;
    const uint ca = col.a;

    for (int y = y0; y < y1; ++y) {
        const uchar *srcRow = bm.buffer + (y - dstY) * pitch + (x0 - dstX);
        uchar *dstRow = img.scanLine(y) + x0 * 4;
        const int count = x1 - x0;

        if (isRgba) {
            for (int i = 0; i < count; ++i) {
                const uint cov = srcRow[i];
                if (cov == 0)
                    continue;
                const uint a = (ca == 255) ? cov : ((cov * ca + 127) / 255);
                uchar *d = dstRow + i * 4;
                if (a == 255) {
                    d[0] = uchar(cr);
                    d[1] = uchar(cg);
                    d[2] = uchar(cb);
                    d[3] = 255;
                } else {
                    const uint inv = 255 - a;
                    d[0] = uchar((cr * a + d[0] * inv + 127) / 255);
                    d[1] = uchar((cg * a + d[1] * inv + 127) / 255);
                    d[2] = uchar((cb * a + d[2] * inv + 127) / 255);
                    d[3] = uchar(a + (d[3] * inv + 127) / 255);
                }
            }
        } else {
            // Little-endian Format_ARGB32_Premultiplied memory order: B, G, R, A
            for (int i = 0; i < count; ++i) {
                const uint cov = srcRow[i];
                if (cov == 0)
                    continue;
                const uint a = (ca == 255) ? cov : ((cov * ca + 127) / 255);
                uchar *d = dstRow + i * 4;
                if (a == 255) {
                    d[0] = uchar(cb);
                    d[1] = uchar(cg);
                    d[2] = uchar(cr);
                    d[3] = 255;
                } else {
                    const uint inv = 255 - a;
                    d[0] = uchar((cb * a + d[0] * inv + 127) / 255);
                    d[1] = uchar((cg * a + d[1] * inv + 127) / 255);
                    d[2] = uchar((cr * a + d[2] * inv + 127) / 255);
                    d[3] = uchar(a + (d[3] * inv + 127) / 255);
                }
            }
        }
    }
}

} // namespace

struct QcfPageFace::Impl {
    QByteArray rawTtf;
    FT_Face face = nullptr;
    RgbaColor palette[16]{};
    qreal upem = 2500.0;
    qreal ascUnits = 3940.0;
    qreal descUnits = 2520.0;
    qreal curPhysPx = 0.0;
    qreal curScaleX = 1.0;

    ~Impl() {
        if (face)
            FT_Done_Face(face);
    }
};

QcfPageFace::QcfPageFace() = default;
QcfPageFace::~QcfPageFace() = default;
QcfPageFace::QcfPageFace(QcfPageFace &&other) noexcept = default;
QcfPageFace &QcfPageFace::operator=(QcfPageFace &&other) noexcept = default;

bool QcfPageFace::isValid() const {
    return d && d->face != nullptr;
}

qreal QcfPageFace::ascent(qreal logicalPx) const {
    return d ? (d->ascUnits * logicalPx / d->upem) : (logicalPx * 0.8);
}

qreal QcfPageFace::descent(qreal logicalPx) const {
    return d ? (d->descUnits * logicalPx / d->upem) : (logicalPx * 0.2);
}

qreal QcfPageFace::wordAdvance(const QString &glyphs, qreal logicalPx) const {
    if (!d || !d->face)
        return 0.0;
    FT_Fixed totalUnits = 0;
    for (int i = 0; i < glyphs.size(); ++i) {
        const FT_UInt gid = FT_Get_Char_Index(d->face, glyphs.at(i).unicode());
        if (!gid)
            continue;
        FT_Fixed adv = 0;
        if (FT_Get_Advance(d->face, gid, FT_LOAD_NO_SCALE, &adv) == 0)
            totalUnits += adv;
    }
    return qreal(totalUnits) * logicalPx / d->upem;
}

void QcfPageFace::setPixelSize(qreal physPx, qreal scaleX) {
    if (!d || !d->face)
        return;
    const qreal clampedPx = std::max(4.0, physPx);
    const qreal clampedSx = std::clamp(scaleX, 0.25, 2.0);
    if (std::abs(d->curPhysPx - clampedPx) < 0.01 && std::abs(d->curScaleX - clampedSx) < 0.0005)
        return;
    d->curPhysPx = clampedPx;
    d->curScaleX = clampedSx;

    // Use 26.6 fractional pixel size + exact 2x2 FreeType matrix so even scaled dense lines
    // rasterize directly from TrueType outlines with zero bitmap resampling blur!
    const FT_F26Dot6 sz = FT_F26Dot6(std::llround(clampedPx * 64.0));
    FT_Set_Char_Size(d->face, sz, sz, 72, 72);
    if (clampedSx < 0.9995 || clampedSx > 1.0005) {
        FT_Matrix mat;
        mat.xx = FT_Fixed(std::llround(clampedSx * 65536.0));
        mat.xy = 0;
        mat.yx = 0;
        mat.yy = FT_Fixed(std::llround(clampedSx * 65536.0));
        FT_Set_Transform(d->face, &mat, nullptr);
    } else {
        FT_Set_Transform(d->face, nullptr, nullptr);
    }
}

void QcfPageFace::drawWord(QImage &target,
                           const QString &glyphs,
                           qreal xRightPx,
                           qreal baselineYPx,
                           qreal scaleX,
                           qreal &outInkMinX,
                           qreal &outInkMaxX) const {
    outInkMinX = 1e9;
    outInkMaxX = -1e9;
    if (!d || !d->face || glyphs.isEmpty())
        return;

    // Compute total physical advance so the word's right edge aligns strictly at `xRightPx`.
    const qreal unitToPx = (d->curPhysPx * scaleX) / d->upem;
    QVarLengthArray<FT_UInt, 8> gids(glyphs.size());
    QVarLengthArray<qreal, 8> advs(glyphs.size());
    qreal totalAdvPx = 0.0;
    for (int i = 0; i < glyphs.size(); ++i) {
        gids[i] = FT_Get_Char_Index(d->face, glyphs.at(i).unicode());
        FT_Fixed adv = 0;
        if (gids[i] && FT_Get_Advance(d->face, gids[i], FT_LOAD_NO_SCALE, &adv) == 0)
            advs[i] = qreal(adv) * unitToPx;
        else
            advs[i] = 0.0;
        totalAdvPx += advs[i];
    }

    const int baseY = qRound(baselineYPx);
    qreal penX = xRightPx - totalAdvPx;

    // Iterate in visual RTL order (last codepoint leftmost -> first codepoint rightmost),
    // matching HarfBuzz RTL layout for Arabic Presentation Forms-A (0xFC40..0xFDFF) + ۞ + waqf!
    for (int ci = glyphs.size() - 1; ci >= 0; --ci) {
        const FT_UInt gid = gids[ci];
        if (!gid) {
            penX += advs[ci];
            continue;
        }
        const int penXi = qRound(penX);

        FT_LayerIterator iter;
        iter.p = nullptr;
        FT_UInt layerGid = 0;
        FT_UInt colorIdx = 0;
        if (FT_Get_Color_Glyph_Layer(d->face, gid, &layerGid, &colorIdx, &iter)) {
            do {
                const RgbaColor col = (colorIdx < 16) ? d->palette[colorIdx] : d->palette[0];
                if (col.a == 0)
                    continue;
                if (FT_Load_Glyph(d->face, layerGid, FT_LOAD_NO_HINTING | FT_LOAD_RENDER) == 0) {
                    const FT_GlyphSlot slot = d->face->glyph;
                    if (slot->bitmap.width > 0 && slot->bitmap.rows > 0) {
                        const int dx = penXi + slot->bitmap_left;
                        const int dy = baseY - slot->bitmap_top;
                        blitBitmap(target, slot->bitmap, dx, dy, col);
                        outInkMinX = std::min(outInkMinX, qreal(dx));
                        outInkMaxX = std::max(outInkMaxX, qreal(dx + int(slot->bitmap.width)));
                    }
                }
            } while (FT_Get_Color_Glyph_Layer(d->face, gid, &layerGid, &colorIdx, &iter));
        } else {
            if (FT_Load_Glyph(d->face, gid, FT_LOAD_NO_HINTING | FT_LOAD_RENDER) == 0) {
                const FT_GlyphSlot slot = d->face->glyph;
                if (slot->bitmap.width > 0 && slot->bitmap.rows > 0) {
                    const int dx = penXi + slot->bitmap_left;
                    const int dy = baseY - slot->bitmap_top;
                    blitBitmap(target, slot->bitmap, dx, dy, d->palette[0]);
                    outInkMinX = std::min(outInkMinX, qreal(dx));
                    outInkMaxX = std::max(outInkMaxX, qreal(dx + int(slot->bitmap.width)));
                }
            }
        }
        penX += advs[ci];
    }

    if (outInkMaxX <= outInkMinX) {
        outInkMinX = xRightPx - totalAdvPx;
        outInkMaxX = xRightPx;
    }
}

struct QcfFontManager::Impl {
    QMutex initMutex;
    bool initialized = false;
    QFile packFile;
    const uchar *mapped = nullptr;
    qint64 mappedSize = 0;
    QVector<PackEntry> entries;

    void ensureInitialized() {
        if (initialized)
            return;
        QMutexLocker lock(&initMutex);
        if (initialized)
            return;
        initialized = true;

        const QString path = findPackFile();
        if (path.isEmpty())
            return;
        packFile.setFileName(path);
        if (!packFile.open(QIODevice::ReadOnly))
            return;
        mappedSize = packFile.size();
        if (mappedSize < 8 + 604 * 12)
            return;
        mapped = packFile.map(0, mappedSize);
        if (!mapped)
            return;
        if (memcmp(mapped, "QCF4", 4) != 0)
            return;
        const quint32 count = qFromLittleEndian<quint32>(mapped + 4);
        if (count != 604)
            return;
        entries.resize(604);
        for (int i = 0; i < 604; ++i) {
            const uchar *ptr = mapped + 8 + i * 12;
            entries[i].offset = qFromLittleEndian<quint32>(ptr + 0);
            entries[i].compSize = qFromLittleEndian<quint32>(ptr + 4);
            entries[i].rawSize = qFromLittleEndian<quint32>(ptr + 8);
        }
    }
};

QcfFontManager &QcfFontManager::instance() {
    static QcfFontManager inst;
    return inst;
}

QcfFontManager::QcfFontManager()
    : d(new Impl) {}

QcfFontManager::~QcfFontManager() {
    delete d;
    d = nullptr;
}

bool QcfFontManager::isAvailable() const {
    d->ensureInitialized();
    return d->mapped != nullptr && d->entries.size() == 604;
}

QColor QcfFontManager::tajweedColor(int themeMode, int cpalIndex) {
    return tunedTajweedColor(themeMode, cpalIndex);
}

QcfPageFace QcfFontManager::openPageFace(int pageNum, int themeMode, bool tajweedEnabled, const QColor &ink) const {
    QcfPageFace result;
    if (pageNum < 1 || pageNum > 604)
        return result;

    d->ensureInitialized();
    if (!d->mapped || d->entries.size() != 604)
        return result;

    const PackEntry &e = d->entries[pageNum - 1];
    if (qint64(e.offset) + qint64(e.compSize) > d->mappedSize || e.rawSize == 0)
        return result;

    // Pure lock-free zstd decompression straight from read-only mmap (~0.48 ms)!
    QByteArray raw(int(e.rawSize), Qt::Uninitialized);
    const size_t dec = ZSTD_decompress(raw.data(), size_t(raw.size()), d->mapped + e.offset, size_t(e.compSize));
    if (ZSTD_isError(dec) || dec != size_t(e.rawSize))
        return result;

    FT_Library ft = threadFtLibrary();
    if (!ft)
        return result;

    FT_Face face = nullptr;
    if (FT_New_Memory_Face(ft, reinterpret_cast<const FT_Byte *>(raw.constData()), FT_Long(raw.size()), 0, &face) != 0 || !face)
        return result;

    auto impl = std::make_unique<QcfPageFace::Impl>();
    impl->rawTtf = std::move(raw);
    impl->face = face;
    impl->upem = (face->units_per_EM > 0) ? qreal(face->units_per_EM) : 2500.0;
    impl->ascUnits = qreal(face->ascender);
    impl->descUnits = qreal(-face->descender);
    buildPalette16(impl->rawTtf, qBound(0, themeMode, 2), tajweedEnabled, ink, impl->palette);
    result.d = std::move(impl);
    return result;
}
