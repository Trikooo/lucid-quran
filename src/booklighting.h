#pragma once

#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BookLighting {

// 5 quick cardinal light presets (also map cleanly onto the 360-degree Light Dome).
enum Direction {
    TopLeft  = 0, // Iconic studio window angle matching the reference book
    Left     = 1, // Dramatic low side-raking light from the left
    Top      = 2, // Balanced overhead skylight
    Right    = 3, // Dramatic low side-raking light from the right
    TopRight = 4  // Mirror studio window angle from the upper right
};

struct Vec3 {
    float x, y, z;
};

struct ColorMul {
    float r, g, b;
};

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstepf(float e0, float e1, float x) {
    const float denom = e1 - e0;
    if (std::fabs(denom) < 1e-6f)
        return (x >= e1) ? 1.0f : 0.0f;
    const float t = clampf((x - e0) / denom, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void presetAngles(int direction, float &azimuthDeg, float &elevationDeg) {
    switch (direction) {
    case Left:     azimuthDeg = 186.0f; elevationDeg = 30.0f; break;
    case Top:      azimuthDeg = 270.0f; elevationDeg = 55.0f; break;
    case Right:    azimuthDeg = 354.0f; elevationDeg = 30.0f; break;
    case TopRight: azimuthDeg = 324.0f; elevationDeg = 32.5f; break;
    case TopLeft:
    default:       azimuthDeg = 216.0f; elevationDeg = 32.5f; break;
    }
}

struct Config {
    int direction = TopLeft;
    float azimuthDeg = 216.0f;      // [0..360): 0=Right, 90=Bottom, 180=Left, 270=Top
    float elevationDeg = 32.5f;     // [12..85]: 12=dramatic low grazing, 85=overhead
    float temperatureK = 4900.0f;   // [2500..9000] Kelvin
    float directIntensity = 1.00f;  // [0.40..1.60] Key light strength
    float ambientFill = 0.54f;      // [0.15..0.85] Room ambient shadow floor
    float shadowSoftness = 1.00f;   // [0.00..1.00] 0=razor crisp, 1=soft diffused
    float shadowWarmth = 1.00f;     // [0.00..1.60] 0=cool neutral grey, 1=natural warm multi-bounce parchment
    float spineDepth = 1.50f;       // [0.00..1.80] 3D arch curvature & relief scale
    float creaseDarkness = 0.26f;   // [0.00..1.00] Center stitched gutter V-cavity depth
    float interPageBounce = 0.95f;  // [0.00..1.60] Warm radiosity bounce into shadowed slope
    bool chiaroscuro = false;       // Dramatic window sunlight shaft toggle
    float beamContrast = 0.70f;     // [0.00..1.00] Shadow-vs-sun contrast of chiaroscuro
    float beamWidth = 0.23f;        // [0.08..0.65] Half-width of sunlit shaft
    float beamSoftness = 0.01f;     // [0.01..0.32] Penumbra edge blur of sunlit shaft
    float beamOffset = 0.00f;       // [-0.55..0.55] Slide sunbeam across the spread
    float paperGrain = 0.40f;       // [0.00..1.00] 3D paper fiber texture depth
    float paperSheen = 1.00f;       // [0.00..2.00] Subtle matte velvet sheen on arched paper

    uint64_t hashKey() const {
        uint64_t h = 14695981039346656037ULL;
        auto mix = [&](int32_t v) {
            h ^= static_cast<uint64_t>(static_cast<uint32_t>(v));
            h *= 1099511628211ULL;
        };
        mix(int32_t(std::lround(azimuthDeg * 10.0f)));
        mix(int32_t(std::lround(elevationDeg * 10.0f)));
        mix(int32_t(std::lround(temperatureK)));
        mix(int32_t(std::lround(directIntensity * 200.0f)));
        mix(int32_t(std::lround(ambientFill * 200.0f)));
        mix(int32_t(std::lround(shadowSoftness * 200.0f)));
        mix(int32_t(std::lround(shadowWarmth * 200.0f)));
        mix(int32_t(std::lround(spineDepth * 200.0f)));
        mix(int32_t(std::lround(creaseDarkness * 200.0f)));
        mix(int32_t(std::lround(interPageBounce * 200.0f)));
        mix(chiaroscuro ? 1 : 0);
        mix(int32_t(std::lround(beamContrast * 200.0f)));
        mix(int32_t(std::lround(beamWidth * 400.0f)));
        mix(int32_t(std::lround(beamSoftness * 400.0f)));
        mix(int32_t(std::lround(beamOffset * 200.0f)));
        mix(int32_t(std::lround(paperGrain * 200.0f)));
        mix(int32_t(std::lround(paperSheen * 200.0f)));
        return h;
    }

    bool operator==(const Config &o) const {
        return hashKey() == o.hashKey();
    }
};

// Unified 3D unit directional light vector L (points FROM surface TOWARD the light source)
// in book screen coordinates: +X right, +Y down, +Z out of screen toward reader.
inline Vec3 lightVector(const Config &cfg) {
    constexpr float kDegToRad = 0.017453292519943295f;
    const float az = cfg.azimuthDeg * kDegToRad;
    const float el = clampf(cfg.elevationDeg, 8.0f, 88.0f) * kDegToRad;
    const float cosEl = std::cos(el);
    return { cosEl * std::cos(az), cosEl * std::sin(az), std::sin(el) };
}

inline Vec3 lightVector(int direction) {
    Config c;
    presetAngles(direction, c.azimuthDeg, c.elevationDeg);
    return lightVector(c);
}

// Physically inspired Kelvin color temperature multiplier normalized at 5200K = (1, 1, 1),
// luminance-preserving so shifting warmth never darkens or blows out the page!
inline ColorMul temperatureTint(float kelvin) {
    auto rawBlackbody = [](float k) -> ColorMul {
        const float temp = clampf(k, 1800.0f, 12000.0f) / 100.0f;
        float r, g, b;
        if (temp <= 66.0f) {
            r = 255.0f;
            g = 99.4708025861f * std::log(std::max(1.0f, temp)) - 161.1195681661f;
            b = (temp <= 19.0f) ? 0.0f : (138.5177312231f * std::log(temp - 10.0f) - 305.0447927307f);
        } else {
            r = 329.698727446f * std::pow(temp - 60.0f, -0.1332047592f);
            g = 288.1221695283f * std::pow(temp - 60.0f, -0.0755148492f);
            b = 255.0f;
        }
        return { clampf(r / 255.0f, 0.1f, 1.0f),
                 clampf(g / 255.0f, 0.1f, 1.0f),
                 clampf(b / 255.0f, 0.1f, 1.0f) };
    };
    const ColorMul cur = rawBlackbody(kelvin);
    const ColorMul ref = rawBlackbody(5200.0f);
    // Relative tint vs neutral 5200K, softened slightly (62% chroma) so paper stays natural & readable
    float rr = lerpf(1.0f, cur.r / ref.r, 0.62f);
    float gg = lerpf(1.0f, cur.g / ref.g, 0.62f);
    float bb = lerpf(1.0f, cur.b / ref.b, 0.62f);
    const float luma = 0.2126f * rr + 0.7152f * gg + 0.0722f * bb;
    if (luma > 1e-4f) {
        rr /= luma;
        gg /= luma;
        bb /= luma;
    }
    return { clampf(rr, 0.78f, 1.24f), clampf(gg, 0.86f, 1.12f), clampf(bb, 0.68f, 1.28f) };
}

// Physical 3D open-book page arch height z(u) in logical-height units,
// where u in [-1, 1] spans the full open spread (u = 0 at sewn spine, -1 left outer edge, +1 right outer edge).
inline float pageArchHeight(float u, float stackAsym = 0.0f, float spineDepth = 1.0f) {
    const float s = clampf(std::fabs(u), 0.0f, 1.0f);
    const float sideLift = (u < 0.0f) ? (1.0f - 0.14f * stackAsym) : (1.0f + 0.14f * stackAsym);
    const float rise = 1.0f - std::exp(-s / 0.095f);
    const float settle = 1.0f - 0.24f * smoothstepf(0.24f, 0.96f, s);
    return 0.118f * clampf(spineDepth, 0.0f, 2.0f) * sideLift * std::pow(rise, 1.12f) * settle;
}

// Analytic slope dz/du of pageArchHeight(u) via tight central difference.
inline float pageArchSlope(float u, float stackAsym = 0.0f, float spineDepth = 1.0f) {
    constexpr float eps = 0.0025f;
    const float u0 = clampf(u - eps, -1.0f, 1.0f);
    const float u1 = clampf(u + eps, -1.0f, 1.0f);
    return (pageArchHeight(u1, stackAsym, spineDepth) - pageArchHeight(u0, stackAsym, spineDepth))
         / std::max(1e-4f, u1 - u0);
}

// True 1D height-field raymarch horizon shadow at position u in [-1, 1] along light L.
// shadowSoftness in [0..1] controls penumbra softness (0 = razor-crisp spotlight, 1 = soft overcast).
inline float evalSpineCastShadow(float u,
                                 const Vec3 &L,
                                 float stackAsym = 0.0f,
                                 float spineDepth = 1.0f,
                                 float shadowSoftness = 0.45f) {
    if (std::fabs(L.x) < 0.03f || spineDepth < 0.01f)
        return 1.0f;

    const float z0 = pageArchHeight(u, stackAsym, spineDepth);
    const float stepDir = (L.x > 0.0f) ? 1.0f : -1.0f;
    const float raySlope = (L.z / std::fabs(L.x)) * 0.46f;
    const float soft = clampf(shadowSoftness, 0.0f, 1.0f);
    // Larger light source size widens the horizon penumbra and softens maximum umbra depth
    const float softScale = lerpf(0.18f, 4.20f, soft);
    const float maxShadowDepth = lerpf(1.00f, 0.68f, soft);

    float maxOcc = 0.0f;
    for (int i = 1; i <= 14; ++i) {
        const float dist = 0.007f * float(i) + 0.0018f * float(i * i);
        const float us = u + stepDir * dist;
        if (us < -1.0f || us > 1.0f)
            break;
        const float zs = pageArchHeight(us, stackAsym, spineDepth);
        const float rayZ = z0 + raySlope * dist;
        const float penum = std::max(0.0025f, (0.014f + 0.12f * dist) * softScale);
        const float occ = (zs - rayZ) / penum;
        if (occ > maxOcc)
            maxOcc = occ;
    }
    return 1.0f - clampf(maxOcc, 0.0f, 1.0f) * maxShadowDepth;
}

// Dramatic chiaroscuro window sunlight shaft factor in [0, 1] at unified book coordinates
// (bookU, bookV) where [0..1] x [0..1] spans the outer hardcover board (and extends smoothly onto desk).
// Smoothly rotates 360 degrees to follow cfg.azimuthDeg!
inline float evalChiaroscuroBeam(float bookU, float bookV, const Config &cfg) {
    constexpr float kDegToRad = 0.017453292519943295f;
    const float az = cfg.azimuthDeg * kDegToRad;
    // Direction light TRAVELS across the book = opposite of vector toward light source
    const float tx = -std::cos(az);
    const float ty = -std::sin(az);
    const float cx = 0.50f;
    const float cy = 0.49f;

    const float du = bookU - cx;
    const float dv = bookV - cy;
    // Signed perpendicular coordinate across beam (beamOffset slides the sunlit shaft!)
    const float perpSigned = du * (-ty) + dv * tx - cfg.beamOffset;
    const float perp = std::fabs(perpSigned);
    const float along = clampf(du * tx + dv * ty + 0.65f, 0.0f, 1.5f);
    const float softMul = lerpf(0.32f, 1.85f, clampf(cfg.shadowSoftness, 0.0f, 1.0f));
    const float baseSoft = std::max(0.006f, cfg.beamSoftness);
    const float penumbra = (baseSoft + 0.055f * along) * (0.45f + 0.55f * softMul);
    const float halfW = clampf(cfg.beamWidth, 0.06f, 0.85f);
    return smoothstepf(halfW + penumbra, halfW - penumbra, perp);
}

// Exact RGB multipliers for room shadow (beam=0) vs direct sunlit shaft (beam=1).
// Shared between CPU page rendering and real-time GPU curl lighting so flat & curled pages match 1:1.
inline void evalChiaroscuroEndpoints(const Config &cfg, bool dark, bool isSepia, ColorMul &shOut, ColorMul &sunOut) {
    if (!cfg.chiaroscuro || cfg.beamContrast <= 0.002f) {
        shOut = { 1.0f, 1.0f, 1.0f };
        sunOut = { 1.0f, 1.0f, 1.0f };
        return;
    }

    const float c = clampf(cfg.beamContrast, 0.0f, 1.0f);
    const ColorMul kt = temperatureTint(cfg.temperatureK);

    if (dark) {
        const float lo = lerpf(1.0f, 0.54f, c);
        const float hi = lerpf(1.0f, 1.24f, c);
        shOut  = { lo * 0.98f, lo * 1.00f, lo * 1.07f };
        sunOut = { hi * lerpf(1.0f, kt.r, 0.5f),
                   hi * lerpf(1.0f, kt.g, 0.5f),
                   hi * lerpf(1.0f, kt.b, 0.5f) };
        return;
    }

    const float shLo = lerpf(1.0f, isSepia ? 0.58f : 0.60f, c);
    const float sunHi = lerpf(1.0f, 1.10f, c);
    shOut  = { shLo, shLo * 0.994f, shLo * (isSepia ? 0.975f : 0.982f) };
    sunOut = { sunHi * lerpf(1.0f, kt.r, 0.38f),
               sunHi * 0.990f * lerpf(1.0f, kt.g, 0.38f),
               sunHi * 0.964f * lerpf(1.0f, kt.b, 0.38f) };
}

// Unified RGB lighting multiplier for chiaroscuro beam vs room ambient shadow at (bookU, bookV).
// Also applies subtle Kelvin light-temperature shift inside the sunlit shaft vs cool/neutral room shadow.
inline ColorMul evalChiaroscuroColorMul(float bookU, float bookV, const Config &cfg, bool dark, bool isSepia) {
    if (!cfg.chiaroscuro || cfg.beamContrast <= 0.002f)
        return { 1.0f, 1.0f, 1.0f };

    const float beam = evalChiaroscuroBeam(bookU, bookV, cfg);
    ColorMul sh{}, sun{};
    evalChiaroscuroEndpoints(cfg, dark, isSepia, sh, sun);
    return {
        lerpf(sh.r, sun.r, beam),
        lerpf(sh.g, sun.g, beam),
        lerpf(sh.b, sun.b, beam)
    };
}

// Compute physically accurate asymmetric open-book page lighting multiplier at spread position
// (u in [-1, 1], v in [0, 1]) combining:
//   1) True 3D arch surface normal N(u) dot L (asymmetric across the spine!)
//   2) True 1D height-field raycast shadow cast by the opposite page arch across the spine
//   3) Physical V-cavity sky occlusion right at the sewn spine crease
//   4) Warm inter-page radiosity bounce inside the shadowed curve
//   5) Kelvin light color temperature + direct/ambient balance + chiaroscuro window beam
inline ColorMul evalPageLighting(float u,
                                 float v,
                                 const Config &cfg,
                                 bool dark,
                                 bool isSepia,
                                 float stackAsym = 0.0f) {
    const Vec3 L = lightVector(cfg);
    const float slopeX = pageArchSlope(u, stackAsym, cfg.spineDepth);
    const float absU = std::fabs(u);
    const float endAO = 1.0f - (dark ? 0.14f : 0.08f) * std::min(1.4f, cfg.spineDepth)
                             * std::exp(-absU / 0.14f)
                             * (std::exp(-v * 10.0f) + std::exp(-(1.0f - v) * 10.0f));

    // Unit 3D surface normal N = normalize(-dz/du, 0, 1)
    const float nx0 = -slopeX * 1.15f;
    const float invN = 1.0f / std::sqrt(nx0 * nx0 + 1.0f);
    const float nx = nx0 * invN;
    const float nz = invN;

    // Area-light wrapped Lambertian shading: bigger light source (higher shadowSoftness) wraps
    // smoothly around the curved spine arch instead of producing a harsh point-source terminator!
    const float areaWrap = lerpf(0.03f, 0.48f, clampf(cfg.shadowSoftness, 0.0f, 1.0f));
    const float rawNdotl = nx * L.x + nz * L.z;
    const float ndotl = clampf((rawNdotl + areaWrap) / (1.0f + areaWrap), 0.0f, 1.0f);
    const float flatNdotl = std::max(0.18f, (L.z + areaWrap) / (1.0f + areaWrap));
    const float directRatio = ndotl / flatNdotl;

    // True horizon cast shadow from the opposite page's elevated arch
    const float castVis = evalSpineCastShadow(u, L, stackAsym, cfg.spineDepth, cfg.shadowSoftness);

    // Narrow sewn-spine V-cavity sky occlusion (crisp dark stitch valley strictly at |u| < 0.012)
    const float creaseStr = clampf(cfg.creaseDarkness * (dark ? 1.28f : 1.0f), 0.0f, 0.92f);
    const float creaseAO = 1.0f - creaseStr * std::exp(-absU / 0.0085f);

    // Ambient sky/room bounce + direct light balance
    const float ambWeight = clampf(dark ? (cfg.ambientFill * 0.92f) : cfg.ambientFill, 0.10f, 0.90f);
    const float dirWeight = (1.0f - ambWeight) * clampf(cfg.directIntensity, 0.35f, 1.80f);

    // Gentle directional fall-off across the full spread from light side to far side
    const float spreadGrad = 1.0f + (u * L.x * 0.055f) + ((v - 0.45f) * L.y * 0.045f);

    // Subtle outer fore-edge roll-off shadow (3% outermost strip)
    const float outerRoll = 1.0f - (dark ? 0.11f : 0.040f) * smoothstepf(0.955f, 1.0f, absU);

    // Convex arch specular sheen on the light-facing slope near the crest
    const float hx = L.x;
    const float hz = L.z + 1.0f;
    const float invH = 1.0f / std::sqrt(hx * hx + hz * hz);
    const float ndoth = std::max(0.0f, (nx * hx + nz * hz) * invH);
    const float sheen = std::pow(ndoth, 14.0f) * castVis * clampf(cfg.paperSheen, 0.0f, 2.5f)
                      * (dark ? 0.022f : 0.032f);

    // Physical single-bounce warm inter-page radiosity inside shadowed spine slope
    const bool onShadowedSlope = (u * L.x > 0.0f);
    const float bounceEnv = onShadowedSlope
        ? (smoothstepf(0.002f, 0.018f, absU) * std::exp(-absU / 0.052f) * std::fabs(L.x)
           * std::min(1.4f, cfg.spineDepth))
        : 0.0f;
    const float bounceLum = bounceEnv * clampf(cfg.interPageBounce, 0.0f, 1.8f) * (dark ? 0.06f : 0.19f);

    // Combined scalar illumination
    const float directTerm = clampf(directRatio, 0.0f, 1.24f) * castVis;
    const float rawLum = (ambWeight * creaseAO
                        + dirWeight * directTerm * (0.42f + 0.58f * creaseAO)
                        + bounceLum)
                        * endAO * spreadGrad * outerRoll + sheen;
    const float lumFloor = dark ? 0.14f : clampf(0.18f + ambWeight * 0.56f, 0.20f, 0.65f);
    const float lumCeil = clampf(1.01f + 0.065f * cfg.directIntensity + 0.03f * cfg.paperSheen, 1.02f, 1.22f);
    const float lum = clampf(rawLum, lumFloor, lumCeil);

    // Physical multi-bounce spectral saturation inside cream-paper shadows:
    // Light trapped in a warm ivory paper valley bounces multiple times off the warm paper itself,
    // attenuating blue faster than red (matching measured ref_book.jpeg spine R/B = 1.25..1.38!).
    // Scaled by cfg.shadowWarmth (0 = cool neutral grey, 1 = rich natural warm sand/ochre, 1.6 = deep amber).
    const float shDepth = clampf(1.0f - lum, 0.0f, 0.65f);
    const float sw = clampf(cfg.shadowWarmth, 0.0f, 1.8f);
    const float bounceWarm = bounceEnv * clampf(cfg.interPageBounce, 0.0f, 1.6f);
    const float warmFactor = (shDepth * 0.95f + bounceWarm * 0.72f) * sw;
    const float rRad = dark ? (1.0f - shDepth * 0.04f) : (1.0f + warmFactor * 0.16f);
    const float gRad = dark ? 1.0f                     : (1.0f + warmFactor * 0.025f);
    const float bRad = dark ? (1.0f + shDepth * 0.08f) : (1.0f - warmFactor * 0.25f);

    // Direct light applies full Kelvin tint; shadowed ambient stays closer to neutral room fill!
    const ColorMul kt = temperatureTint(cfg.temperatureK);
    const float directFrac = clampf(castVis * (0.35f + 0.65f * clampf(directRatio, 0.0f, 1.0f)), 0.0f, 1.0f);
    const float ktWeight = dark ? (0.45f * directFrac + 0.15f) : (0.78f * directFrac + 0.22f);
    const float kr = lerpf(1.0f, kt.r, ktWeight);
    const float kg = lerpf(1.0f, kt.g, ktWeight);
    const float kb = lerpf(1.0f, kt.b, ktWeight);

    // Unified book-space chiaroscuro beam
    const float bookU = 0.5f + 0.46f * u;
    const float bookV = 0.03f + 0.94f * v;
    const ColorMul ch = evalChiaroscuroColorMul(bookU, bookV, cfg, dark, isSepia);

    return {
        clampf(lum * rRad * kr * ch.r, 0.12f, 1.22f),
        clampf(lum * gRad * kg * ch.g, 0.12f, 1.20f),
        clampf(lum * bRad * kb * ch.b, 0.12f, 1.18f)
    };
}

} // namespace BookLighting
