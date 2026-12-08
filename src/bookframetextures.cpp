#include "bookframetextures.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace BookFrameTextures {
namespace {

constexpr float kPi = 3.14159265359f;

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstepf(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline uint32_t pcgHash(uint32_t v) {
    const uint32_t s = v * 747796405u + 2891336453u;
    const uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

inline uint32_t hash2D(int x, int y, uint32_t seed) {
    return pcgHash(static_cast<uint32_t>(x) * 374761393u
                 ^ static_cast<uint32_t>(y) * 668265261u ^ seed);
}

inline float hashFloat(int x, int y, uint32_t seed) {
    return float(hash2D(x, y, seed) >> 8) * (1.0f / 16777216.0f);
}

inline float valueNoise1D(float x, uint32_t seed) {
    const int i = int(std::floor(x));
    const float f = x - float(i);
    const float u = f * f * (3.0f - 2.0f * f);
    return lerpf(hashFloat(i, 0, seed), hashFloat(i + 1, 0, seed), u);
}

inline float valueNoise2D(float x, float y, uint32_t seed) {
    const int ix = int(std::floor(x));
    const int iy = int(std::floor(y));
    const float fx = x - float(ix);
    const float fy = y - float(iy);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hashFloat(ix,     iy,     seed);
    const float b = hashFloat(ix + 1, iy,     seed);
    const float c = hashFloat(ix,     iy + 1, seed);
    const float d = hashFloat(ix + 1, iy + 1, seed);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

struct Vec3 {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};

inline float srgbToLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline float linToSrgb(float c) {
    c = clampf(c, 0.0f, 1.0f);
    return (c <= 0.0031308f) ? (12.92f * c) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
}

inline Vec3 colorToLin(const QColor &c) {
    return { srgbToLin(float(c.redF())), srgbToLin(float(c.greenF())), srgbToLin(float(c.blueF())) };
}

inline Vec3 hexToLin(uint8_t r, uint8_t g, uint8_t b) {
    return { srgbToLin(r / 255.0f), srgbToLin(g / 255.0f), srgbToLin(b / 255.0f) };
}

inline Vec3 mix3(const Vec3 &a, const Vec3 &b, float t) {
    return { lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t) };
}

inline uint32_t packPremulRGBA(float rLin, float gLin, float bLin, float alpha, float dither) {
    const float a = clampf(alpha, 0.0f, 1.0f);
    const uint8_t R = uint8_t(clampf(std::round((linToSrgb(rLin) + dither) * a * 255.0f), 0.0f, 255.0f));
    const uint8_t G = uint8_t(clampf(std::round((linToSrgb(gLin) + dither) * a * 255.0f), 0.0f, 255.0f));
    const uint8_t B = uint8_t(clampf(std::round((linToSrgb(bLin) + dither) * a * 255.0f), 0.0f, 255.0f));
    const uint8_t A = uint8_t(clampf(std::round(a * 255.0f), 0.0f, 255.0f));
    // Format_RGBA8888_Premultiplied memory order: R, G, B, A (little-endian uint32)
    return uint32_t(R) | (uint32_t(G) << 8) | (uint32_t(B) << 16) | (uint32_t(A) << 24);
}

inline float sdRoundRect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    const float qx = std::abs(px - cx) - (hx - r);
    const float qy = std::abs(py - cy) - (hy - r);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::hypot(ox, oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Fast 3x3 domain-warped Worley cellular pebble grain (returns pebble height & crease edge).
struct LeatherSample {
    float height;
    float edge;
};

inline LeatherSample sampleMoroccoGrain(float lx, float ly, float cellSize) {
    const float wx = (valueNoise2D(lx * 0.055f, ly * 0.055f, 0x101u) - 0.5f) * 0.30f;
    const float wy = (valueNoise2D(lx * 0.055f + 17.3f, ly * 0.055f + 9.1f, 0x202u) - 0.5f) * 0.30f;
    const float px = lx / cellSize + wx;
    const float py = ly / cellSize + wy;
    const int ix = int(std::floor(px));
    const int iy = int(std::floor(py));

    float d1 = 1e9f;
    float d2 = 1e9f;
    float bestCellHash = 0.5f;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int cx = ix + dx;
            const int cy = iy + dy;
            const uint32_t h = hash2D(cx, cy, 0x5A828999u);
            const float rx = float(h & 0xFFFu) * (1.0f / 4096.0f);
            const float ry = float((h >> 12u) & 0xFFFu) * (1.0f / 4096.0f);
            const float fx = float(cx) + 0.09f + 0.82f * rx;
            const float fy = float(cy) + 0.09f + 0.82f * ry;
            const float vx = fx - px;
            const float vy = fy - py;
            const float d = vx * vx + vy * vy;
            if (d < d1) {
                d2 = d1;
                d1 = d;
                bestCellHash = float((h >> 24u) & 0xFFu) * (1.0f / 255.0f);
            } else if (d < d2) {
                d2 = d;
            }
        }
    }

    const float f1 = std::sqrt(d1);
    const float f2 = std::sqrt(d2);
    const float edge = clampf(f2 - f1, 0.0f, 1.0f);
    const float dome = smoothstepf(0.0f, 0.24f, edge)
                     * (0.78f + 0.22f * std::pow(std::max(0.0f, 1.0f - f1), 1.3f));
    const float cellVar = 0.92f + 0.16f * bestCellHash;
    const float micro = (valueNoise2D(lx * (2.2f / cellSize), ly * (2.2f / cellSize), 0x888u) - 0.5f) * 0.10f;
    const float macro = (valueNoise2D(lx * (0.18f / cellSize), ly * (0.18f / cellSize), 0x999u) - 0.5f) * 0.14f;
    return { clampf(dome * cellVar + micro + macro, 0.0f, 1.2f), edge };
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
    const Vec3 shLin = pal.dark ? hexToLin(3, 4, 7) : hexToLin(28, 19, 10);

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

    // Two-page spread: photorealistic Moroccan pebbled leather hardcover board!
    const float ox = float(outerRect.left());
    const float oy = float(outerRect.top());
    const float ow = float(outerRect.width());
    const float oh = float(outerRect.height());
    const float cx = ox + ow * 0.5f;
    const float cy = oy + oh * 0.5f;
    const float hx = ow * 0.5f;
    const float hy = oh * 0.5f;
    const float cornerR = 10.0f;

    // Inner recessed well where the 600-page block rests inside the cover board
    const float wellLeft   = ox + float(coverRimX);
    const float wellRight  = ox + ow - float(coverRimX);
    const float wellTop    = oy + float(coverRimY);
    const float wellBottom = oy + oh - float(coverRimY);
    const float wellCx     = (wellLeft + wellRight) * 0.5f;
    const float wellCy     = (wellTop + wellBottom) * 0.5f;
    const float wellHx     = std::max(10.0f, (wellRight - wellLeft) * 0.5f);
    const float wellHy     = std::max(10.0f, (wellBottom - wellTop) * 0.5f);

    // Safe interior skip box (strictly inside the pages so we never waste CPU on hidden pixels)
    const float skipMarginX = float(coverRimX) + float(kMaxStackW) + 8.0f;
    const float skipMarginY = float(coverRimY) + 18.0f;
    const int skipX0 = qBound(0, int((ox + skipMarginX) * dpr), pw);
    const int skipX1 = qBound(0, int((ox + ow - skipMarginX) * dpr), pw);
    const int skipY0 = qBound(0, int((oy + skipMarginY) * dpr), ph);
    const int skipY1 = qBound(0, int((oy + oh - skipMarginY) * dpr), ph);

    // Palette (linear space) — deep royal midnight-navy Mushaf leather matching Lucid Quran's signature dark blue
    const Vec3 leatherBase  = pal.dark ? hexToLin(20, 26, 38)  : hexToLin(24, 34, 52);
    const Vec3 leatherCrest = pal.dark ? hexToLin(28, 36, 52)  : hexToLin(34, 46, 68);
    const Vec3 leatherCrev  = pal.dark ? hexToLin(13, 17, 26)  : hexToLin(16, 23, 37);
    const Vec3 leatherBurn  = pal.dark ? hexToLin(32, 41, 58)  : hexToLin(39, 53, 78);
    const Vec3 keyLight     = pal.dark ? hexToLin(215, 224, 240) : hexToLin(246, 244, 238);
    const Vec3 ambTint      = pal.dark ? hexToLin(26, 34, 48)  : hexToLin(34, 45, 66);
    // Deep recessed navy leather turn-in / inner board shadow (matches renderCurvedEdgeOverlay::hollowCol identically!)
    const Vec3 wellDark     = pal.dark ? hexToLin(7, 9, 14)    : hexToLin(11, 16, 25);

    // Light vectors (overhead top-left reading lamp)
    constexpr float lxDir = -0.45f, lyDir = -0.60f, lzDir = 0.6614f;
    const float hLen = std::sqrt(lxDir * lxDir + lyDir * lyDir + (lzDir + 1.0f) * (lzDir + 1.0f));
    const float hxDir = lxDir / hLen, hyDir = lyDir / hLen, hzDir = (lzDir + 1.0f) / hLen;

    // Pass 1: compute scalar height field & metadata ONLY on visible border pixels
    const float cellSize = 2.8f; // fine, quiet leather grain
    const float bevelW = 4.2f;

    // Sparse border evaluation: store height in a flat buffer (fast L1/L2 friendly)
    std::vector<float> H(size_t(pw) * size_t(ph), 0.0f);
    std::vector<float> E(size_t(pw) * size_t(ph), 1.0f);
    std::vector<float> C(size_t(pw) * size_t(ph), 0.0f);

    for (int y = 0; y < ph; ++y) {
        const float ly = (float(y) + 0.5f) * invDpr;
        const bool inSkipY = (y >= skipY0 && y < skipY1);
        for (int x = 0; x < pw; ++x) {
            if (inSkipY && x >= skipX0 && x < skipX1) {
                x = skipX1 - 1;
                continue;
            }
            const float lx = (float(x) + 0.5f) * invDpr;
            const float sdOut = sdRoundRect(lx, ly, cx, cy, hx, hy, cornerR);
            if (sdOut > 2.5f)
                continue; // Outside board (desk + drop shadow handled in pass 2)

            const float dOut = std::max(0.0f, -sdOut);
            const LeatherSample g = sampleMoroccoGrain(lx, ly, cellSize);

            // Outer board bevel height
            const float bev = smoothstepf(0.0f, bevelW, dOut);

            // Corner burnishing mask (smoother, waxier on all 4 rounded corners)
            const float dCornerX = std::min(std::abs(lx - ox), std::abs(lx - (ox + ow)));
            const float dCornerY = std::min(std::abs(ly - oy), std::abs(ly - (oy + oh)));
            const float dCorner = std::hypot(dCornerX, dCornerY);
            const float burn = smoothstepf(26.0f, 4.0f, dCorner)
                             * (0.65f + 0.35f * valueNoise2D(lx * 0.08f, ly * 0.08f, 0x711u));

            const float grainAmp = 1.0f - 0.35f * burn;
            const float hVal = g.height * 0.20f * grainAmp
                             + 1.6f * bev;

            const size_t idx = size_t(y) * size_t(pw) + size_t(x);
            H[idx] = hVal;
            E[idx] = g.edge;
            C[idx] = burn;
        }
    }

    // Pass 2: calm matte-satin leather shading + desk drop shadows
    const float leftDeskW = ox;
    const float rightDeskX = ox + ow;
    const float rightDeskW = std::max(0.0f, float(logicalW) - rightDeskX);
    const float bumpStrength = 0.42f;
    const uint32_t interiorPacked = packPremulRGBA(wellDark.r, wellDark.g, wellDark.b, 1.0f, 0.0f);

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

            // Compute calm desk background color (used outside the rounded hardcover board)
            Vec3 deskCol = deskInner;
            if (lx < ox && leftDeskW > 0.5f) {
                deskCol = mix3(deskOuter, deskInner, clampf(lx / leftDeskW, 0.0f, 1.0f));
            } else if (lx > rightDeskX && rightDeskW > 0.5f) {
                deskCol = mix3(deskInner, deskOuter, clampf((lx - rightDeskX) / rightDeskW, 0.0f, 1.0f));
            } else {
                // Behind rounded corners on full-bleed displays: dark desk corner shadow
                deskCol = mix3(deskOuter, shLin, pal.dark ? 0.55f : 0.35f);
            }

            const float sdOut = sdRoundRect(lx, ly, cx, cy, hx, hy, cornerR);
            const float boardCov = smoothstepf(0.65f, -0.65f, sdOut);

            // Two-stage desk drop shadow outside the rounded hardcover board
            if (boardCov < 0.999f) {
                const float dDesk = std::max(0.0f, sdOut);
                const float umbra = std::exp(-dDesk / 4.5f) * (pal.dark ? 0.58f : 0.34f);
                const float penum = std::exp(-dDesk / 22.0f) * (pal.dark ? 0.34f : 0.16f);
                deskCol = mix3(deskCol, shLin, clampf(umbra + penum, 0.0f, 0.88f));
            }

            if (boardCov <= 0.001f) {
                row[x] = packPremulRGBA(deskCol.r, deskCol.g, deskCol.b, 1.0f, dither);
                continue;
            }

            // Continuous royal navy leather extending seamlessly beneath the fore-edge stacks and
            // curved page corners (only a gentle natural ambient shadow under the page block — never black!).
            const float sdWell = sdRoundRect(lx, ly, wellCx, wellCy, wellHx, wellHy, 2.5f);

            const int xPrev = std::max(0, x - 1);
            const int xNext = std::min(pw - 1, x + 1);
            const size_t idx = size_t(y) * size_t(pw) + size_t(x);

            const float gx = H[size_t(y) * size_t(pw) + size_t(xNext)] - H[size_t(y) * size_t(pw) + size_t(xPrev)];
            const float gy = H[size_t(yNext) * size_t(pw) + size_t(x)] - H[size_t(yPrev) * size_t(pw) + size_t(x)];
            const float nx0 = -gx * bumpStrength;
            const float ny0 = -gy * bumpStrength;
            const float invN = 1.0f / std::sqrt(nx0 * nx0 + ny0 * ny0 + 1.0f);
            const float nx = nx0 * invN, ny = ny0 * invN, nz = invN;

            const float edge = E[idx];
            const float burn = C[idx];
            const float crest = smoothstepf(0.10f, 0.60f, edge);

            Vec3 albedo = mix3(leatherCrev, mix3(leatherBase, leatherCrest, crest), smoothstepf(0.0f, 0.25f, edge));
            albedo = mix3(albedo, leatherBurn, 0.20f * burn);

            // Soft matte-satin dielectric leather (quiet, low-glare so it never distracts from reading)
            const float f0r = 0.032f, f0g = 0.032f, f0b = 0.032f;
            const float rough = clampf(lerpf(0.84f, 0.62f, crest) - 0.08f * burn, 0.48f, 0.88f);

            // Gentle crevice AO + soft cast shadow from the page block resting on the navy leather board
            float ao = lerpf(0.88f, 1.0f, smoothstepf(0.0f, 0.24f, edge));
            if (sdWell < 3.0f) {
                ao *= lerpf(0.78f, 1.0f, smoothstepf(-3.0f, 3.0f, sdWell));
            }

            const float ndotl = std::max(0.0f, nx * lxDir + ny * lyDir + nz * lzDir);
            const float ndoth = std::max(0.0f, nx * hxDir + ny * hyDir + nz * hzDir);
            const float ndotv = std::max(0.0f, nz);

            const float shininess = clampf(2.0f / (rough * rough * rough * rough) - 2.0f, 8.0f, 44.0f);
            const float fresPow = std::pow(1.0f - ndotv, 5.0f);
            const float specNorm = ((shininess + 8.0f) / 25.1327f) * std::pow(ndoth, shininess) * ao;
            const float rim = 0.055f * std::pow(1.0f - ndotv, 4.0f) * ao;

            const float diffTerm = 0.78f * ndotl * (0.75f + 0.25f * ao);
            const float ambScale = pal.dark ? 0.46f : 0.40f;

            Vec3 col;
            col.r = albedo.r * (ambTint.r * ambScale * ao + keyLight.r * diffTerm)
                  + keyLight.r * (specNorm * (f0r + (1.0f - f0r) * fresPow) + rim);
            col.g = albedo.g * (ambTint.g * ambScale * ao + keyLight.g * diffTerm)
                  + keyLight.g * (specNorm * (f0g + (1.0f - f0g) * fresPow) + rim);
            col.b = albedo.b * (ambTint.b * ambScale * ao + keyLight.b * diffTerm)
                  + keyLight.b * (specNorm * (f0b + (1.0f - f0b) * fresPow) + rim);

            // Anti-aliased composite over desk at the outer rounded board edge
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

    // Precompute deterministic non-uniform sheet intervals along depth axis depthLog in [0, wLog]
    // depthLog = 0 at the top active open sheet, depthLog = wLog at the deepest sheet on the cover board.
    constexpr int kLeavesPerSig = 6;
    const float baseLeafLog = 1.35f; // ~2.7 physical px at 2x DPR (crisp, zero Moire!)
    std::vector<float> edgePos;
    edgePos.reserve(32);
    edgePos.push_back(-0.45f);
    int k = 0;
    const uint32_t sideSeed = isLeft ? 0x1337u : 0x7331u;
    while (edgePos.back() < wLog + 3.0f) {
        const float r = hashFloat(k, 0, sideSeed) - 0.5f;
        float step = baseLeafLog * (1.0f + 0.50f * r); // +-25% organic sheet jitter
        if (k > 0 && (k % kLeavesPerSig) == 0)
            step *= 1.18f; // slight signature gathering gap
        edgePos.push_back(edgePos.back() + std::max(0.85f, step));
        ++k;
    }

            const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
    const Vec3 openPaper = colorToLin(pal.paper);
    const Vec3 midFace   = pal.dark ? hexToLin(34, 38, 46)  : (isSepia ? hexToLin(228, 214, 188) : hexToLin(237, 228, 210));
    const Vec3 crevice   = pal.dark ? hexToLin(18, 20, 26)  : (isSepia ? hexToLin(188, 168, 138) : hexToLin(200, 186, 162));
    const Vec3 sigGroove = pal.dark ? hexToLin(13, 15, 20)  : (isSepia ? hexToLin(166, 144, 114) : hexToLin(180, 164, 138));
    const Vec3 boardSh   = pal.dark ? hexToLin(9, 10, 14)   : (isSepia ? hexToLin(138, 116, 86)  : hexToLin(152, 134, 108));

    // Graceful outer-corner continuation: top active sheet starts at edgeDipAt(0) = 7.0px
    // and curves gently to 9.2px across the stack (matching the page's tangent slope — no protruding beak!).
    constexpr float kTopStart = 7.0f;
    constexpr float kTopEnd   = 9.2f;
    constexpr float kBotStart = 6.5f;
    constexpr float kBotEnd   = 8.7f;

    for (int y = 0; y < ph; ++y) {
        const float ly = (float(y) + 0.5f) * invDpr;
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(y));

        for (int x = 0; x < pw; ++x) {
            const float lx = (float(x) + 0.5f) * invDpr;
            // Depth from top active sheet (0) outward to cover board (wLog)
            const float depth = isLeft ? (wLog - lx) : lx;
            const float t = clampf(depth / std::max(1.0f, wLog), 0.0f, 1.0f);

            // Smooth tangent-matched top & bottom silhouette clipping (smooth 1px AA)
            const float topCut = lerpf(kTopStart, kTopEnd, std::pow(t, 1.35f));
            const float botCut = hLog - lerpf(kBotStart, kBotEnd, std::pow(t, 1.35f));
            const float covTop = smoothstepf(topCut - 0.65f, topCut + 0.65f, ly);
            const float covBot = smoothstepf(botCut + 0.65f, botCut - 0.65f, ly);
            const float cov = covTop * covBot;
            if (cov <= 0.001f) {
                row[x] = 0u;
                continue;
            }

            // Subtle vertical humidity cockling (+-0.38 logical px wave)
            const float cockle = (valueNoise1D(ly * 0.022f + depth * 0.17f, sideSeed ^ 0x555u) - 0.5f) * 0.72f;
            const float dWarped = std::max(0.0f, depth + cockle);

            // Locate sheet interval k
            auto it = std::upper_bound(edgePos.begin(), edgePos.end(), dWarped);
            int idx = int(it - edgePos.begin()) - 1;
            idx = std::max(0, std::min(idx, int(edgePos.size()) - 2));
            const float u = clampf((dWarped - edgePos[size_t(idx)]) / std::max(0.1f, edgePos[size_t(idx + 1)] - edgePos[size_t(idx)]), 0.0f, 1.0f);

            // Individual sheet face vs inter-sheet crevice
            const float sheetFace = smoothstepf(0.0f, 0.24f, u) * smoothstepf(1.0f, 0.76f, u);
            const float sheetVar = 1.0f + 0.065f * (hashFloat(idx, 1, sideSeed) - 0.5f);

            // Signature / quire grouping (every 6 visible sheets)
            const int sigIdx = idx / kLeavesPerSig;
            const float phi = (float(idx % kLeavesPerSig) + u) / float(kLeavesPerSig);
            const float sigArch = 1.0f + 0.05f * std::sin(kPi * phi);
            const float sigTone = 1.0f + 0.045f * (hashFloat(sigIdx, 7, sideSeed) - 0.5f);
            const bool atSigBoundary = (idx > 0 && (idx % kLeavesPerSig) == 0 && u < 0.32f);

            Vec3 col = mix3(atSigBoundary ? sigGroove : crevice, midFace, sheetFace);

            // Seamless join with the active open page at depth=0: Sheet #1 belongs to the exact
            // same paper block (100% openPaper at depth=0, flowing naturally into the first sheet edge).
            const float pageBlend = std::exp(-depth / 1.4f);
            col = mix3(col, openPaper, pageBlend);

            // Curved ambient occlusion from top sheet down into recessed hardcover board shadow
            const float aoDepth = 1.0f - 0.30f * std::pow(t, 1.35f)
                                - 0.26f * std::exp(-std::pow((1.0f - t) / 0.17f, 2.0f));

            // Anisotropic vertical deckle paper-fiber grain + subtle micro-pulp speckle
            const float deckle = (valueNoise2D(depth * 0.9f, ly * 0.20f, sideSeed ^ 0x333u) - 0.5f) * 0.045f;
            const float pulp = (hashFloat(x, y, sideSeed ^ 0x777u) - 0.5f) * 0.025f;

            // Head & tail board-square overhang shadow
            const float endDist = std::min(ly - topCut, botCut - ly);
            const float endAO = 1.0f - 0.15f * std::exp(-std::max(0.0f, endDist) / 9.0f);

            const float mod = clampf(sheetVar * sigArch * sigTone * aoDepth * endAO + deckle + pulp, 0.18f, 1.18f);
            col = { col.r * mod, col.g * mod, col.b * mod };

            // Deepest 14% blends smoothly toward warm board-contact shadow
            col = mix3(col, boardSh, smoothstepf(0.84f, 1.0f, t) * 0.55f);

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

    const bool isSepia = !pal.dark && pal.paper.lightness() < 235;
    // Matching shaded royal navy leather behind outer curved corners; deepens into recessed spine hollow at center
    const Vec3 boardNavy  = pal.dark ? hexToLin(20, 26, 38) : hexToLin(25, 35, 53);
    const Vec3 boardCrest = pal.dark ? hexToLin(27, 35, 50) : hexToLin(34, 46, 68);
    const Vec3 hollowCol  = pal.dark ? hexToLin(7, 9, 14)   : hexToLin(11, 16, 25);
    const Vec3 openPaper  = colorToLin(pal.paper);
    const Vec3 rimLight  = pal.dark ? hexToLin(38, 42, 52) : (isSepia ? hexToLin(234, 222, 200) : hexToLin(244, 237, 224));
    const Vec3 rimDark   = pal.dark ? hexToLin(26, 29, 37) : (isSepia ? hexToLin(206, 190, 164) : hexToLin(218, 206, 186));
    const Vec3 rimCrease = pal.dark ? hexToLin(14, 16, 22) : (isSepia ? hexToLin(168, 150, 122) : hexToLin(182, 168, 146));

    // Refined heritage woven silk headband (midnight-navy & muted antique gold matching Lucid Quran)
    const Vec3 bandGold  = pal.dark ? hexToLin(132, 112, 72) : hexToLin(176, 148, 94);
    const Vec3 bandSilk  = pal.dark ? hexToLin(24, 38, 60)   : hexToLin(28, 44, 72);

    for (int py = 0; py < ph; ++py) {
        const float ly = (float(py) + 0.5f) * invScale;
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(py));

        for (int px = 0; px < pw; ++px) {
            const float lx = (float(px) + 0.5f) * invScale;
            const float dip = float(edgeDipAt(lx, leafW, isTop));
            const float yCurve = edgeY + dirY * dip;

            // Signed distance OUTWARD from the curved page edge (>0 = outside page, <0 = inside page)
            const float outD = (yCurve - ly) * dirY;

            // 1. Inside the open page itself: strictly transparent (except a subtle 1px lip highlight!)
            if (outD < -1.2f) {
                row[px] = 0u;
                continue;
            }

            // Distance from center spine (for spine hollow & woven silk headband)
            const float dxSpine = std::abs(lx - spineX);
            const float uSpine = clampf(1.0f - dxSpine / 86.0f, 0.0f, 1.0f);
            const float spineEnv = uSpine * uSpine * (0.35f + 0.65f * uSpine);

            // Delicate head/tail page-block thickness (2.2px max across arch, tapering smoothly
            // all the way to 0.0px at the outer fore-edge corner so zero overhanging lip or seam!)
            const float dxOuter = (lx < spineX) ? lx : (float(innerW) - lx);
            const float outerTaper = smoothstepf(0.0f, 38.0f, dxOuter);
            const float rimThick = lerpf(0.0f, lerpf(2.2f, 2.5f, spineEnv), outerTaper);

            Vec3 col = hollowCol;
            float alpha = 0.0f;

            // Layer A: Continuous shaded royal navy leather behind outer curved corners,
            // smoothly deepening into the recessed dark spine hollow only at the center spine!
            const float hollowReach = 0.8f + 2.4f * spineEnv;
            const float covOuter = smoothstepf(-0.45f, 0.55f, outD);
            const float covTopBound = smoothstepf(dip + hollowReach + 0.6f, dip + hollowReach - 0.5f, outD);
            if (dip > 0.20f) {
                const float hollowMask = covOuter * covTopBound * smoothstepf(0.15f, 1.2f, dip);
                if (hollowMask > 0.001f) {
                    const LeatherSample lg = sampleMoroccoGrain(lx, ly, 2.8f);
                    const float lCrest = smoothstepf(0.10f, 0.58f, lg.edge);
                    Vec3 lCol = mix3(boardNavy, boardCrest, lCrest * 0.72f);
                    // Subtle soft cast shadow hugging the curved paper edge
                    const float edgeShadow = 0.76f + 0.24f * smoothstepf(0.0f, 4.5f, outD);
                    lCol = { lCol.r * edgeShadow, lCol.g * edgeShadow, lCol.b * edgeShadow };
                    // Deepen cleanly into the recessed spine hollow ONLY near the center spine
                    const float spineHollowT = smoothstepf(0.12f, 0.72f, spineEnv);
                    const Vec3 hCol = { hollowCol.r * (0.72f + 0.28f * (1.0f - spineEnv)),
                                        hollowCol.g * (0.72f + 0.28f * (1.0f - spineEnv)),
                                        hollowCol.b * (0.72f + 0.28f * (1.0f - spineEnv)) };
                    col = mix3(lCol, hCol, spineHollowT);
                    alpha = hollowMask;
                }
            }

            // Layer B: Woven silk headband tucked deeply inside the center spine hollow (|dx| < 24px)
            if (dxSpine < 24.0f && outD > rimThick - 0.3f && outD < rimThick + 3.0f) {
                const float bandXMask = smoothstepf(24.0f, 16.0f, dxSpine);
                const float bandY = (outD - rimThick) / 2.8f; // [0..1] across headband thickness
                const float bandYMask = smoothstepf(-0.15f, 0.18f, bandY) * smoothstepf(1.05f, 0.72f, bandY);
                const float bm = bandXMask * bandYMask;
                if (bm > 0.01f) {
                    // Fine diagonal woven silk bead pattern shaded cylindrically inside the hollow shadow
                    const float weave = std::sin((lx * 1.15f + bandY * 2.1f) * kPi);
                    const float bead = 0.5f + 0.5f * weave;
                    Vec3 bCol = mix3(bandSilk, bandGold, smoothstepf(0.28f, 0.72f, bead));
                    const float cylLit = 0.42f + 0.58f * std::sin(clampf(bandY, 0.0f, 1.0f) * kPi);
                    const float hollowShadow = 0.52f + 0.48f * clampf(dxSpine / 22.0f, 0.0f, 1.0f);
                    const float bShade = cylLit * hollowShadow;
                    bCol = { bCol.r * bShade, bCol.g * bShade, bCol.b * bShade };
                    col = mix3(col, bCol, bm);
                    alpha = std::max(alpha, bm);
                }
            }

            // Layer C: Whisper-soft curved head/tail page-block thickness (outD in [0, rimThick])
            // Starts smoothly from openPaper at outD=0 so there is ZERO thick seam on the first page!
            if (rimThick > 0.25f && outD > -0.5f && outD < rimThick + 0.6f) {
                const float rCov = smoothstepf(-0.45f, 0.45f, outD)
                                 * smoothstepf(rimThick + 0.45f, rimThick - 0.45f, outD);
                if (rCov > 0.001f) {
                    const float rt = clampf(outD / std::max(0.5f, rimThick), 0.0f, 1.0f);
                    const float stripe = 0.5f + 0.5f * std::sin(rt * 2.2f * 2.0f * kPi);
                    Vec3 rCol = mix3(rimDark, rimLight, 0.45f + 0.55f * stripe);
                    rCol = mix3(openPaper, rCol, smoothstepf(0.0f, 0.35f, rt));
                    rCol = mix3(rCol, rimCrease, clampf(rt * 0.48f + spineEnv * 0.28f, 0.0f, 0.72f));
                    col = mix3(col, rCol, rCov);
                    alpha = std::max(alpha, rCov);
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
