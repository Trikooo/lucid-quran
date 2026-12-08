#include "bookframetextures.h"

#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace BookFrameTextures {
namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstepf(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float srgbToLin(float c) {
    c = clampf(c, 0.0f, 1.0f);
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline float linToSrgb(float c) {
    c = clampf(c, 0.0f, 1.0f);
    return (c <= 0.0031308f) ? (12.92f * c) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
}

struct Vec3 {
    float r, g, b;
};

inline Vec3 mix3(const Vec3 &a, const Vec3 &b, float t) {
    return { lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t) };
}

inline Vec3 colorToLin(const QColor &c) {
    return { srgbToLin(float(c.redF())), srgbToLin(float(c.greenF())), srgbToLin(float(c.blueF())) };
}

inline Vec3 hexToLin(int r, int g, int b) {
    return { srgbToLin(r / 255.0f), srgbToLin(g / 255.0f), srgbToLin(b / 255.0f) };
}

inline uint32_t packPremulRGBA(float linR, float linG, float linB, float alpha, float dither) {
    const float a = clampf(alpha, 0.0f, 1.0f);
    const float sr = clampf(linToSrgb(linR) + dither, 0.0f, 1.0f);
    const float sg = clampf(linToSrgb(linG) + dither, 0.0f, 1.0f);
    const float sb = clampf(linToSrgb(linB) + dither, 0.0f, 1.0f);
    const uint32_t r8 = uint32_t(sr * a * 255.0f + 0.5f);
    const uint32_t g8 = uint32_t(sg * a * 255.0f + 0.5f);
    const uint32_t b8 = uint32_t(sb * a * 255.0f + 0.5f);
    const uint32_t a8 = uint32_t(a * 255.0f + 0.5f);
    return (a8 << 24) | (b8 << 16) | (g8 << 8) | r8;
}

// Fast deterministic PCG-style 2D hash -> [0, 1)
inline uint32_t hash2i(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u ^ uint32_t(y) * 668265263u ^ (seed * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hashFloat(int x, int y, uint32_t seed) {
    return float(hash2i(x, y, seed) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

inline float valueNoise1D(float x, uint32_t seed) {
    const int i0 = int(std::floor(x));
    const float f = x - float(i0);
    const float u = f * f * (3.0f - 2.0f * f);
    return lerpf(hashFloat(i0, 0, seed), hashFloat(i0 + 1, 0, seed), u);
}

inline float valueNoise2D(float x, float y, uint32_t seed) {
    const int x0 = int(std::floor(x));
    const int y0 = int(std::floor(y));
    const float fx = x - float(x0);
    const float fy = y - float(y0);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hashFloat(x0, y0, seed);
    const float b = hashFloat(x0 + 1, y0, seed);
    const float c = hashFloat(x0, y0 + 1, seed);
    const float d = hashFloat(x0 + 1, y0 + 1, seed);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

inline float sdRoundRect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    const float qx = std::abs(px - cx) - (hx - r);
    const float qy = std::abs(py - cy) - (hy - r);
    const float outX = std::max(qx, 0.0f);
    const float outY = std::max(qy, 0.0f);
    return std::hypot(outX, outY) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Authentic fine calfskin / bookbinding leather micro-pebble grain (soft rounded domes,
// NO dark polygonal cracks — closely matching real studio macro bookbinding leather!).
struct LeatherSample {
    float height; // smooth rounded pebble height [0..1]
    float dome;   // soft pebble crest factor [0..1]
};

inline LeatherSample sampleBookLeatherGrain(float lx, float ly, float cellSize) {
    const float invCell = 1.0f / cellSize;
    const float wx = (valueNoise2D(lx * 0.24f, ly * 0.24f, 17u) - 0.5f) * 0.55f;
    const float wy = (valueNoise2D(lx * 0.24f + 31.7f, ly * 0.24f + 19.3f, 29u) - 0.5f) * 0.55f;
    const float gx = lx * invCell + wx;
    const float gy = ly * invCell + wy;
    const int ix = int(std::floor(gx));
    const int iy = int(std::floor(gy));

    float d1 = 9.0f;
    float bestHash = 0.5f;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            const int cx = ix + ox;
            const int cy = iy + oy;
            const uint32_t h = hash2i(cx, cy, 101u);
            const float jx = 0.14f + 0.72f * (float(h & 0xFFFu) / 4096.0f);
            const float jy = 0.14f + 0.72f * (float((h >> 12) & 0xFFFu) / 4096.0f);
            const float dx = float(cx) + jx - gx;
            const float dy = float(cy) + jy - gy;
            const float d = dx * dx + dy * dy;
            if (d < d1) {
                d1 = d;
                bestHash = float((h >> 24) & 0xFFu) / 255.0f;
            }
        }
    }

    // Soft rounded pebble bump (f1 dome without stark Voronoi walls!)
    const float f1 = std::sqrt(d1);
    const float dome = smoothstepf(0.88f, 0.08f, f1) * (0.85f + 0.30f * bestHash);
    // Fine organic micro-grain + subtle natural hide undulation
    const float fine = (valueNoise2D(lx * 1.45f, ly * 1.45f, 0x888u) - 0.5f) * 0.22f;
    const float macro = (valueNoise2D(lx * 0.11f, ly * 0.11f, 0x999u) - 0.5f) * 0.14f;
    return { clampf(dome * 0.85f + fine + macro, 0.0f, 1.15f), clampf(dome, 0.0f, 1.0f) };
}

} // namespace

QImage renderCoverBackdrop(int logicalW,
                           int logicalH,
                           qreal dpr,
                           const QRectF &outerRect,
                           qreal coverRimX,
                           qreal coverRimY,
                           const MushafRenderer::Palette &pal,
                           bool single) {
    const int pw = qMax(16, qRound(logicalW * dpr));
    const int ph = qMax(16, qRound(logicalH * dpr));
    QImage img(pw, ph, QImage::Format_RGBA8888_Premultiplied);
    img.setDevicePixelRatio(dpr);

    const float invDpr = 1.0f / float(dpr);
    const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
    const Vec3 deskOuter = pal.dark ? hexToLin(9, 10, 13)
                                    : (isSepia ? hexToLin(198, 184, 158) : hexToLin(210, 200, 182));
    const Vec3 deskInner = pal.dark ? hexToLin(15, 17, 23)
                                    : (isSepia ? hexToLin(214, 201, 177) : hexToLin(226, 218, 203));
    const Vec3 paperLin = colorToLin(pal.paper);
    const Vec3 shLin = pal.dark ? hexToLin(3, 4, 7) : hexToLin(22, 18, 14);

    // Single-page mode: calm desk + soft feathered flanking shadows around centered page.
    if (single) {
        const float leftW = float(outerRect.left());
        const float rightX = float(outerRect.right());
        const float rightW = std::max(0.0f, float(logicalW) - rightX);
        const float shW = std::min(24.0f, std::max(leftW, rightW));
        const float dropA = pal.dark ? 0.44f : 0.18f;

        for (int y = 0; y < ph; ++y) {
            auto *row = reinterpret_cast<uint32_t *>(img.scanLine(y));
            for (int x = 0; x < pw; ++x) {
                const float lx = (float(x) + 0.5f) * invDpr;
                const float dither = (hashFloat(x, y, 991u) - 0.5f) / 255.0f;
                if (lx >= leftW && lx <= rightX) {
                    row[x] = packPremulRGBA(paperLin.r, paperLin.g, paperLin.b, 1.0f, dither);
                } else {
                    float tDesk = 0.0f;
                    float distOut = 0.0f;
                    if (lx < leftW) {
                        tDesk = leftW > 0.5f ? clampf(lx / leftW, 0.0f, 1.0f) : 1.0f;
                        distOut = leftW - lx;
                    } else {
                        tDesk = rightW > 0.5f ? clampf(1.0f - (lx - rightX) / rightW, 0.0f, 1.0f) : 1.0f;
                        distOut = lx - rightX;
                    }
                    Vec3 c = mix3(deskOuter, deskInner, tDesk);
                    if (shW > 1.0f && distOut < shW) {
                        const float s = 1.0f - distOut / shW;
                        const float a = dropA * s * s + (distOut < 1.2f ? (pal.dark ? 0.30f : 0.11f) : 0.0f);
                        c = mix3(c, shLin, clampf(a, 0.0f, 0.85f));
                    }
                    row[x] = packPremulRGBA(c.r, c.g, c.b, 1.0f, dither);
                }
            }
        }
        return img;
    }

    // Two-page spread: authentic hand-bound royal midnight-navy hardcover with tight 2.4px corners,
    // 45-degree mitered leather turn-in folds, subtle French-groove spine joints at top/bottom center,
    // and ultra-fine organic bookbinding leather grain.
    const float ox = float(outerRect.left());
    const float oy = float(outerRect.top());
    const float ow = float(outerRect.width());
    const float oh = float(outerRect.height());
    const float cx = ox + ow * 0.5f;
    const float cy = oy + oh * 0.5f;
    const float hx = ow * 0.5f;
    const float hy = oh * 0.5f;
    const float cornerR = 2.4f; // crisp real hardcover bookbinding corner (not big UI rounding!)

    const float wellLeft   = ox + float(coverRimX);
    const float wellRight  = ox + ow - float(coverRimX);
    const float wellTop    = oy + float(coverRimY);
    const float wellBottom = oy + oh - float(coverRimY);
    const float wellCx     = (wellLeft + wellRight) * 0.5f;
    const float wellCy     = (wellTop + wellBottom) * 0.5f;
    const float wellHx     = std::max(10.0f, (wellRight - wellLeft) * 0.5f);
    const float wellHy     = std::max(10.0f, (wellBottom - wellTop) * 0.5f);

    // Safe interior skip box (strictly hidden behind open pages)
    const float skipMarginX = float(coverRimX) + float(kMaxStackW) + 8.0f;
    const float skipMarginY = float(coverRimY) + 18.0f;
    const int skipX0 = qBound(0, int((ox + skipMarginX) * dpr), pw);
    const int skipX1 = qBound(0, int((ox + ow - skipMarginX) * dpr), pw);
    const int skipY0 = qBound(0, int((oy + skipMarginY) * dpr), ph);
    const int skipY1 = qBound(0, int((oy + oh - skipMarginY) * dpr), ph);

    // Palette (linear space) — deep royal midnight-navy Mushaf leather matching Lucid Quran's signature dark blue
    const Vec3 leatherBase  = pal.dark ? hexToLin(20, 26, 38)  : hexToLin(24, 35, 54);
    const Vec3 leatherCrest = pal.dark ? hexToLin(28, 36, 52)  : hexToLin(34, 48, 72);
    const Vec3 leatherCrev  = pal.dark ? hexToLin(14, 18, 28)  : hexToLin(17, 25, 40);
    const Vec3 keyLightBase = pal.dark ? hexToLin(215, 224, 240) : hexToLin(248, 245, 238);
    const Vec3 ambTint      = pal.dark ? hexToLin(26, 34, 48)  : hexToLin(36, 48, 70);

    // Unified 3D directional light vector + Kelvin tint from BookLighting
    const BookLighting::Config lcfg = pal.lightingConfig();
    const BookLighting::Vec3 L = BookLighting::lightVector(lcfg);
    const BookLighting::ColorMul kt = BookLighting::temperatureTint(lcfg.temperatureK);
    const Vec3 keyLight = {
        keyLightBase.r * kt.r * clampf(lcfg.directIntensity, 0.5f, 1.5f),
        keyLightBase.g * kt.g * clampf(lcfg.directIntensity, 0.5f, 1.5f),
        keyLightBase.b * kt.b * clampf(lcfg.directIntensity, 0.5f, 1.5f)
    };
    const float lxDir = L.x, lyDir = L.y, lzDir = L.z;
    const float hLen = std::sqrt(lxDir * lxDir + lyDir * lyDir + (lzDir + 1.0f) * (lzDir + 1.0f));
    const float hxDir = lxDir / hLen, hyDir = lyDir / hLen, hzDir = (lzDir + 1.0f) / hLen;
    // Directional desk cast shadow offset scales physically with light elevation (-L.xy / L.z)
    const float projScale = clampf(9.5f / std::max(0.28f, lzDir), 5.0f, 28.0f);
    const float shOffX = -lxDir * projScale;
    const float shOffY = -lyDir * projScale;
    const float deskPenumbra = lerpf(2.8f, 34.0f, clampf(lcfg.shadowSoftness, 0.0f, 1.0f));

    // Spine joint half-width (where rigid boards end and flexible spine bridges between them)
    constexpr float kSpineJointX = 24.0f;

    // Pass 1: scalar height field ONLY on visible border pixels
    const float cellSize = 1.65f; // ultra-fine real calfskin/morocco micro-pebble (~3.3 physical px at 2x)
    const float bevelW = 3.2f;

    std::vector<float> H(size_t(pw) * size_t(ph), 0.0f);
    std::vector<float> D(size_t(pw) * size_t(ph), 0.5f);
    std::vector<float> M(size_t(pw) * size_t(ph), 0.0f); // miter/joint crease darkening

    auto boardSdfAt = [&](float lx, float ly) -> float {
        // Subtle 1.8px inward step across the flexible center spine bridge (|lx - cx| < kSpineJointX)
        const float dxSpine = std::abs(lx - cx);
        const float spineInset = 1.8f * smoothstepf(kSpineJointX + 3.0f, kSpineJointX - 2.5f, dxSpine);
        return sdRoundRect(lx, ly, cx, cy, hx, hy - spineInset, cornerR);
    };

    for (int y = 0; y < ph; ++y) {
        const float ly = (float(y) + 0.5f) * invDpr;
        const bool inSkipY = (y >= skipY0 && y < skipY1);
        for (int x = 0; x < pw; ++x) {
            if (inSkipY && x >= skipX0 && x < skipX1) {
                x = skipX1 - 1;
                continue;
            }
            const float lx = (float(x) + 0.5f) * invDpr;
            const float sdOut = boardSdfAt(lx, ly);
            if (sdOut > 2.5f)
                continue;

            const float dOut = std::max(0.0f, -sdOut);
            const LeatherSample g = sampleBookLeatherGrain(lx, ly, cellSize);

            // Crisp outer board wrap bevel (catches subtle edge highlight just like reference top_left.png!)
            const float bev = smoothstepf(0.0f, bevelW, dOut);

            // 45-degree mitered leather turn-in fold at all 4 corners!
            const float dCornerX = std::min(std::abs(lx - ox), std::abs(lx - (ox + ow)));
            const float dCornerY = std::min(std::abs(ly - oy), std::abs(ly - (oy + oh)));
            float miterH = 0.0f;
            float miterAO = 0.0f;
            if (dCornerX < 16.0f && dCornerY < 16.0f) {
                const float diagDist = dCornerX - dCornerY; // 0 along exact 45° miter seam
                const float seamEnv = smoothstepf(1.5f, 3.8f, dCornerX + dCornerY)
                                    * smoothstepf(22.0f, 10.0f, dCornerX + dCornerY);
                // Raised overlap step + delicate folded leather crease right on the 45° diagonal
                const float foldStep = smoothstepf(-1.2f, 1.2f, diagDist) * 0.28f;
                const float foldCrease = std::exp(-(diagDist * diagDist) / 0.72f);
                miterH = (foldStep - 0.34f * foldCrease) * seamEnv;
                miterAO = 0.28f * foldCrease * seamEnv;
            }

            // Subtle French-groove spine joint ridges flanking the center spine bridge (top & bottom)
            const float dxSpine = std::abs(lx - cx);
            const float nearTopBot = smoothstepf(14.0f, 0.0f, std::min(std::abs(ly - oy), std::abs(ly - (oy + oh))));
            const float jointRidge = std::exp(-std::pow((dxSpine - kSpineJointX) / 2.6f, 2.0f)) * nearTopBot;
            const float jointGroove = std::exp(-std::pow((dxSpine - (kSpineJointX - 3.0f)) / 1.8f, 2.0f)) * nearTopBot;

            const float hVal = g.height * 0.24f
                             + 1.35f * bev
                             + miterH
                             + 0.42f * jointRidge
                             - 0.36f * jointGroove;

            const size_t idx = size_t(y) * size_t(pw) + size_t(x);
            H[idx] = hVal;
            D[idx] = g.dome;
            M[idx] = clampf(miterAO + 0.24f * jointGroove, 0.0f, 0.45f);
        }
    }

    // Pass 2: normal-mapped matte-satin navy leather shading + soft desk drop shadows
    const float leftDeskW = ox;
    const float rightDeskX = ox + ow;
    const float rightDeskW = std::max(0.0f, float(logicalW) - rightDeskX);
    const float bumpStrength = 0.58f;
    const uint32_t interiorPacked = packPremulRGBA(leatherCrev.r, leatherCrev.g, leatherCrev.b, 1.0f, 0.0f);

    for (int y = 0; y < ph; ++y) {
        const float ly = (float(y) + 0.5f) * invDpr;
        const bool inSkipY = (y >= skipY0 && y < skipY1);
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(y));
        const int yPrev = std::max(0, y - 1);
        const int yNext = std::min(ph - 1, y + 1);

        for (int x = 0; x < pw; ++x) {
            if (inSkipY && x >= skipX0 && x < skipX1) {
                std::fill(row + skipX0, row + skipX1, interiorPacked);
                x = skipX1 - 1;
                continue;
            }

            const float lx = (float(x) + 0.5f) * invDpr;
            const float dither = (hashFloat(x, y, 991u) - 0.5f) / 255.0f;
            const float bookU = (lx - ox) / std::max(1.0f, ow);
            const float bookV = (ly - oy) / std::max(1.0f, oh);
            const BookLighting::ColorMul ch = BookLighting::evalChiaroscuroColorMul(
                bookU, bookV, lcfg, pal.dark, isSepia);
            // Convert sRGB chiaroscuro multiplier to linear light space for seamless page-to-cover match!
            const float chLinR = ch.r * ch.r;
            const float chLinG = ch.g * ch.g;
            const float chLinB = ch.b * ch.b;

            Vec3 deskCol = deskInner;
            if (lx < ox && leftDeskW > 0.5f) {
                deskCol = mix3(deskOuter, deskInner, clampf(lx / leftDeskW, 0.0f, 1.0f));
            } else if (lx > rightDeskX && rightDeskW > 0.5f) {
                deskCol = mix3(deskInner, deskOuter, clampf((lx - rightDeskX) / rightDeskW, 0.0f, 1.0f));
            } else {
                deskCol = mix3(deskOuter, shLin, pal.dark ? 0.80f : 0.72f);
            }
            if (lcfg.chiaroscuro) {
                deskCol = { deskCol.r * chLinR, deskCol.g * chLinG, deskCol.b * chLinB };
            }

            const float sdOut = boardSdfAt(lx, ly);
            const float boardCov = smoothstepf(0.65f, -0.65f, sdOut);

            if (boardCov < 0.999f) {
                const float dDesk = std::max(0.0f, sdOut);
                // Directional cast shadow shifted opposite to light vector L (crisp umbra + soft penumbra)
                const float sdCast = boardSdfAt(lx - shOffX, ly - shOffY);
                const float castUmbra = smoothstepf(deskPenumbra, -2.0f, sdCast) * (pal.dark ? 0.65f : 0.44f);
                const float umbra = std::exp(-dDesk / std::max(2.0f, deskPenumbra * 0.35f)) * (pal.dark ? 0.55f : 0.30f);
                const float penum = std::exp(-dDesk / std::max(8.0f, deskPenumbra * 1.45f)) * (pal.dark ? 0.30f : 0.14f);
                deskCol = mix3(deskCol, shLin, clampf(std::max(castUmbra, umbra + penum), 0.0f, 0.90f));
            }

            if (boardCov <= 0.001f) {
                row[x] = packPremulRGBA(deskCol.r, deskCol.g, deskCol.b, 1.0f, dither);
                continue;
            }

            const int xPrev = std::max(0, x - 1);
            const int xNext = std::min(pw - 1, x + 1);
            const size_t idx = size_t(y) * size_t(pw) + size_t(x);

            const float gx = H[size_t(y) * size_t(pw) + size_t(xNext)] - H[size_t(y) * size_t(pw) + size_t(xPrev)];
            const float gy = H[size_t(yNext) * size_t(pw) + size_t(x)] - H[size_t(yPrev) * size_t(pw) + size_t(x)];
            const float nx0 = -gx * bumpStrength;
            const float ny0 = -gy * bumpStrength;
            const float invN = 1.0f / std::sqrt(nx0 * nx0 + ny0 * ny0 + 1.0f);
            const float nx = nx0 * invN, ny = ny0 * invN, nz = invN;

            const float dome = D[idx];
            const float creaseDark = M[idx];

            Vec3 albedo = mix3(leatherCrev, mix3(leatherBase, leatherCrest, dome), 0.38f + 0.62f * dome);

            const float f0 = 0.036f;
            const float rough = clampf(lerpf(0.80f, 0.56f, dome), 0.45f, 0.85f);

            // Continuous navy leather beneath pages with soft natural page-block cast shadow (no black cutout!)
            const float sdWell = sdRoundRect(lx, ly, wellCx, wellCy, wellHx, wellHy, 1.5f);
            float ao = (0.90f + 0.10f * dome) * (1.0f - creaseDark);
            if (sdWell < 3.5f) {
                ao *= lerpf(0.76f, 1.0f, smoothstepf(-2.5f, 3.5f, sdWell));
            }

            const float ndotl = std::max(0.0f, nx * lxDir + ny * lyDir + nz * lzDir);
            const float ndoth = std::max(0.0f, nx * hxDir + ny * hyDir + nz * hzDir);
            const float ndotv = std::max(0.0f, nz);

            const float shininess = clampf(2.0f / (rough * rough * rough * rough) - 2.0f, 8.0f, 36.0f);
            const float fresPow = std::pow(1.0f - ndotv, 5.0f);
            const float specNorm = ((shininess + 8.0f) / 25.1327f) * std::pow(ndoth, shininess) * ao;
            const float rim = 0.045f * std::pow(1.0f - ndotv, 4.0f) * ao;

            const float diffTerm = 0.76f * ndotl * (0.78f + 0.22f * ao);
            const float ambScale = pal.dark ? 0.46f : 0.42f;

            Vec3 col;
            col.r = (albedo.r * (ambTint.r * ambScale * ao + keyLight.r * diffTerm)
                  + keyLight.r * (specNorm * (f0 + (1.0f - f0) * fresPow) + rim)) * chLinR;
            col.g = (albedo.g * (ambTint.g * ambScale * ao + keyLight.g * diffTerm)
                  + keyLight.g * (specNorm * (f0 + (1.0f - f0) * fresPow) + rim)) * chLinG;
            col.b = (albedo.b * (ambTint.b * ambScale * ao + keyLight.b * diffTerm)
                  + keyLight.b * (specNorm * (f0 + (1.0f - f0) * fresPow) + rim)) * chLinB;

            col = mix3(deskCol, col, boardCov);
            row[x] = packPremulRGBA(col.r, col.g, col.b, 1.0f, dither);
        }
    }

    return img;
}

QImage renderForeEdgeStack(bool isLeft,
                           qreal maxStackW,
                           qreal leafH,
                           qreal dpr,
                           const MushafRenderer::Palette &pal) {
    const int pw = qMax(8, qRound(maxStackW * dpr));
    const int ph = qMax(16, qRound(leafH * dpr));
    QImage img(pw, ph, QImage::Format_RGBA8888_Premultiplied);
    img.setDevicePixelRatio(dpr);

    const float invDpr = 1.0f / float(dpr);
    const float wLog = float(maxStackW);
    const float hLog = float(leafH);

    // Non-uniform fanned sheet intervals along depthLog in [0, wLog] matching real photographed
    // fore-edge stacks (top_left.png, top_right.png, bot_left.png): distinct crisp sunlit sheets
    // with subtle organic thickness jitter and 6-leaf signature groupings!
    constexpr int kLeavesPerSig = 6;
    const float baseLeafLog = 1.48f; // ~3.0 physical px at 2x Retina
    std::vector<float> edgePos;
    edgePos.reserve(32);
    edgePos.push_back(0.0f);
    int k = 0;
    const uint32_t sideSeed = isLeft ? 0x1337u : 0x7331u;
    while (edgePos.back() < wLog + 3.0f) {
        const float r = hashFloat(k, 0, sideSeed) - 0.5f;
        float step = baseLeafLog * (1.0f + 0.44f * r);
        if (k > 0 && (k % kLeavesPerSig) == 0)
            step *= 1.16f;
        edgePos.push_back(edgePos.back() + std::max(0.95f, step));
        ++k;
    }

    const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
    const Vec3 openPaper = colorToLin(pal.paper);
    const Vec3 sheetLit  = pal.dark ? hexToLin(42, 46, 56)  : (isSepia ? hexToLin(238, 226, 202) : hexToLin(246, 239, 224));
    const Vec3 crevice   = pal.dark ? hexToLin(20, 23, 30)  : (isSepia ? hexToLin(192, 174, 146) : hexToLin(204, 192, 170));
    const Vec3 sigGroove = pal.dark ? hexToLin(14, 16, 22)  : (isSepia ? hexToLin(170, 150, 122) : hexToLin(184, 170, 146));
    const Vec3 boardSh   = pal.dark ? hexToLin(10, 12, 18)  : (isSepia ? hexToLin(142, 124, 98)  : hexToLin(156, 142, 120));

    // Exact perspective taper matching the restrained early-peak S-wave outer corner height:
    // - Starts DEAD FLUSH at edgeDipAt(0) = 10.5 * 0.40 = 4.20px top / 9.5 * 0.40 = 3.80px bottom
    // - Top fans down smoothly to 10.4px at the deepest sheet resting on the cover board.
    // - Bottom fans up smoothly to 7.8px (natural top-down reading perspective).
    constexpr float kTopStart = 4.20f;
    constexpr float kTopEnd   = 10.4f;
    constexpr float kBotStart = 3.80f;
    constexpr float kBotEnd   = 7.8f;

    // Unified directional lighting on the fanned fore-edge stack:
    // The stack facing the light (e.g. left stack when L.x < 0) catches warm direct raking light,
    // while the far stack sits in deeper sculptural shadow — matching ref_book.jpeg!
    const BookLighting::Config lcfg = pal.lightingConfig();
    const BookLighting::Vec3 L = BookLighting::lightVector(lcfg);
    const BookLighting::ColorMul kt = BookLighting::temperatureTint(lcfg.temperatureK);
    const float ktLinR = lerpf(1.0f, kt.r * kt.r, pal.dark ? 0.45f : 0.72f);
    const float ktLinG = lerpf(1.0f, kt.g * kt.g, pal.dark ? 0.45f : 0.72f);
    const float ktLinB = lerpf(1.0f, kt.b * kt.b, pal.dark ? 0.45f : 0.72f);
    // Outward normal of the stepped fore-edge slope: left stack tilts left (-0.52, 0, 0.85), right tilts right (+0.52, 0, 0.85)
    const float stackNx = isLeft ? -0.52f : 0.52f;
    const float stackNz = 0.854f;
    const float stackNdotL = std::max(0.0f, stackNx * L.x + stackNz * L.z);
    const float flatNdotL = std::max(0.18f, L.z);
    const float ambW = clampf(lcfg.ambientFill, 0.15f, 0.85f);
    const float dirStackMul = clampf(ambW + (1.0f - ambW) * lcfg.directIntensity * (stackNdotL / flatNdotL), 0.36f, 1.26f);
    const float stackBookU = isLeft ? 0.025f : 0.975f;

    for (int y = 0; y < ph; ++y) {
        const float ly = (float(y) + 0.5f) * invDpr;
        const float bookV = 0.03f + 0.94f * clampf(ly / std::max(1.0f, hLog), 0.0f, 1.0f);
        const BookLighting::ColorMul ch = BookLighting::evalChiaroscuroColorMul(
            stackBookU, bookV, lcfg, pal.dark, isSepia);
        const float chLinR = ch.r * ch.r;
        const float chLinG = ch.g * ch.g;
        const float chLinB = ch.b * ch.b;
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(y));

        for (int x = 0; x < pw; ++x) {
            const float lx = (float(x) + 0.5f) * invDpr;
            const float depth = isLeft ? (wLog - lx) : lx;
            const float t = clampf(depth / std::max(1.0f, wLog), 0.0f, 1.0f);

            // Crisp fanned perspective silhouette with subtle per-sheet micro-step!
            const float topCut = lerpf(kTopStart, kTopEnd, std::pow(t, 0.90f));
            const float botCut = hLog - lerpf(kBotStart, kBotEnd, std::pow(t, 0.92f));
            const float covTop = smoothstepf(topCut - 0.55f, topCut + 0.55f, ly);
            const float covBot = smoothstepf(botCut + 0.55f, botCut - 0.55f, ly);
            const float cov = covTop * covBot;
            if (cov <= 0.001f) {
                row[x] = 0u;
                continue;
            }

            // Whisper-subtle vertical humidity cockling
            const float cockle = (valueNoise1D(ly * 0.020f + depth * 0.16f, sideSeed ^ 0x555u) - 0.5f) * 0.52f;
            const float dWarped = std::max(0.0f, depth + cockle);

            auto it = std::upper_bound(edgePos.begin(), edgePos.end(), dWarped);
            int idx = int(it - edgePos.begin()) - 1;
            idx = std::max(0, std::min(idx, int(edgePos.size()) - 2));
            const float u = clampf((dWarped - edgePos[size_t(idx)]) / std::max(0.1f, edgePos[size_t(idx + 1)] - edgePos[size_t(idx)]), 0.0f, 1.0f);

            // Distinct sunlit sheet face + crisp warm inter-sheet line
            const float sheetFace = smoothstepf(0.0f, 0.22f, u) * smoothstepf(1.0f, 0.78f, u);
            const float sheetVar = 1.0f + 0.055f * (hashFloat(idx, 1, sideSeed) - 0.5f);

            const int sigIdx = idx / kLeavesPerSig;
            const float phi = (float(idx % kLeavesPerSig) + u) / float(kLeavesPerSig);
            const float sigArch = 1.0f + 0.04f * std::sin(kPi * phi);
            const float sigTone = 1.0f + 0.038f * (hashFloat(sigIdx, 7, sideSeed) - 0.5f);
            const bool atSigBoundary = (idx > 0 && (idx % kLeavesPerSig) == 0 && u < 0.30f);

            Vec3 col = mix3(atSigBoundary ? sigGroove : crevice, sheetLit, sheetFace);

            // Delicate top-page shadow right at depth=0..1.5px (like reference top_right.png:
            // crisp paper edge resting on Sheet #2 without looking like thick cardboard!)
            const float firstEdgeSh = 1.0f - (pal.dark ? 0.18f : 0.10f) * std::exp(-depth / 1.1f);
            if (depth < 0.85f) {
                col = mix3(openPaper, col, smoothstepf(0.0f, 0.85f, depth));
            }

            // Gentle curved depth shading from open leaf down toward the cover board
            const float aoDepth = 1.0f - 0.24f * std::pow(t, 1.35f)
                                - 0.22f * std::exp(-std::pow((1.0f - t) / 0.16f, 2.0f));

            // Fine isotropic cotton paper micro-grain + subtle vertical deckle fiber
            const float deckle = (valueNoise2D(depth * 0.9f, ly * 0.22f, sideSeed ^ 0x333u) - 0.5f) * 0.038f;
            const float pulp = (hashFloat(x, y, sideSeed ^ 0x777u) - 0.5f) * 0.022f;

            // Subtle board-overhang shadow at the very top/bottom edge of the stack
            const float endDist = std::min(ly - topCut, botCut - ly);
            const float endAO = 1.0f - 0.12f * std::exp(-std::max(0.0f, endDist) / 7.5f);

            const float mod = clampf(sheetVar * sigArch * sigTone * aoDepth * endAO * firstEdgeSh + deckle + pulp, 0.18f, 1.16f);
            col = { col.r * mod, col.g * mod, col.b * mod };

            // Deepest sheets blend gently into cover-board contact shadow
            col = mix3(col, boardSh, smoothstepf(0.86f, 1.0f, t) * 0.45f);

            // Apply physical directional stack illumination + unified chiaroscuro shaft!
            // Linear space: dirStackMul^2 roughly matches sRGB visual contrast cleanly.
            const float dirLin = dirStackMul * dirStackMul;
            col = { col.r * dirLin * ktLinR * chLinR,
                    col.g * dirLin * ktLinG * chLinG,
                    col.b * dirLin * ktLinB * chLinB };

            const float dither = (hashFloat(x, y, 0xAA1u) - 0.5f) / 255.0f;
            row[x] = packPremulRGBA(col.r, col.g, col.b, cov, dither);
        }
    }

    return img;
}

QImage renderCurvedEdgeOverlay(bool isTop,
                               qreal innerW,
                               qreal leafW,
                               qreal dpr,
                               const MushafRenderer::Palette &pal) {
    const float scale = clampf(float(dpr), 1.5f, 2.5f);
    const int pw = qMax(32, qRound(innerW * scale));
    const int ph = qMax(16, qRound(kEdgeOverlayH * scale));
    QImage img(pw, ph, QImage::Format_RGBA8888_Premultiplied);
    img.setDevicePixelRatio(scale);

    const float invScale = 1.0f / scale;
    const float spineX = float(leafW);
    const float edgeY = isTop ? float(kEdgeCoverPad) : float(kEdgeOverlayH - kEdgeCoverPad);
    const float dirY = isTop ? 1.0f : -1.0f; // points INWARD toward page text

    // Because baseLeftNode & baseRightNode themselves have exact curved edgeDipAt() geometry,
    // the REAL normal-mapped royal navy leather shows through 100% unmodified behind the entire
    // curved page silhouette! This overlay strictly renders:
    //   1) Soft natural cast shadow hugging the curved page edge onto the real leather board,
    //   2) Deep recessed center spine hollow + tone-on-tone woven navy cloth headband (|dxSpine| < 36px).
    const Vec3 hollowCol  = pal.dark ? hexToLin(6, 8, 13)   : hexToLin(9, 13, 22);
    const Vec3 edgeShCol  = pal.dark ? hexToLin(4, 5, 8)    : hexToLin(7, 10, 17);

    // Understated tone-on-tone woven navy cloth headband matching reference top_spine.png
    const Vec3 bandDark   = pal.dark ? hexToLin(13, 18, 28) : hexToLin(16, 24, 39);
    const Vec3 bandWeave  = pal.dark ? hexToLin(28, 38, 56) : hexToLin(36, 50, 74);

    for (int py = 0; py < ph; ++py) {
        const float ly = (float(py) + 0.5f) * invScale;
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(py));

        for (int px = 0; px < pw; ++px) {
            const float lx = (float(px) + 0.5f) * invScale;
            const float dip = float(edgeDipAt(lx, leafW, isTop));
            const float yCurve = edgeY + dirY * dip;

            // Signed distance OUTWARD from the curved page edge (>0 = outside page, <0 = inside page)
            const float outD = (yCurve - ly) * dirY;

            // Strictly transparent inside the open page — ZERO seam on the first page!
            if (outD < -0.50f) {
                row[px] = 0u;
                continue;
            }

            const float dxSpine = std::abs(lx - spineX);
            Vec3 col = edgeShCol;
            float alpha = 0.0f;

            // Layer 1: Tight soft cast shadow immediately outside the curved page edge onto the real navy leather
            if (outD >= -0.45f && outD < 4.5f) {
                const float shA = smoothstepf(-0.45f, 0.35f, outD)
                                * std::exp(-std::max(0.0f, outD) / 1.55f)
                                * (pal.dark ? 0.54f : (isTop ? 0.38f : 0.48f));
                if (shA > 0.002f) {
                    col = edgeShCol;
                    alpha = shA;
                }
            }

            // Layer 2: Recessed dark center spine hollow + woven navy cloth headband strictly near center spine
            // (smoothly feathered to 0 outside |dxSpine| > 36px so ZERO seam on the real leather board!)
            if (dxSpine < 36.0f && outD > -0.4f) {
                const float spineXEnv = smoothstepf(36.0f, 16.0f, dxSpine);
                const float hollowReach = dip + 1.8f;
                const float covOuter = smoothstepf(-0.40f, 0.45f, outD);
                const float covTopBound = smoothstepf(hollowReach + 0.6f, hollowReach - 0.6f, outD);
                const float hMask = covOuter * covTopBound * spineXEnv * 0.88f;
                if (hMask > 0.002f) {
                    Vec3 hCol = hollowCol;

                    // Subtle woven dark-navy cloth headband tucked inside the spine hollow (|dxSpine| < 22px)
                    if (dxSpine < 22.0f && outD > 0.4f && outD < 4.4f) {
                        const float bandXMask = smoothstepf(22.0f, 15.0f, dxSpine);
                        const float bandY = (outD - 0.6f) / 3.4f;
                        const float bandYMask = smoothstepf(-0.12f, 0.20f, bandY) * smoothstepf(1.05f, 0.72f, bandY);
                        const float bm = bandXMask * bandYMask;
                        if (bm > 0.01f) {
                            const float weave = 0.5f + 0.5f * std::sin(lx * 2.1f * kPi) * std::sin(bandY * 2.4f * kPi);
                            const float cyl = 0.52f + 0.48f * std::sin(clampf(bandY, 0.0f, 1.0f) * kPi);
                            Vec3 bCol = mix3(bandDark, bandWeave, weave);
                            bCol = { bCol.r * cyl, bCol.g * cyl, bCol.b * cyl };
                            hCol = mix3(hCol, bCol, bm * 0.92f);
                        }
                    }

                    col = mix3(col, hCol, hMask);
                    alpha = std::max(alpha, hMask);
                }
            }

            if (alpha <= 0.002f) {
                row[px] = 0u;
            } else {
                const float dither = (hashFloat(px, py, 0xCC3u) - 0.5f) / 255.0f;
                row[px] = packPremulRGBA(col.r, col.g, col.b, alpha, dither);
            }
        }
    }

    return img;
}

} // namespace BookFrameTextures
