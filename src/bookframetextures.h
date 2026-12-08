#pragma once

#include <QImage>
#include <QRectF>
#include <cmath>

#include "mushafrenderer.h"

namespace BookFrameTextures {

// Shared logical geometry constants synchronized between BookCurlItem,
// BookFrameTextures, and PageCurlMaterial::sdLeaf.
constexpr qreal kCoverRimX      = 10.0;
constexpr qreal kCoverRimY      = 7.5;
constexpr qreal kMinStackW      = 7.0;
constexpr qreal kStackRangeW    = 17.0; // leftStackW + rightStackW == 31.0 invariant
constexpr qreal kMaxStackW      = kMinStackW + kStackRangeW; // 24.0
constexpr qreal kEdgeOverlayH   = 26.0; // full-width head/tail curved edge overlay height
constexpr qreal kEdgeCoverPad   = 6.0;  // extends 6 logical px above/below innerRect into coverRimY

// Exact top/bottom page-edge dip (logical px) at horizontal coordinate x inside innerRect [0, innerW],
// synchronized identically with PageCurlMaterial::leafDips().
// Crisp, steep climb out of the spine reaching its peak early (s = 0.21) with a refined, restrained
// decline so rear cover margin stays tight and balanced:
//   - s = 0.00..0.21: sharp upward arch out of the spine crease (v^2.8) to peak crest at s = 0.21 (0.0px)
//   - s = 0.21..0.80: restrained smooth decline across the leaf (0.48 * smoothstep) to trough at s = 0.80
//   - s = 0.80..1.00: gently lifts/straightens to the crisp outer corner (0.48 -> 0.40)
inline qreal edgeDipAt(qreal x, qreal leafW, bool isTop) {
    const qreal lw = qMax(1.0, leafW);
    const qreal spineX = lw;
    const qreal s = qBound(0.0, qAbs(x - spineX) / lw, 1.0); // 0 = spine, 1 = outer corner

    qreal norm = 0.0;
    if (s < 0.21) {
        const qreal v = (0.21 - s) / 0.21;
        norm = std::pow(v, 2.8);
    } else if (s < 0.80) {
        const qreal u = (s - 0.21) / 0.59;
        norm = 0.48 * (u * u * (3.0 - 2.0 * u));
    } else {
        const qreal w = (s - 0.80) / 0.20;
        norm = 0.48 - 0.08 * (w * w);
    }
    return (isTop ? 10.5 : 9.5) * norm;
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
