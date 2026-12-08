#pragma once

#include <QImage>
#include <QRectF>

#include "mushafrenderer.h"

namespace BookFrameTextures {

// Shared logical geometry constants synchronized between BookCurlItem,
// BookFrameTextures, and PageCurlMaterial::sdLeaf.
constexpr qreal kCoverRimX      = 10.0;
constexpr qreal kCoverRimY      = 8.5;
constexpr qreal kMinStackW      = 7.0;
constexpr qreal kStackRangeW    = 17.0; // leftStackW + rightStackW == 31.0 invariant
constexpr qreal kMaxStackW      = kMinStackW + kStackRangeW; // 24.0
constexpr qreal kEdgeOverlayH   = 26.0; // full-width head/tail curved edge overlay height
constexpr qreal kEdgeCoverPad   = 6.0;  // extends 6 logical px above/below innerRect into coverRimY

// Exact top/bottom page-edge dip (logical px) at horizontal coordinate x inside innerRect [0, innerW],
// synchronized identically with PageCurlMaterial::sdLeaf().
// Fitted directly to the measured 2336x1752 open-book photograph and S-wave page profile:
//   - t = 0.00 (outer corner): gently straightens/levels at ~4.56px (top) / ~4.08px (bot)
//   - t = 0.15..0.65: smooth S-curve rising across the page
//   - t = 0.70 (broad arch crest): 0.0px (highest point of the open leaf, closer to spine)
//   - t = 0.70..1.00: smooth elastic roll dipping 9.5px (top) / 8.5px (bot) into the bound spine
inline qreal edgeDipAt(qreal x, qreal leafW, bool isTop) {
    const qreal lw = qMax(1.0, leafW);
    const qreal spineX = lw;
    const qreal distFromSpine = qAbs(x - spineX);
    const qreal t = qBound(0.0, 1.0 - distFromSpine / lw, 1.0); // 0 = outer corner, 1 = spine

    qreal norm = 0.0;
    if (t < 0.70) {
        const qreal u = (0.70 - t) / 0.70;
        const qreal s = u * u * (3.0 - 2.0 * u); // smooth S-curve that straightens cleanly at outer edge
        const qreal u4 = u * u * u * u;
        norm = 0.56 * s - 0.08 * u4; // gentle outer settle + crisp straightened corner
    } else {
        const qreal v = (t - 0.70) / 0.30;
        norm = v * v * (0.35 + 0.65 * v);
    }
    return (isTop ? 9.5 : 8.5) * norm;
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
