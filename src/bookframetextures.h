#pragma once

#include <QImage>
#include <QRectF>

#include "mushafrenderer.h"

namespace BookFrameTextures {

// Shared logical geometry constants synchronized between BookCurlItem,
// BookFrameTextures, and PageCurlMaterial::sdLeaf.
constexpr qreal kCoverRimX      = 10.5;
constexpr qreal kCoverRimY      = 9.0;
constexpr qreal kMinStackW      = 6.0;
constexpr qreal kStackRangeW    = 18.0; // leftStackW + rightStackW == 30.0 invariant
constexpr qreal kMaxStackW      = kMinStackW + kStackRangeW; // 24.0
constexpr qreal kEdgeOverlayH   = 28.0; // full-width head/tail curved edge overlay height
constexpr qreal kEdgeCoverPad   = 6.0;  // extends 6 logical px above/below innerRect into coverRimY

// Exact top/bottom page-edge dip (logical px) at horizontal coordinate x inside innerRect [0, innerW],
// synchronized identically with PageCurlMaterial::sdLeaf().
inline qreal edgeDipAt(qreal x, qreal leafW, bool isTop) {
    const qreal spineX = leafW;
    const qreal dxSpine = qAbs(x - spineX);
    const qreal uSpine = qBound(0.0, 1.0 - dxSpine / 86.0, 1.0);
    const qreal spineCurve = uSpine * uSpine * (0.35 + 0.65 * uSpine);

    // Graceful outer fore-edge corner roll-off on both left (x = 0) and right (x = 2 * leafW) outer edges
    const qreal dxOuter = (x < spineX) ? qAbs(x) : qAbs(x - leafW * 2.0);
    const qreal outerSpan = qMax(44.0, leafW * 0.28);
    const qreal uOuter = qBound(0.0, 1.0 - dxOuter / outerSpan, 1.0);
    const qreal outerCurve = uOuter * uOuter * (0.35 + 0.65 * uOuter);

    return isTop ? (9.5 * spineCurve + 7.0 * outerCurve)
                 : (8.5 * spineCurve + 6.5 * outerCurve);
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
