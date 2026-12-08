#pragma once

#include <QImage>
#include <QRectF>
#include <cmath>

#include "mushafrenderer.h"

namespace BookFrameTextures {

// Shared logical geometry constants synchronized between BookCurlItem,
// BookFrameTextures, and PageCurlMaterial::sdLeaf.
constexpr qreal kCoverRimX      = 10.0;
constexpr qreal kCoverRimY      = 9.0;
constexpr qreal kMinStackW      = 7.0;
constexpr qreal kStackRangeW    = 17.0; // leftStackW + rightStackW == 31.0 invariant
constexpr qreal kMaxStackW      = kMinStackW + kStackRangeW; // 24.0
constexpr qreal kEdgeOverlayH   = 28.0; // full-width head/tail curved edge overlay height
constexpr qreal kEdgeCoverPad   = 6.0;  // extends 6 logical px above/below innerRect into coverRimY

// Exact top/bottom page-edge dip (logical px) at horizontal coordinate x inside innerRect [0, innerW],
// synchronized identically with PageCurlMaterial::sdLeaf().
// Fitted directly to the user's S-wave book sketch (s = 0 at center spine, s = 1 at outer corner):
//   - s = 0.00..0.25: rises quickly out of the spine crease (v^2.35) to a full arch crest at s = 0.25 (0.0px)
//   - s = 0.25..0.85: descends smoothly across the leaf (0.83 * smoothstep) into a shallow trough at s = 0.85
//   - s = 0.85..1.00: gently lifts/straightens toward the outer corner (0.83 -> 0.74)
inline qreal edgeDipAt(qreal x, qreal leafW, bool isTop) {
    const qreal lw = qMax(1.0, leafW);
    const qreal spineX = lw;
    const qreal s = qBound(0.0, qAbs(x - spineX) / lw, 1.0); // 0 = spine, 1 = outer corner

    qreal norm = 0.0;
    if (s < 0.25) {
        const qreal v = (0.25 - s) / 0.25;
        norm = std::pow(v, 2.35);
    } else if (s < 0.85) {
        const qreal u = (s - 0.25) / 0.60;
        norm = 0.83 * (u * u * (3.0 - 2.0 * u));
    } else {
        const qreal w = (s - 0.85) / 0.15;
        norm = 0.83 - 0.09 * (w * w);
    }
    return (isTop ? 11.5 : 10.5) * norm;
}

// Procedural Retina desk backdrop + Moroccan pebbled leather hardcover board with
// rounded corners, 3D outer bevel, corner burnishing, antique gold hairline fillet,
// and recessed inner board well. Cached by (w, h, dpr, palette, single).
QImage renderCoverBackdrop(int logicalW,
                           int logicalH,
                           qreal dpr,
                           const QRectF &outerRect,
                           qreal coverRimX,
                           qreal coverRimY,
                           const MushafRenderer::Palette &pal,
                           bool single);

// Procedural Retina 600-page stacked paper fore-edge strip (maxStackW x leafH) with
// non-uniform sheet spacing, vertical humidity cockling, 16-page signature groupings,
// anisotropic deckle fiber grain, curved depth AO, and trapezoidal outer-corner taper.
// Cached by (leafH, dpr, palette); zero repaints during 120 Hz page flips!
QImage renderForeEdgeStack(bool isLeft,
                           qreal maxStackW,
                           qreal leafH,
                           qreal dpr,
                           const MushafRenderer::Palette &pal);

// Full-book-width supersampled head/tail edge overlay (innerW x kEdgeOverlayH) that
// clips identically to PageCurlMaterial::sdLeaf(), renders visible curved layered
// head/tail page-block thickness, and tucks a woven two-tone silk headband into the
// recessed dark leather spine hollow.
QImage renderCurvedEdgeOverlay(bool isTop,
                               qreal innerW,
                               qreal leafW,
                               qreal dpr,
                               const MushafRenderer::Palette &pal);

} // namespace BookFrameTextures
