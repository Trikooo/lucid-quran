#include "mushafrenderer.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>
#include <QSet>
#include <QTextLayout>
#include <QVariantList>
#include <cmath>

namespace {

bool isCombining(ushort u) {
    return (u >= 0x0610 && u <= 0x061A) || (u >= 0x064B && u <= 0x065F)
        || u == 0x0670 || (u >= 0x06D6 && u <= 0x06ED)
        || (u >= 0x08F0 && u <= 0x08F3);
}

bool isWaqfMark(ushort u) {
    // ۖ صلى, ۗ قلى, ۘ م, ۙ لا, ۚ ج, ۛ three-dot mu'anaqah
    return u >= 0x06D6 && u <= 0x06DB;
}

bool isArabicLetter(ushort u) {
    return (u >= 0x0621 && u <= 0x063A) || (u >= 0x0641 && u <= 0x064A) || u == 0x0671;
}

bool isRightJoiningOnly(ushort u) {
    switch (u) {
    case 0x0621: case 0x0622: case 0x0623: case 0x0624: case 0x0625:
    case 0x0627: case 0x0629: case 0x062F: case 0x0630: case 0x0631:
    case 0x0632: case 0x0648: case 0x0649: case 0x0671: case 0x06C0:
    case 0x06D2: case 0x06DD:
        return true;
    default:
        return false;
    }
}

QString stripMarks(const QString &word) {
    QString out;
    out.reserve(word.size());
    for (const QChar c : word) {
        const ushort u = c.unicode();
        if (isArabicLetter(u))
            out.append(u == 0x0671 ? QChar(0x0627) : c);
    }
    return out;
}

bool isAllahWord(const QString &word) {
    const QString plain = stripMarks(word);
    return plain == QStringLiteral("الله") || plain == QStringLiteral("لله")
        || plain == QStringLiteral("بالله") || plain == QStringLiteral("والله")
        || plain == QStringLiteral("تالله") || plain == QStringLiteral("فالله");
}

int findKashidaPos(const QString &word) {
    if (word.startsWith(QChar(0x06DD)) || isAllahWord(word))
        return -1;
    int bestPos = -1;
    int bestScore = -1;
    for (int i = 0; i < word.size(); ++i) {
        const ushort u = word[i].unicode();
        if (!isArabicLetter(u) || isRightJoiningOnly(u))
            continue;
        int next = i + 1;
        while (next < word.size() && isCombining(word[next].unicode()))
            ++next;
        if (next >= word.size() || !isArabicLetter(word[next].unicode()))
            continue;
        const ushort nu = word[next].unicode();
        if (u == 0x0644 && (nu == 0x0627 || nu == 0x0623 || nu == 0x0625 || nu == 0x0622 || nu == 0x0644))
            continue;
        int score = 1;
        if (u == 0x0633 || u == 0x0634 || u == 0x0635 || u == 0x0636) score += 5;
        else if (u == 0x0643 || u == 0x0641 || u == 0x0642) score += 4;
        else if (u == 0x0628 || u == 0x062A || u == 0x062B || u == 0x0646 || u == 0x064A) score += 3;
        else if (u == 0x0639 || u == 0x063A || u == 0x0645 || u == 0x0644) score += 2;
        if (next >= word.size() - 3) score += 2;
        if (score >= bestScore) {
            bestScore = score;
            bestPos = next;
        }
    }
    return bestPos;
}

struct ParsedWord {
    QString text;      // clean word text (with waqf marks extracted)
    QString waqf;      // extracted pause mark(s) (ۖ ۗ ۘ ۙ ۚ ۛ), if any
    QString key;
    bool end = false;
};

ParsedWord parseWord(const QVariantMap &wm) {
    ParsedWord out;
    out.key = wm.value("key").toString();
    out.end = wm.value("end").toBool();
    const QString raw = wm.value("text").toString();
    if (out.end) {
        out.text = QString(QChar(0x06DD)) + raw;
        return out;
    }

    QString clean;
    clean.reserve(raw.size());
    for (const QChar c : raw) {
        if (isWaqfMark(c.unicode()))
            out.waqf.append(c);
        else
            clean.append(c);
    }
    out.text = clean.trimmed();
    return out;
}

struct WaqfGlyphBounds {
    QString family;
    int px = 0;
    QRectF br[6]; // 0x06D6..0x06DB exact ink rects relative to baseline (0, 0)
};

QRectF waqfInkBounds(const QFont &baseFont, ushort u) {
    if (u < 0x06D6 || u > 0x06DB)
        return {};
    thread_local WaqfGlyphBounds cache;
    if (cache.family != baseFont.family() || cache.px != baseFont.pixelSize()) {
        cache.family = baseFont.family();
        cache.px = baseFont.pixelSize();
        for (int k = 0; k < 6; ++k) {
            QPainterPath path;
            path.addText(0.0, 0.0, baseFont, QString(QChar(0x06D6 + k)));
            cache.br[k] = path.boundingRect();
        }
    }
    return cache.br[u - 0x06D6];
}

struct GlyphBoundsCache {
    QString family;
    int px = 0;
    QHash<quint32, QRectF> map;
};

QRectF cachedGlyphBounds(const QRawFont &rf, const QString &family, int px, quint32 gid) {
    thread_local GlyphBoundsCache cache;
    if (cache.family != family || cache.px != px) {
        cache.family = family;
        cache.px = px;
        cache.map.clear();
    }
    auto it = cache.map.constFind(gid);
    if (it != cache.map.constEnd())
        return *it;
    const QRectF br = rf.pathForGlyph(gid).boundingRect();
    cache.map.insert(gid, br);
    return br;
}

// Measures the highest (most negative, relative to baseline = 0) ink Y coordinate in unscaled
// `baseFont` units for all glyphs of `text` whose horizontal ink overlaps [xMinScreen, xMaxScreen].
// If `measureBottom` is true, instead measures the lowest (most positive, relative to baseline = 0)
// ink Y coordinate (used to detect low descenders/kasras hanging down from the preceding line).
qreal textInkExtentInScreenX(const QFont &font,
                             const QString &text,
                             qreal textLeftScreenX,
                             qreal scale,
                             qreal xMinScreen,
                             qreal xMaxScreen,
                             bool measureBottom) {
    const qreal sentinel = measureBottom ? -1e9 : 1e9;
    if (text.isEmpty() || scale <= 0.0)
        return sentinel;
    QTextLayout tl(text, font);
    QTextOption opt;
    opt.setTextDirection(Qt::RightToLeft);
    opt.setAlignment(Qt::AlignLeft);
    tl.setTextOption(opt);
    tl.beginLayout();
    QTextLine line = tl.createLine();
    if (!line.isValid()) {
        tl.endLayout();
        return sentinel;
    }
    line.setLineWidth(1e6);
    line.setPosition(QPointF(0.0, 0.0));
    tl.endLayout();

    const qreal originX = line.naturalTextRect().left();
    const qreal lineAscent = line.ascent();
    const qreal localMinX = (xMinScreen - textLeftScreenX) / scale;
    const qreal localMaxX = (xMaxScreen - textLeftScreenX) / scale;
    const QString fam = font.family();
    const int px = font.pixelSize();

    qreal bestY = sentinel;
    const auto runs = tl.glyphRuns();
    for (const QGlyphRun &gr : runs) {
        const QRawFont rf = gr.rawFont();
        const auto gids = gr.glyphIndexes();
        const auto positions = gr.positions();
        for (int k = 0; k < gids.size(); ++k) {
            const QRectF gbr = cachedGlyphBounds(rf, fam, px, gids[k]);
            if (gbr.isEmpty())
                continue;
            const qreal gx0 = (positions[k].x() - originX) + gbr.left();
            const qreal gx1 = (positions[k].x() - originX) + gbr.right();
            if (gx1 < localMinX || gx0 > localMaxX)
                continue;
            const qreal gy = (positions[k].y() - lineAscent) + (measureBottom ? gbr.bottom() : gbr.top());
            if (measureBottom ? (gy > bestY) : (gy < bestY))
                bestY = gy;
        }
    }
    return bestY;
}

// Binned vertical ink envelope (top & bottom relative to a line's yCenter) used to detect
// and eliminate inter-line glyph collisions (e.g., deep غ/ع/ج descenders over كَّ/لَّ ascenders)
// via calligraphic kashida redistribution and subtle elastic baseline relaxation.
struct LineEnvelope {
    static constexpr int kBins = 140;
    bool valid = false;
    qreal topRel[kBins];
    qreal botRel[kBins];
};

LineEnvelope measureLineEnvelope(const QFont &font,
                                 const QString &txt,
                                 qreal leftX,
                                 qreal padX,
                                 qreal targetW,
                                 qreal scale,
                                 qreal baseLineOff) {
    LineEnvelope env;
    env.valid = true;
    for (int b = 0; b < LineEnvelope::kBins; ++b) {
        env.topRel[b] = 1e9;
        env.botRel[b] = -1e9;
    }
    if (txt.isEmpty() || scale <= 0.0 || targetW <= 1.0)
        return env;

    QTextLayout tl(txt, font);
    QTextOption opt;
    opt.setTextDirection(Qt::RightToLeft);
    opt.setAlignment(Qt::AlignLeft);
    tl.setTextOption(opt);
    tl.beginLayout();
    QTextLine line = tl.createLine();
    if (!line.isValid()) {
        tl.endLayout();
        return env;
    }
    line.setLineWidth(1e6);
    line.setPosition(QPointF(0.0, 0.0));
    tl.endLayout();

    const qreal originX = line.naturalTextRect().left();
    const qreal lineAscent = line.ascent();
    const QString fam = font.family();
    const int px = font.pixelSize();

    const auto runs = tl.glyphRuns();
    for (const QGlyphRun &gr : runs) {
        const QRawFont rf = gr.rawFont();
        const auto gids = gr.glyphIndexes();
        const auto positions = gr.positions();
        for (int k = 0; k < gids.size(); ++k) {
            const QRectF gbr = cachedGlyphBounds(rf, fam, px, gids[k]);
            if (gbr.isEmpty())
                continue;
            const qreal sx0 = leftX + ((positions[k].x() - originX) + gbr.left()) * scale;
            const qreal sx1 = leftX + ((positions[k].x() - originX) + gbr.right()) * scale;
            const qreal syTop = (baseLineOff + (positions[k].y() - lineAscent) + gbr.top()) * scale;
            const qreal syBot = (baseLineOff + (positions[k].y() - lineAscent) + gbr.bottom()) * scale;
            const int b0 = qBound(0, int((sx0 - padX) / targetW * LineEnvelope::kBins), LineEnvelope::kBins - 1);
            const int b1 = qBound(0, int((sx1 - padX) / targetW * LineEnvelope::kBins), LineEnvelope::kBins - 1);
            for (int b = b0; b <= b1; ++b) {
                if (syTop < env.topRel[b])
                    env.topRel[b] = syTop;
                if (syBot > env.botRel[b])
                    env.botRel[b] = syBot;
            }
        }
    }
    return env;
}

qreal pairInkOverlap(const LineEnvelope &upper, qreal yUp, const LineEnvelope &lower, qreal yLo) {
    qreal maxOv = -1e9;
    for (int b = 0; b < LineEnvelope::kBins; ++b) {
        if (upper.botRel[b] > -1e8 && lower.topRel[b] < 1e8) {
            const qreal ov = (yUp + upper.botRel[b]) - (yLo + lower.topRel[b]);
            if (ov > maxOv)
                maxOv = ov;
        }
    }
    return maxOv;
}

struct PreparedLine {
    QString kind;
    QString headingText;
    int surahNum = 0;
    QVector<ParsedWord> parsed;
    QStringList baseWords;
    QStringList words;
    QString txt;
    QFont font;
    qreal curW = 0.0;
    qreal ws = 0.0;
    qreal finalW = 0.0;
    qreal lineScale = 1.0;
    qreal lineRight = 0.0;
    qreal leftX = 0.0;
    qreal yCenter = 0.0;
    bool isText = false;
    bool isCenteredSurahEnd = false;
    bool hasKashidaRoom = false;
    LineEnvelope env;
};

// Shapes a justified line with balanced (mode 0), right-biased (mode 1), or left-biased (mode 2)
// calligraphic kashida elongation so colliding descenders/ascenders can slide horizontally clear.
void layoutJustifiedLine(PreparedLine &pl,
                         int kashidaMode,
                         const QFont &baseFont,
                         const QFontMetricsF &baseFm,
                         qreal renderPx,
                         qreal desiredAt48,
                         qreal targetW,
                         qreal uniformScale,
                         qreal rightX,
                         qreal tatweelAdv) {
    pl.words = pl.baseWords;
    QString txt = pl.words.join(QChar(0x0020));
    qreal curW = baseFm.horizontalAdvance(txt);
    pl.hasKashidaRoom = (curW < desiredAt48 * 0.92 && pl.words.size() >= 2);
    if (pl.hasKashidaRoom) {
        const int n = pl.words.size();
        QVector<int> kPositions(n, -1);
        for (int wi = 0; wi < n; ++wi)
            kPositions[wi] = findKashidaPos(pl.words[wi]);

        QVector<int> order;
        order.reserve(n * 2);
        if (kashidaMode == 0) {
            for (int wi = 0; wi < n; ++wi)
                order.append(wi);
        } else if (kashidaMode == 1) {
            for (int wi = 0; wi < n / 2; ++wi)
                order.append(wi);
            for (int wi = 0; wi < n / 2; ++wi)
                order.append(wi);
            for (int wi = n / 2; wi < n; ++wi)
                order.append(wi);
        } else {
            for (int wi = n / 2; wi < n; ++wi)
                order.append(wi);
            for (int wi = n / 2; wi < n; ++wi)
                order.append(wi);
            for (int wi = 0; wi < n / 2; ++wi)
                order.append(wi);
        }

        bool anyInserted = false;
        qreal estW = curW;
        const int maxRounds = (kashidaMode == 0) ? 2 : 1;
        for (int round = 0; round < maxRounds && estW < desiredAt48 * 0.92; ++round) {
            bool inserted = false;
            for (int wi : order) {
                if (estW >= desiredAt48 * 0.92)
                    break;
                if (kPositions[wi] < 0)
                    continue;
                pl.words[wi].insert(kPositions[wi], QChar(0x0640));
                kPositions[wi]++;
                inserted = true;
                anyInserted = true;
                estW += tatweelAdv * 0.92;
            }
            if (!inserted)
                break;
        }
        if (anyInserted) {
            txt = pl.words.join(QChar(0x0020));
            curW = baseFm.horizontalAdvance(txt);
        }
    }

    const int spaces = pl.words.size() - 1;
    const qreal extra = desiredAt48 - curW;
    const qreal ws = (extra > 0.5 && spaces > 0) ? qMin(extra / spaces, renderPx * 0.34) : 0.0;
    QFont lineFont = baseFont;
    if (ws > 0.0)
        lineFont.setWordSpacing(ws);

    const qreal finalW = curW + qreal(spaces) * ws;
    qreal lineScale = uniformScale;
    if (finalW * lineScale > targetW)
        lineScale = targetW / finalW;

    pl.txt = txt;
    pl.curW = curW;
    pl.ws = ws;
    pl.font = lineFont;
    pl.finalW = finalW;
    pl.lineScale = lineScale;
    pl.lineRight = rightX;
    pl.leftX = rightX - finalW * lineScale;
}

struct PrevLineGeometry {
    bool valid = false;
    QString text;
    QFont font;
    qreal leftX = 0.0;
    qreal yCenter = 0.0;
    qreal scale = 1.0;
    qreal baselineOffset = 0.0;
};

struct WaqfPlacement {
    QString mark;
    qreal wordLeftX = 0.0;
    qreal nextWordLeftX = 0.0;
    qreal spAdv = 0.0;
    qreal lineLeftMargin = 0.0;
    qreal lineRightMargin = 0.0;
    QString wordText;
    QString nextWordText;
    bool isLineEnd = false;
};

// Paints an ink-aware elevated waqf pause mark (ۖ ۗ ۘ ۙ ۚ ۛ) anchored by its exact glyph
// bounding box, finding the clearest open pocket between the current word, neighboring word,
// and preceding line so pause marks NEVER intersect tanween, shadda, saktah, or adjacent lines.
void paintWaqfMark(QPainter *p,
                   const WaqfPlacement &wq,
                   qreal yCenter,
                   qreal lineH,
                   qreal baseScale,
                   const QFont &baseFont,
                   const QFontMetricsF &baseFm,
                   const QColor &ink,
                   const PrevLineGeometry &prevLine) {
    if (wq.mark.isEmpty())
        return;
    const ushort u = wq.mark.at(0).unicode();
    const QRectF markBR = waqfInkBounds(baseFont, u);
    if (markBR.isEmpty())
        return;

    const qreal markScale = baseScale * (u == 0x06DB ? 0.90 : 0.78);
    const qreal markDispW = markBR.width() * markScale;
    const qreal markDispH = markBR.height() * markScale;

    const qreal baseCx = wq.isLineEnd
        ? qMax(wq.lineLeftMargin + markDispW * 0.52, wq.wordLeftX + markDispW * 0.18)
        : (wq.wordLeftX - qBound(0.5, wq.spAdv * 0.36, 4.5));

    // Exact baseline Y relative to yCenter in unscaled baseFont coordinates (measured empirically
    // for Qt::AlignVCenter inside [-fmH*0.55, +fmH*0.55] on DigitalKhatt New Madina).
    const qreal baselineOffset = (baseFm.ascent() - baseFm.descent()) * 0.5 - 2.0;
    const qreal defaultBottomY = yCenter + (baselineOffset - 35.0) * baseScale;
    const qreal minGapBelow = qMax(2.0, 4.4 * baseScale);
    const qreal minGapAbove = qMax(1.6, 3.4 * baseScale);
    const qreal scanHalfW = markDispW * 0.56 + qMax(0.8, 1.6 * baseScale);

    // Evaluate small horizontal nudges around the natural pause boundary so if a tall diacritic
    // (like saktah `ۜ` or `كُ`) rises underneath AND a low descender hangs from the line above,
    // the waqf mark glides smoothly into the clearest nearby pocket.
    static constexpr qreal kOffsets[] = {0.0, 4.0, -4.0, 8.0, -8.0, 12.0, -12.0};
    qreal bestCx = baseCx;
    qreal bestYBottom = defaultBottomY;
    qreal bestScore = -1e9;

    const qreal clampMinX = wq.lineLeftMargin + markDispW * 0.50;
    const qreal clampMaxX = (wq.lineRightMargin > wq.lineLeftMargin)
        ? (wq.lineRightMargin - markDispW * 0.50)
        : (baseCx + 24.0);

    for (const qreal dxRaw : kOffsets) {
        if (wq.isLineEnd && dxRaw < 0.0)
            continue;
        const qreal cx = qBound(clampMinX, baseCx + dxRaw * baseScale, clampMaxX);
        const qreal x0 = cx - scanHalfW;
        const qreal x1 = cx + scanHalfW;

        qreal topFontY = textInkExtentInScreenX(baseFont, wq.wordText, wq.wordLeftX, baseScale, x0, x1, false);
        if (!wq.nextWordText.isEmpty()) {
            const qreal nextTop = textInkExtentInScreenX(baseFont, wq.nextWordText, wq.nextWordLeftX, baseScale, x0, x1, false);
            if (nextTop < topFontY)
                topFontY = nextTop;
        }

        const qreal floorY = (topFontY < 1e8)
            ? (yCenter + (baselineOffset + topFontY) * baseScale - minGapBelow)
            : defaultBottomY;

        qreal ceilingY = yCenter - lineH * 0.72;
        if (prevLine.valid) {
            const qreal prevBotFontY = textInkExtentInScreenX(prevLine.font, prevLine.text,
                                                              prevLine.leftX, prevLine.scale,
                                                              x0, x1, true);
            if (prevBotFontY > -1e8) {
                const qreal prevInkBotScreenY = prevLine.yCenter + (prevLine.baselineOffset + prevBotFontY) * prevLine.scale;
                ceilingY = qMax(ceilingY, prevInkBotScreenY + minGapAbove);
            }
        }

        const qreal room = (floorY - ceilingY) - markDispH;
        qreal candYBottom = qMin(defaultBottomY, floorY);
        if (candYBottom - markDispH < ceilingY) {
            if (room >= 0.0)
                candYBottom = ceilingY + markDispH;
            else
                candYBottom = (floorY + ceilingY + markDispH) * 0.5;
        }

        // Strongly prefer collision-free placements (room >= 0), and among collision-free candidates
        // stay as close as possible to dx = 0 (the authentic pause boundary).
        const qreal penalty = std::abs(dxRaw) * 0.35;
        const qreal score = (room >= 0.0 ? (1000.0 + qMin(room, 8.0)) : (room * 12.0)) - penalty;
        if (score > bestScore) {
            bestScore = score;
            bestCx = cx;
            bestYBottom = candYBottom;
            if (dxRaw == 0.0 && room >= 1.5)
                break; // Natural spot is already completely clear — no need to test nudges!
        }
    }

    p->save();
    p->translate(bestCx, bestYBottom);
    p->scale(markScale, markScale);
    p->translate(-markBR.center().x(), -markBR.bottom());
    p->setFont(baseFont);
    p->setPen(ink);
    p->drawText(QPointF(0.0, 0.0), wq.mark);
    p->restore();
}

// Shared Madinah bronze-gold ornament palette used by both the Surah header banner
// and the illuminated gold Ayah end rosettes across Cream, Sepia, and Night modes.
struct OrnamentColors {
    QColor stroke;
    QColor strokeSoft;
    QColor wingFill;
    QColor petalHi;
};

OrnamentColors ornamentColorsFor(const MushafRenderer::Palette &palette) {
    const bool isSepia = !palette.dark && palette.paper.lightness() < 235;
    OrnamentColors c;
    c.stroke = palette.dark
        ? QColor(198, 158, 96, 232)
        : (isSepia ? QColor(138, 92, 36) : QColor(152, 102, 42));
    c.strokeSoft = palette.dark
        ? QColor(168, 130, 74, 150)
        : (isSepia ? QColor(162, 114, 54, 195) : QColor(178, 126, 62, 195));
    c.wingFill = palette.dark
        ? QColor(38, 32, 24)
        : (isSepia ? QColor(232, 212, 178) : QColor(242, 226, 200));
    c.petalHi = palette.dark
        ? QColor(56, 47, 35)
        : (isSepia ? QColor(244, 233, 212) : QColor(251, 244, 232));
    return c;
}

// Paints a single illuminated gold Ayah end-marker rosette (۝١) centered at (xCenter, yCenter)
// matching the Surah header banner's bronze-gold palette across Day, Sepia, and Night modes.
void paintGoldAyahMarker(QPainter *p,
                         qreal xRight,
                         qreal yCenter,
                         qreal rawW,
                         qreal scale,
                         const QFont &font,
                         qreal fmH,
                         const QString &markText,
                         const MushafRenderer::Palette &palette) {
    const OrnamentColors oc = ornamentColorsFor(palette);
    const qreal dispW = rawW * scale;
    const qreal cx = xRight - dispW * 0.5;
    const qreal rx = dispW * 0.34;
    const qreal ry = dispW * 0.37;

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    QColor halo = oc.wingFill;
    halo.setAlphaF(palette.dark ? 0.72 : 0.78);
    p->setPen(Qt::NoPen);
    p->setBrush(halo);
    p->drawEllipse(QPointF(cx, yCenter + dispW * 0.02), rx, ry);
    p->restore();

    p->save();
    p->translate(xRight, yCenter);
    p->scale(scale, scale);
    p->setFont(font);
    p->setPen(oc.stroke);
    p->drawText(QRectF(-rawW - 12, -fmH * 0.55, rawW + 12, fmH * 1.1),
                Qt::AlignRight | Qt::AlignVCenter, markText);
    p->restore();
}

// Draws an RTL Arabic line with flush-exact width, painting regular Quranic text in `palette.ink`
// and every Ayah end-marker (`parsed[i].end`) in matching Madinah gold with a subtle warm rosette fill!
void drawLineWithGoldAyahMarkers(QPainter *p,
                                 const QVector<ParsedWord> &parsed,
                                 const QStringList &words,
                                 const QString &fullTxt,
                                 qreal finalW,
                                 qreal lineRight,
                                 qreal yCenter,
                                 qreal scale,
                                 const QFont &lineFont,
                                 const QFontMetricsF &fm,
                                 qreal fmH,
                                 const MushafRenderer::Palette &palette) {
    bool hasEnd = false;
    for (const auto &pw : parsed) {
        if (pw.end) {
            hasEnd = true;
            break;
        }
    }
    if (!hasEnd) {
        p->save();
        p->translate(lineRight, yCenter);
        p->scale(scale, scale);
        p->setFont(lineFont);
        p->setPen(palette.ink);
        p->drawText(QRectF(-finalW - 24, -fmH * 0.55, finalW + 24, fmH * 1.1),
                    Qt::AlignRight | Qt::AlignVCenter, fullTxt);
        p->restore();
        return;
    }

    struct Segment {
        QString text;
        qreal rawW = 0.0;
        bool isEnd = false;
    };
    QVector<Segment> segs;
    segs.reserve(6);

    int i = 0;
    const int n = qMin(parsed.size(), words.size());
    while (i < n) {
        if (parsed[i].end) {
            Segment s;
            s.text = words[i];
            s.rawW = fm.horizontalAdvance(s.text);
            s.isEnd = true;
            segs.append(s);
            ++i;
        } else {
            int j = i + 1;
            while (j < n && !parsed[j].end)
                ++j;
            Segment s;
            s.text = (j - i == 1) ? words[i] : words.mid(i, j - i).join(QChar(0x0020));
            s.rawW = fm.horizontalAdvance(s.text);
            s.isEnd = false;
            segs.append(s);
            i = j;
        }
    }

    qreal sumW = 0.0;
    for (const auto &s : segs)
        sumW += s.rawW;
    const qreal gapRaw = (segs.size() > 1) ? (finalW - sumW) / qreal(segs.size() - 1) : 0.0;

    qreal cursor = lineRight;
    for (const auto &s : segs) {
        if (s.isEnd) {
            paintGoldAyahMarker(p, cursor, yCenter, s.rawW, scale, lineFont, fmH, s.text, palette);
        } else {
            p->save();
            p->translate(cursor, yCenter);
            p->scale(scale, scale);
            p->setFont(lineFont);
            p->setPen(palette.ink);
            p->drawText(QRectF(-s.rawW - 20, -fmH * 0.55, s.rawW + 20, fmH * 1.1),
                        Qt::AlignRight | Qt::AlignVCenter, s.text);
            p->restore();
        }
        cursor -= (s.rawW + gapRaw) * scale;
    }
}

// Builds the authentic Madinah Mushaf illuminated Surah header banner (double golden-ochre
// rectangular frame, symmetrical arabesque floral medallions & vine scrolls in both wings,
// scalloped outer end-caps, and a pointed-ogee central cartouche) and paints a crisp,
// modern calligraphic Surah title dead-center inside it.
void paintSurahBanner(QPainter *p,
                      qreal x,
                      qreal yCenter,
                      qreal W,
                      qreal H,
                      int surahNum,
                      const QString &titleText,
                      const QFont &baseFont,
                      const QFontMetricsF &baseFm,
                      qreal fallbackScale,
                      const MushafRenderer::Palette &palette) {
    Q_UNUSED(surahNum);
    Q_UNUSED(baseFm);
    Q_UNUSED(fallbackScale);
    const qreal y = yCenter - H * 0.5;
    const qreal cx = x + W * 0.5;
    const qreal cy = yCenter;
    const qreal gap = qBound(1.8, H * 0.056, 3.6);
    const qreal penMain = qBound(0.85, H * 0.022, 1.55);
    const qreal penFine = qBound(0.60, H * 0.015, 1.05);

    const OrnamentColors oc = ornamentColorsFor(palette);
    const QColor strokeCol = oc.stroke;
    const QColor strokeSoft = oc.strokeSoft;
    const QColor wingFill = oc.wingFill;
    const QColor petalHi = oc.petalHi;
    const QColor centerFill = palette.paper;

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    // 1. Outer & inner double rectangular frame + warm parchment-gold wing wash.
    const QRectF outerRect(x, y, W, H);
    const QRectF innerRect(x + gap, y + gap, W - 2.0 * gap, H - 2.0 * gap);

    p->setPen(Qt::NoPen);
    p->setBrush(centerFill);
    p->drawRect(outerRect);

    p->setBrush(wingFill);
    p->drawRect(innerRect);

    // Subtle vertical warm sheen across the ornamental wing band.
    QLinearGradient wingSheen(x, innerRect.top(), x, innerRect.bottom());
    wingSheen.setColorAt(0.0, QColor(strokeCol.red(), strokeCol.green(), strokeCol.blue(), palette.dark ? 28 : 26));
    wingSheen.setColorAt(0.5, QColor(petalHi.red(), petalHi.green(), petalHi.blue(), palette.dark ? 18 : 34));
    wingSheen.setColorAt(1.0, QColor(strokeCol.red(), strokeCol.green(), strokeCol.blue(), palette.dark ? 28 : 26));
    p->fillRect(innerRect, wingSheen);

    // Clip all interior arabesque ornaments cleanly inside the inner border.
    p->save();
    p->setClipRect(innerRect);

    const qreal iW = innerRect.width();
    const qreal iH = innerRect.height();
    const qreal halfCartouche = iW * 0.308; // Central pointed cartouche occupies ~61.6% width

    // 2. Symmetrical Left & Right arabesque wings (drawn once for the left wing, mirrored for right!).
    auto drawWing = [&](qreal sign) {
        p->save();
        p->translate(cx, cy);
        p->scale(sign, 1.0); // sign = +1 draws right wing (+x), -1 mirrors onto left wing (-x)

        const qreal edgeX = iW * 0.5;          // outer vertical border of wing
        const qreal tipX = halfCartouche;      // pointed cusp tip of central cartouche
        const qreal wingSpan = edgeX - tipX;
        const qreal rx = tipX + wingSpan * 0.45; // horizontal center of the floral rosette
        const qreal halfH = iH * 0.5;

        // 2a. Delicate scalloped border trefoils & curling corner tendrils along top & bottom rails.
        auto drawRailFlourishes = [&](qreal ySign) {
            p->save();
            p->scale(1.0, ySign);
            const qreal railY = halfH;

            // Symmetrical twin curling leaf-scrolls arching from the rosette toward the rails.
            QPainterPath scroll;
            const qreal sx0 = rx - wingSpan * 0.25;
            const qreal sx1 = rx + wingSpan * 0.26;
            scroll.moveTo(rx, railY * 0.56);
            scroll.cubicTo(rx - wingSpan * 0.08, railY * 0.94,
                           sx0 + wingSpan * 0.06, railY * 0.95,
                           sx0, railY * 0.70);
            scroll.cubicTo(sx0 - wingSpan * 0.04, railY * 0.54,
                           sx0 + wingSpan * 0.05, railY * 0.56,
                           sx0 + wingSpan * 0.03, railY * 0.68);

            scroll.moveTo(rx, railY * 0.56);
            scroll.cubicTo(rx + wingSpan * 0.08, railY * 0.94,
                           sx1 - wingSpan * 0.06, railY * 0.95,
                           sx1, railY * 0.70);
            scroll.cubicTo(sx1 + wingSpan * 0.04, railY * 0.54,
                           sx1 - wingSpan * 0.05, railY * 0.56,
                           sx1 - wingSpan * 0.03, railY * 0.68);

            // Graceful inner vine curling into the concave shoulder of the central cartouche.
            scroll.moveTo(tipX + wingSpan * 0.05, railY * 0.28);
            scroll.cubicTo(tipX + wingSpan * 0.12, railY * 0.72,
                           tipX - wingSpan * 0.06, railY * 0.88,
                           tipX - wingSpan * 0.14, railY * 0.84);

            p->setPen(QPen(strokeSoft, penFine, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(Qt::NoBrush);
            p->drawPath(scroll);

            // Little scalloped arabesque crest arches perched along the top/bottom border above the rosette.
            QPainterPath railCrest;
            const qreal cw = wingSpan * 0.16;
            railCrest.moveTo(rx - cw, railY);
            railCrest.quadTo(rx - cw * 0.55, railY * 0.72, rx - cw * 0.22, railY * 0.86);
            railCrest.quadTo(rx, railY * 0.62, rx + cw * 0.22, railY * 0.86);
            railCrest.quadTo(rx + cw * 0.55, railY * 0.72, rx + cw, railY);
            p->setPen(QPen(strokeCol, penFine * 0.92, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(petalHi);
            p->drawPath(railCrest);

            // Small golden pearl accents tucked beside the rosette shoulders.
            p->setPen(Qt::NoPen);
            p->setBrush(strokeCol);
            const qreal dotR = qBound(0.9, iH * 0.026, 1.8);
            p->drawEllipse(QPointF(rx - wingSpan * 0.16, railY * 0.78), dotR, dotR);
            p->drawEllipse(QPointF(rx + wingSpan * 0.16, railY * 0.78), dotR, dotR);
            p->restore();
        };
        drawRailFlourishes(1.0);
        drawRailFlourishes(-1.0);

        // 2b. Flanking horizontal palmette / lotus buds pointing toward cartouche tip & outer end-cap.
        auto drawSideBud = [&](qreal bx, qreal dirX, qreal budLen, qreal budH) {
            QPainterPath bud;
            bud.moveTo(bx, 0.0);
            bud.cubicTo(bx + dirX * budLen * 0.35, -budH,
                        bx + dirX * budLen * 0.75, -budH * 0.72,
                        bx + dirX * budLen, 0.0);
            bud.cubicTo(bx + dirX * budLen * 0.75, budH * 0.72,
                        bx + dirX * budLen * 0.35, budH,
                        bx, 0.0);
            bud.closeSubpath();
            p->setPen(QPen(strokeCol, penFine, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(petalHi);
            p->drawPath(bud);

            // Inner leaf vein dot.
            p->setPen(Qt::NoPen);
            p->setBrush(strokeCol);
            const qreal dr = qBound(0.9, budH * 0.22, 1.9);
            p->drawEllipse(QPointF(bx + dirX * budLen * 0.45, 0.0), dr, dr);
        };
        const qreal medR = qMin(iH * 0.30, wingSpan * 0.22);
        drawSideBud(rx - medR * 0.92, -1.0, wingSpan * 0.20, medR * 0.56);
        drawSideBud(rx + medR * 0.92,  1.0, wingSpan * 0.20, medR * 0.56);

        // 2c. Intricate 8-petal Islamic floral medallion (rosette) centered in the wing.
        QPainterPath rosette;
        constexpr int kPetals = 8;
        constexpr qreal kTwoPi = 6.283185307179586;
        for (int k = 0; k < kPetals; ++k) {
            const qreal a0 = (kTwoPi * k) / kPetals;
            const qreal aMid = (kTwoPi * (k + 0.5)) / kPetals;
            const qreal a1 = (kTwoPi * (k + 1)) / kPetals;
            const qreal rIn = medR * 0.62;
            const qreal rOut = medR * 1.06;
            const QPointF p0(rx + std::cos(a0) * rIn, std::sin(a0) * rIn);
            const QPointF pTip(rx + std::cos(aMid) * rOut, std::sin(aMid) * rOut);
            const QPointF p1(rx + std::cos(a1) * rIn, std::sin(a1) * rIn);
            const QPointF c0(rx + std::cos(a0 + 0.16) * (rOut * 0.92), std::sin(a0 + 0.16) * (rOut * 0.92));
            const QPointF c1(rx + std::cos(a1 - 0.16) * (rOut * 0.92), std::sin(a1 - 0.16) * (rOut * 0.92));
            if (k == 0)
                rosette.moveTo(p0);
            rosette.quadTo(c0, pTip);
            rosette.quadTo(c1, p1);
        }
        rosette.closeSubpath();

        p->setPen(QPen(strokeCol, penFine * 1.05, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(petalHi);
        p->drawPath(rosette);

        // Inner circular ring & golden core jewel.
        p->setBrush(centerFill);
        p->setPen(QPen(strokeCol, penFine * 0.95));
        p->drawEllipse(QPointF(rx, 0.0), medR * 0.50, medR * 0.50);

        p->setBrush(wingFill);
        p->setPen(QPen(strokeCol, penFine * 0.85));
        p->drawEllipse(QPointF(rx, 0.0), medR * 0.26, medR * 0.26);

        p->setPen(Qt::NoPen);
        p->setBrush(strokeCol);
        p->drawEllipse(QPointF(rx, 0.0), qMax(1.1, medR * 0.11), qMax(1.1, medR * 0.11));

        // 2d. Outer scalloped ogee end-cap anchored cleanly to the vertical frame border.
        const qreal capDepth = qMin(wingSpan * 0.26, iH * 0.44);
        QPainterPath endCap;
        endCap.moveTo(edgeX + 1.0, -halfH * 0.82);
        endCap.cubicTo(edgeX - capDepth * 0.22, -halfH * 0.72,
                       edgeX - capDepth * 0.30, -halfH * 0.34,
                       edgeX - capDepth, 0.0);
        endCap.cubicTo(edgeX - capDepth * 0.30, halfH * 0.34,
                       edgeX - capDepth * 0.22, halfH * 0.72,
                       edgeX + 1.0, halfH * 0.82);
        endCap.closeSubpath();

        p->setPen(QPen(strokeCol, penMain * 0.92, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(centerFill);
        p->drawPath(endCap);

        // Delicate inner echo line inside the outer end-cap.
        QPainterPath endCapIn;
        const qreal inDepth = capDepth * 0.68;
        endCapIn.moveTo(edgeX + 1.0, -halfH * 0.58);
        endCapIn.cubicTo(edgeX - inDepth * 0.22, -halfH * 0.48,
                         edgeX - inDepth * 0.32, -halfH * 0.22,
                         edgeX - inDepth, 0.0);
        endCapIn.cubicTo(edgeX - inDepth * 0.32, halfH * 0.22,
                         edgeX - inDepth * 0.22, halfH * 0.48,
                         edgeX + 1.0, halfH * 0.58);
        p->setPen(QPen(strokeSoft, penFine * 0.85));
        p->setBrush(Qt::NoBrush);
        p->drawPath(endCapIn);

        p->restore();
    };

    drawWing(1.0);
    drawWing(-1.0);

    // 3. Central Pointed Scalloped Ogival Cartouche (Unwan) holding the Surah title.
    auto buildCartouchePath = [&](qreal halfW, qreal halfH) -> QPainterPath {
        const qreal shoulder = qMin(halfW * 0.22, halfH * 0.92);
        const qreal flatX = halfW - shoulder;
        QPainterPath path;
        // Start top-left flat corner -> top-right flat corner
        path.moveTo(cx - flatX, cy - halfH);
        path.lineTo(cx + flatX, cy - halfH);
        // Right graceful S-ogee scalloped cusp
        path.cubicTo(cx + flatX + shoulder * 0.44, cy - halfH,
                     cx + flatX + shoulder * 0.48, cy - halfH * 0.28,
                     cx + halfW, cy);
        path.cubicTo(cx + flatX + shoulder * 0.48, cy + halfH * 0.28,
                     cx + flatX + shoulder * 0.44, cy + halfH,
                     cx + flatX, cy + halfH);
        // Bottom rail right -> left
        path.lineTo(cx - flatX, cy + halfH);
        // Left graceful S-ogee scalloped cusp
        path.cubicTo(cx - flatX - shoulder * 0.44, cy + halfH,
                     cx - flatX - shoulder * 0.48, cy + halfH * 0.28,
                     cx - halfW, cy);
        path.cubicTo(cx - flatX - shoulder * 0.48, cy - halfH * 0.28,
                     cx - flatX - shoulder * 0.44, cy - halfH,
                     cx - flatX, cy - halfH);
        path.closeSubpath();
        return path;
    };

    const qreal cartHalfH = iH * 0.455;
    const QPainterPath cartOuter = buildCartouchePath(halfCartouche, cartHalfH);
    const QPainterPath cartInner = buildCartouchePath(halfCartouche - gap * 1.15, cartHalfH - gap * 0.62);

    p->setPen(QPen(strokeCol, penMain, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(centerFill);
    p->drawPath(cartOuter);

    p->setPen(QPen(strokeSoft, penFine * 0.82, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPath(cartInner);

    p->restore(); // unclip innerRect

    // 4. Crisp double rectangular outer borders drawn cleanly on top.
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(strokeCol, penFine, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p->drawRect(innerRect);
    p->setPen(QPen(strokeCol, penMain, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p->drawRect(outerRect);

    // 5. Clean modern calligraphic Surah title (DigitalKhatt New Madina, unified plain alifs)
    // optically centered inside the golden cartouche via exact ink bounds, rendered natively
    // with QPainter::drawText (non-zero fill) so overlapping cursive letter joins stay 100% solid!
    QString cleanTitle = titleText;
    cleanTitle.replace(QChar(0x0671), QChar(0x0627));
    QFont titleFont = baseFont;
    titleFont.setPixelSize(64);
    titleFont.setHintingPreference(QFont::PreferNoHinting);

    QPainterPath titlePath;
    titlePath.addText(0.0, 0.0, titleFont, cleanTitle);
    const QRectF br = titlePath.boundingRect();
    if (br.width() > 2.0 && br.height() > 2.0) {
        const qreal maxTitleH = cartHalfH * 1.48;
        const qreal maxTitleW = (halfCartouche - cartHalfH * 0.85) * 1.82;
        const qreal sc = qMin(maxTitleH / br.height(), maxTitleW / br.width());
        p->save();
        p->translate(cx, cy);
        p->scale(sc, sc);
        p->translate(-br.center());
        p->setFont(titleFont);
        p->setPen(palette.ink);
        p->drawText(QPointF(0.0, 0.0), cleanTitle);
        p->restore();
    }

    p->restore();
}

// Renders the exact Uthman Taha Madinah Mushaf standalone Basmalah drawing via
// DigitalKhatt New Madina's built-in OpenType `basm` calligraphic feature!
void paintCalligraphicBasmala(QPainter *p,
                              qreal cx,
                              qreal yCenter,
                              qreal targetW,
                              qreal lineH,
                              qreal refScale,
                              const QString &fontFamily,
                              const QColor &ink) {
    // Authentic standalone Madinah Mushaf Basmalah (plain alifs without wasl hook, Quranic sukun)
    // shaped through DigitalKhatt New Madina's `basm=1` feature for the exact sweeping calligraphy.
    static const QString kMadinaBasmala = QStringLiteral("بِسۡمِ اللَّهِ الرَّحۡمَٰنِ الرَّحِيمِ");
    constexpr qreal kRenderPx = 48.0;
    QFont basmFont(fontFamily);
    basmFont.setPixelSize(int(kRenderPx));
    basmFont.setHintingPreference(QFont::PreferNoHinting);
    basmFont.setFeature(QFont::Tag("basm"), 1);

    const QFontMetricsF bfm(basmFont);
    const qreal rawW = bfm.horizontalAdvance(kMadinaBasmala);
    const QRectF tight = bfm.tightBoundingRect(kMadinaBasmala);

    // Match the classic Madinah Mushaf Basmalah span (~58-64% of column width) with clean vertical fit.
    qreal sc = refScale * 1.03;
    if (rawW > 1.0 && rawW * sc > targetW * 0.72)
        sc = (targetW * 0.72) / rawW;
    if (tight.height() > 1.0 && tight.height() * sc > lineH * 0.90)
        sc = (lineH * 0.90) / tight.height();

    // Optically center using tight ink bounds so the sweeping nun bowl never looks too low.
    const qreal opticalDy = -(tight.top() + tight.bottom()) * 0.5 * sc;

    p->save();
    p->translate(cx, yCenter + opticalDy);
    p->scale(sc, sc);
    p->setFont(basmFont);
    p->setPen(ink);
    p->drawText(QPointF(-rawW * 0.5, 0.0), kMadinaBasmala);
    p->restore();
}

} // namespace

QString MushafRenderer::arabicDigits(int value) {
    if (value <= 0)
        return {};
    static const QChar digits[10] = {
        QChar(0x0660), QChar(0x0661), QChar(0x0662), QChar(0x0663), QChar(0x0664),
        QChar(0x0665), QChar(0x0666), QChar(0x0667), QChar(0x0668), QChar(0x0669)
    };
    const QString s = QString::number(value);
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        const int d = c.unicode() - '0';
        out.append((d >= 0 && d <= 9) ? digits[d] : c);
    }
    return out;
}

QImage MushafRenderer::renderPage(const QVariantMap &page,
                                  const QSize &logicalSize,
                                  qreal dpr,
                                  const QString &fontFamily,
                                  const QString &spineSide,
                                  const Palette &palette,
                                  const QString &selectedKey,
                                  const QStringList &bookmarkKeys,
                                  QVector<HitBox> *outHitBoxes) {
    if (outHitBoxes)
        outHitBoxes->clear();

    const int pw = qMax(4, qRound(logicalSize.width() * dpr));
    const int ph = qMax(4, qRound(logicalSize.height() * dpr));
    QImage image(pw, ph, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);

    const qreal w = logicalSize.width();
    const qreal h = logicalSize.height();

    QPainter painter(&image);
    QPainter *p = &painter;
    p->setRenderHint(QPainter::Antialiasing, false);
    p->setRenderHints(QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform, true);

    // Pure matte paper surface spanning the entire leaf — zero decorative borders.
    QLinearGradient paperGrad(0, 0, 0, h);
    paperGrad.setColorAt(0.0, palette.paper);
    paperGrad.setColorAt(1.0, palette.paperEdge);
    p->fillRect(QRectF(0, 0, w, h), paperGrad);

    const int pageNum = page.value("number").toInt();
    if (pageNum <= 0) {
        painter.end();
        QImage gpuReady = image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        gpuReady.setDevicePixelRatio(dpr);
        return gpuReady;
    }

    // Authentic Madinah text-block aspect ratio centered comfortably inside the leaf,
    // preserving generous 15-line vertical breathing room while keeping calligraphy lush.
    const qreal targetW = qMax(120.0, qMin(w * 0.82, h * 0.565));
    const qreal padX = (w - targetW) * 0.5;
    const qreal rightX = padX + targetW;

    // Subtle bookmark ribbon tab at the top edge if user bookmarked this page.
    if (page.value("bookmarked").toBool()) {
        const qreal tabX = (spineSide == "right") ? padX : (rightX - 9.0);
        QColor ribbon = palette.accent;
        ribbon.setAlphaF(0.88);
        p->fillRect(QRectF(tabX, 0, 9.0, 26.0), ribbon);
    }

    // Always render DigitalKhatt New Madina at 48px with PreferNoHinting and scale via
    // QPainter so FreeType's CFF2 small-size threshold (< 32px) is never triggered and
    // calligraphic curves stay smooth without pixel-grid hinting notches.
    const qreal renderPx = 48.0;
    QFont baseFont(fontFamily);
    baseFont.setPixelSize(int(renderPx));
    baseFont.setHintingPreference(QFont::PreferNoHinting);
    const QFontMetricsF baseFm(baseFont);
    const qreal baseFmH = baseFm.height();
    const qreal tatweelAdv = qMax(4.0, baseFm.horizontalAdvance(QStringLiteral("\u0640")));

    // -------------------- MINIMAL HEADER (Surah + Juz') --------------------
    const qreal headerY = h * 0.024;
    const qreal headerH = qMax(22.0, h * 0.036);
    const qreal headerScale = qBound(0.28, (targetW * 0.036) / renderPx, 0.55);

    const QString surahArabic = page.value("surahArabic").toString();
    if (!surahArabic.isEmpty()) {
        p->save();
        p->translate(rightX, headerY + headerH * 0.5);
        p->scale(headerScale, headerScale);
        p->setFont(baseFont);
        p->setPen(palette.subtle);
        const qreal sw = baseFm.horizontalAdvance(surahArabic);
        p->drawText(QRectF(-sw - 16, -baseFmH * 0.55, sw + 16, baseFmH * 1.1),
                    Qt::AlignRight | Qt::AlignVCenter, surahArabic);
        p->restore();
    }

    QFont digitFont(QStringLiteral("Amiri"));
    digitFont.setPixelSize(qMax(14, qRound(targetW * 0.032)));
    const int juz = page.value("juz", 1).toInt();
    {
        const QFontMetricsF dfm(digitFont);
        const QString juzNum = arabicDigits(juz);
        const qreal numW = dfm.horizontalAdvance(juzNum);

        p->setFont(digitFont);
        p->setPen(palette.subtle);
        p->drawText(QRectF(padX, headerY, numW + 4, headerH), Qt::AlignLeft | Qt::AlignVCenter, juzNum);

        const QString juzWord = QStringLiteral("الجزء");
        const qreal jw = baseFm.horizontalAdvance(juzWord);
        p->save();
        p->translate(padX + numW + 7.0, headerY + headerH * 0.5);
        p->scale(headerScale, headerScale);
        p->setFont(baseFont);
        p->setPen(palette.subtle);
        p->drawText(QRectF(0, -baseFmH * 0.55, jw + 16, baseFmH * 1.1),
                    Qt::AlignLeft | Qt::AlignVCenter, juzWord);
        p->restore();
    }

    // -------------------- MINIMAL FOOTER (Page Number) --------------------
    const qreal footerH = qMax(20.0, h * 0.032);
    const qreal footerY = h - footerH - h * 0.018;
    {
        p->setFont(digitFont);
        p->setPen(palette.subtle);
        p->drawText(QRectF(padX, footerY, targetW, footerH), Qt::AlignCenter, arabicDigits(pageNum));
    }

    // -------------------- 15-LINE MADINAH CALLIGRAPHY --------------------
    const QVariantList lines = page.value("lines").toList();
    const bool opening = (pageNum == 1 || pageNum == 2);
    const qreal topY = headerY + headerH + h * 0.010;
    const qreal bottomY = footerY - h * 0.010;
    const qreal bodyH = qMax(100.0, bottomY - topY);

    QSet<QString> bookmarkedSet;
    for (const QString &k : bookmarkKeys)
        bookmarkedSet.insert(k);

    const qreal standardLineH = bodyH / 15.0;
    const qreal standardScale = qMin(targetW / 805.0, (standardLineH * 0.61) / renderPx);

    if (opening) {
        QVariantList visibleLines;
        for (const QVariant &lv : lines) {
            if (lv.toMap().value("kind").toString() != "empty")
                visibleLines.append(lv);
        }
        const int count = visibleLines.size();
        // Tightened, harmonious opening line rhythm (still airier than 15-line pages without
        // excessive vertical gaps) centered cleanly on the page.
        const qreal lineH = qMin(bodyH / qMax(1, count + 1), bodyH * 0.084);
        const qreal totalH = lineH * count;
        const qreal startY = topY + (bodyH - totalH) * 0.5;
        // Identical harmonious font scale for both Page 1 (Al-Fatihah) and Page 2 (Al-Baqarah).
        qreal openScale = qMin(targetW / 740.0, (lineH * 0.72) / renderPx);

        for (const QVariant &lv : visibleLines) {
            const QVariantMap lo = lv.toMap();
            if (lo.value("kind").toString() != "text")
                continue;
            QStringList tokens;
            for (const QVariant &wv : lo.value("words").toList())
                tokens.append(parseWord(wv.toMap()).text);
            const qreal tw = baseFm.horizontalAdvance(tokens.join(QChar(0x0020)));
            if (tw * openScale > targetW * 0.94)
                openScale = (targetW * 0.94) / tw;
        }

        // Keep word spacing tight and natural on the special opening spread.
        QFont openFont(fontFamily);
        openFont.setPixelSize(int(renderPx));
        openFont.setHintingPreference(QFont::PreferNoHinting);
        openFont.setWordSpacing(-renderPx * 0.04);
        const QFontMetricsF openFm(openFont);

        for (int i = 0; i < count; ++i) {
            const QVariantMap lo = visibleLines[i].toMap();
            const QString kind = lo.value("kind").toString();
            const qreal yCenter = startY + i * lineH + lineH * 0.5;

            if (kind == "heading") {
                const QString txt = lo.value("text").toString();
                const int surahNum = lo.value("surah").toInt();
                // Match the exact same banner height & calligraphy size as every other Surah!
                paintSurahBanner(p, padX, yCenter, targetW, standardLineH * 0.92, surahNum, txt,
                                 baseFont, baseFm, standardScale * 1.02, palette);
                continue;
            }
            if (kind == "basmala") {
                paintCalligraphicBasmala(p, padX + targetW * 0.5, yCenter, targetW, standardLineH,
                                         standardScale, fontFamily, palette.ink);
                continue;
            }

            const QVariantList wList = lo.value("words").toList();
            QVector<ParsedWord> parsed;
            QStringList tokens;
            parsed.reserve(wList.size());
            tokens.reserve(wList.size());
            for (const QVariant &wv : wList) {
                ParsedWord pwItem = parseWord(wv.toMap());
                tokens.append(pwItem.text);
                parsed.append(pwItem);
            }

            // Al-Fatihah 1:1 is marked as an ayah with ۝١ — render it with the EXACT same
            // Madinah calligraphic Basmalah drawing (`basm=1`) as Surahs 2–114 while keeping
            // the ۝١ ayah medallion, selection highlight, bookmark bar, and click hitbox!
            const bool isFatihahBasmala = (pageNum == 1 && !parsed.isEmpty()
                                           && parsed.first().key == QLatin1String("1:1")
                                           && parsed.last().end);
            if (isFatihahBasmala) {
                static const QString kMadinaBasmala = QStringLiteral("بِسۡمِ اللَّهِ الرَّحۡمَٰنِ الرَّحِيمِ");
                const QString endMark = parsed.last().text; // ۝١

                QFont basmFont(fontFamily);
                basmFont.setPixelSize(int(renderPx));
                basmFont.setHintingPreference(QFont::PreferNoHinting);
                basmFont.setFeature(QFont::Tag("basm"), 1);
                const QFontMetricsF bfm(basmFont);

                const qreal basmW = bfm.horizontalAdvance(kMadinaBasmala);
                const QRectF tight = bfm.tightBoundingRect(kMadinaBasmala);
                const qreal markW = baseFm.horizontalAdvance(endMark);
                const qreal markDispW = markW * openScale;
                const qreal gapDisp = renderPx * 0.24 * openScale;

                qreal sc = standardScale * 1.03;
                if (basmW > 1.0 && basmW * sc > targetW * 0.72)
                    sc = (targetW * 0.72) / basmW;
                if (basmW * sc + gapDisp + markDispW > targetW * 0.92)
                    sc = (targetW * 0.92 - gapDisp - markDispW) / qMax(1.0, basmW);
                if (tight.height() > 1.0 && tight.height() * sc > standardLineH * 0.90)
                    sc = (standardLineH * 0.90) / tight.height();

                const qreal basmDispW = basmW * sc;
                const qreal fullW = markDispW + gapDisp + basmDispW;
                const qreal cx = padX + targetW * 0.5;
                const qreal leftX = cx - fullW * 0.5;
                const qreal basmStartX = leftX + markDispW + gapDisp;
                const qreal opticalDy = -(tight.top() + tight.bottom()) * 0.5 * sc;

                const QRectF box(leftX - 4, yCenter - lineH * 0.44, fullW + 8, lineH * 0.88);
                if (outHitBoxes)
                    outHitBoxes->append({box, QStringLiteral("1:1")});
                if (selectedKey == QLatin1String("1:1")) {
                    QColor hl = palette.accent;
                    hl.setAlphaF(0.16);
                    p->fillRect(box, hl);
                }
                if (bookmarkedSet.contains(QStringLiteral("1:1"))) {
                    QColor bm = palette.accent;
                    bm.setAlphaF(0.82);
                    p->fillRect(QRectF(leftX + markDispW * 0.22, yCenter + lineH * 0.36, markDispW * 0.56, 2.0), bm);
                }

                // Draw exact calligraphic Basmalah (`basm=1`)
                p->save();
                p->translate(basmStartX, yCenter + opticalDy);
                p->scale(sc, sc);
                p->setFont(basmFont);
                p->setPen(palette.ink);
                p->drawText(QPointF(0.0, 0.0), kMadinaBasmala);
                p->restore();

                // Draw illuminated gold ۝١ ayah end medallion cleanly to the left of the Basmalah
                paintGoldAyahMarker(p, leftX + markDispW, yCenter, markW, openScale,
                                    baseFont, baseFmH, endMark, palette);
                continue;
            }

            const QString fullTxt = tokens.join(QChar(0x0020));
            const qreal rawW = openFm.horizontalAdvance(fullTxt);
            const qreal fullW = rawW * openScale;
            const qreal lineRight = padX + (targetW + fullW) * 0.5;

            QVector<qreal> wordWidths(parsed.size());
            qreal sumWW = 0.0;
            for (int wi = 0; wi < parsed.size(); ++wi) {
                wordWidths[wi] = openFm.horizontalAdvance(parsed[wi].text);
                sumWW += wordWidths[wi];
            }
            const qreal spAdv = (parsed.size() > 1
                ? (rawW - sumWW) / qreal(parsed.size() - 1)
                : 0.0) * openScale;
            qreal cursor = lineRight;
            QVector<WaqfPlacement> waqfs;
            for (int wi = 0; wi < parsed.size(); ++wi) {
                const qreal ww = wordWidths[wi] * openScale;
                const QRectF box(cursor - ww - 2, yCenter - lineH * 0.44, ww + 4, lineH * 0.88);
                if (outHitBoxes)
                    outHitBoxes->append({box, parsed[wi].key});
                if (!selectedKey.isEmpty() && parsed[wi].key == selectedKey) {
                    QColor hl = palette.accent;
                    hl.setAlphaF(0.16);
                    p->fillRect(box, hl);
                }
                if (parsed[wi].end && bookmarkedSet.contains(parsed[wi].key)) {
                    QColor bm = palette.accent;
                    bm.setAlphaF(0.82);
                    p->fillRect(QRectF(cursor - ww * 0.78, yCenter + lineH * 0.36, ww * 0.56, 2.0), bm);
                }
                if (!parsed[wi].waqf.isEmpty()) {
                    const bool isEnd = (wi == parsed.size() - 1);
                    const qreal wordLeftX = cursor - ww;
                    const qreal nextWw = isEnd ? 0.0 : (wordWidths[wi + 1] * openScale);
                    waqfs.append({parsed[wi].waqf,
                                  wordLeftX,
                                  isEnd ? 0.0 : (wordLeftX - spAdv - nextWw),
                                  spAdv,
                                  padX,
                                  rightX,
                                  parsed[wi].text,
                                  isEnd ? QString() : parsed[wi + 1].text,
                                  isEnd});
                }
                cursor -= (ww + spAdv);
            }

            drawLineWithGoldAyahMarkers(p, parsed, tokens, fullTxt, rawW, lineRight, yCenter,
                                        openScale, openFont, openFm, openFm.height(), palette);

            const PrevLineGeometry noPrev;
            for (const auto &wq : waqfs)
                paintWaqfMark(p, wq, yCenter, lineH, openScale, baseFont, baseFm, palette.ink, noPrev);
        }
    } else {
        const qreal lineH = bodyH / 15.0;
        const qreal uniformScale = qMin(targetW / 805.0, (lineH * 0.61) / renderPx);
        const qreal baseLineOff = (baseFm.ascent() - baseFm.descent()) * 0.5 - 2.0;
        const qreal desiredAt48 = targetW / uniformScale;

        // Pass 1: Prepare all 15 lines and measure their exact vertical ink envelopes.
        QVector<PreparedLine> pls(lines.size());
        for (int i = 0; i < lines.size(); ++i) {
            const QVariantMap lo = lines[i].toMap();
            PreparedLine &pl = pls[i];
            pl.kind = lo.value("kind").toString();
            pl.yCenter = topY + i * lineH + lineH * 0.5;

            if (pl.kind == "heading") {
                pl.headingText = lo.value("text").toString();
                pl.surahNum = lo.value("surah").toInt();
                continue;
            }
            if (pl.kind != "text")
                continue;

            const QVariantList wList = lo.value("words").toList();
            if (wList.isEmpty())
                continue;

            pl.parsed.reserve(wList.size());
            pl.baseWords.reserve(wList.size());
            for (const QVariant &wv : wList) {
                ParsedWord pwItem = parseWord(wv.toMap());
                pl.baseWords.append(pwItem.text);
                pl.parsed.append(pwItem);
            }
            pl.isText = true;

            const bool nextIsBreak = (i + 1 < lines.size())
                && (lines[i + 1].toMap().value("kind").toString() == "heading"
                    || lines[i + 1].toMap().value("kind").toString() == "empty");
            const bool isSurahEnd = (nextIsBreak || pageNum == 604) && pl.parsed.last().end;

            const QString rawTxt = pl.baseWords.join(QChar(0x0020));
            const qreal rawW = baseFm.horizontalAdvance(rawTxt);
            if (isSurahEnd && rawW < desiredAt48 * 0.65) {
                pl.isCenteredSurahEnd = true;
                pl.words = pl.baseWords;
                pl.txt = rawTxt;
                pl.curW = rawW;
                pl.finalW = rawW;
                pl.font = baseFont;
                pl.lineScale = uniformScale;
                const qreal dispW = rawW * uniformScale;
                pl.lineRight = padX + (targetW + dispW) * 0.5;
                pl.leftX = pl.lineRight - dispW;
            } else {
                // Pure default variable axes (0, 0) + authentic kashida elongation + balanced word spacing.
                layoutJustifiedLine(pl, 0, baseFont, baseFm, renderPx, desiredAt48,
                                    targetW, uniformScale, rightX, tatweelAdv);
            }

            pl.env = measureLineEnvelope(pl.font, pl.txt, pl.leftX, padX, targetW, pl.lineScale, baseLineOff);
        }

        // Layer 2: Calligraphic kashida collision avoidance — when a deep descender (غ/ع/ج/ي/ۭ)
        // on line i lands directly above a tall ascender/shadda (كَّ/لَّ/أَ) on line i+1 and either
        // line has kashida room, redistribute kashidas right- or left-biased to slide them clear
        // horizontally while preserving the exact uniform 15-line grid!
        for (int i = 0; i + 1 < pls.size(); ++i) {
            if (!pls[i].isText || !pls[i + 1].isText)
                continue;
            qreal curOv = pairInkOverlap(pls[i].env, pls[i].yCenter, pls[i + 1].env, pls[i + 1].yCenter);
            if (curOv <= -1.0)
                continue;

            auto tryKashidaShift = [&](int idx) {
                if (!pls[idx].hasKashidaRoom || pls[idx].isCenteredSurahEnd)
                    return;
                qreal bestWorst = curOv;
                if (idx > 0 && pls[idx - 1].isText)
                    bestWorst = qMax(bestWorst, pairInkOverlap(pls[idx - 1].env, pls[idx - 1].yCenter, pls[idx].env, pls[idx].yCenter));
                if (idx + 1 < pls.size() && pls[idx + 1].isText)
                    bestWorst = qMax(bestWorst, pairInkOverlap(pls[idx].env, pls[idx].yCenter, pls[idx + 1].env, pls[idx + 1].yCenter));

                PreparedLine bestCand = pls[idx];
                bool improved = false;
                for (int mode : {1, 2}) {
                    PreparedLine cand = pls[idx];
                    layoutJustifiedLine(cand, mode, baseFont, baseFm, renderPx, desiredAt48,
                                        targetW, uniformScale, rightX, tatweelAdv);
                    cand.env = measureLineEnvelope(cand.font, cand.txt, cand.leftX, padX, targetW, cand.lineScale, baseLineOff);
                    qreal worstPair = -1e9;
                    if (idx > 0 && pls[idx - 1].isText)
                        worstPair = qMax(worstPair, pairInkOverlap(pls[idx - 1].env, pls[idx - 1].yCenter, cand.env, cand.yCenter));
                    if (idx + 1 < pls.size() && pls[idx + 1].isText)
                        worstPair = qMax(worstPair, pairInkOverlap(cand.env, cand.yCenter, pls[idx + 1].env, pls[idx + 1].yCenter));
                    if (worstPair < bestWorst - 1.0) {
                        bestWorst = worstPair;
                        bestCand = cand;
                        improved = true;
                    }
                }
                if (improved)
                    pls[idx] = bestCand;
            };

            tryKashidaShift(i);
            curOv = pairInkOverlap(pls[i].env, pls[i].yCenter, pls[i + 1].env, pls[i + 1].yCenter);
            if (curOv > -1.0)
                tryKashidaShift(i + 1);
        }

        // Layer 3: Subtle elastic micro-baseline relaxation for the rare dense-vs-dense line pair
        // that still has < 1.5 px air gap after Layer 1 & Layer 2 — borrows 1–5 px from adjacent
        // spacious gaps so zero descenders/ascenders ever touch across all 604 pages.
        bool needElastic = false;
        for (int i = 0; i + 1 < pls.size(); ++i) {
            if (pls[i].isText && pls[i + 1].isText
                && pairInkOverlap(pls[i].env, pls[i].yCenter, pls[i + 1].env, pls[i + 1].yCenter) > -1.5) {
                needElastic = true;
                break;
            }
        }
        if (needElastic) {
            QVector<qreal> y0(pls.size());
            for (int i = 0; i < pls.size(); ++i)
                y0[i] = pls[i].yCenter;
            const qreal maxDrift = lineH * 0.11;
            const qreal targetGap = 2.0;
            for (int iter = 0; iter < 12; ++iter) {
                bool changed = false;
                for (int i = 0; i + 1 < pls.size(); ++i) {
                    if (!pls[i].isText || !pls[i + 1].isText)
                        continue;
                    const qreal ov = pairInkOverlap(pls[i].env, pls[i].yCenter, pls[i + 1].env, pls[i + 1].yCenter);
                    const qreal push = ov + targetGap;
                    if (push <= 0.1)
                        continue;
                    const qreal half = push * 0.55;
                    const bool upperPinned = (i == 0 || !pls[i - 1].isText);
                    const bool lowerPinned = (i + 1 == pls.size() - 1 || !pls[i + 2].isText);
                    const qreal upLim = y0[i] - (upperPinned ? maxDrift * 0.35 : maxDrift);
                    const qreal dnLim = y0[i + 1] + (lowerPinned ? maxDrift * 0.35 : maxDrift);
                    qreal newUp = qMax(upLim, pls[i].yCenter - half);
                    qreal newDn = qMin(dnLim, pls[i + 1].yCenter + half);
                    if (i > 0 && pls[i - 1].isText) {
                        const qreal ovPrev = pairInkOverlap(pls[i - 1].env, pls[i - 1].yCenter, pls[i].env, newUp);
                        if (ovPrev > -1.5)
                            newUp = qMin(pls[i].yCenter, newUp + (ovPrev + 1.5) * 0.5);
                    }
                    if (i + 2 < pls.size() && pls[i + 2].isText) {
                        const qreal ovNext = pairInkOverlap(pls[i + 1].env, newDn, pls[i + 2].env, pls[i + 2].yCenter);
                        if (ovNext > -1.5)
                            newDn = qMax(pls[i + 1].yCenter, newDn - (ovNext + 1.5) * 0.5);
                    }
                    if (newUp < pls[i].yCenter - 0.05 || newDn > pls[i + 1].yCenter + 0.05) {
                        pls[i].yCenter = newUp;
                        pls[i + 1].yCenter = newDn;
                        changed = true;
                    }
                }
                if (!changed)
                    break;
            }
        }

        // Pass 2: Paint all 15 lines, selection/bookmark highlights, hitboxes, and 2D ink-aware waqf marks.
        PrevLineGeometry prevLine;
        const bool needHitBoxesOrHighlights = (outHitBoxes != nullptr) || !selectedKey.isEmpty() || !bookmarkedSet.isEmpty();

        for (int i = 0; i < pls.size(); ++i) {
            const PreparedLine &pl = pls[i];
            const qreal yCenter = pl.yCenter;

            if (pl.kind == "empty") {
                prevLine.valid = false;
                continue;
            }
            if (pl.kind == "heading") {
                paintSurahBanner(p, padX, yCenter, targetW, lineH * 0.92, pl.surahNum, pl.headingText,
                                 baseFont, baseFm, uniformScale * 1.02, palette);
                prevLine.valid = false;
                continue;
            }
            if (pl.kind == "basmala") {
                paintCalligraphicBasmala(p, padX + targetW * 0.5, yCenter, targetW, lineH,
                                         uniformScale, fontFamily, palette.ink);
                prevLine.valid = false;
                continue;
            }
            if (!pl.isText) {
                prevLine.valid = false;
                continue;
            }

            QVector<WaqfPlacement> waqfs;
            if (pl.isCenteredSurahEnd) {
                qreal cursor = pl.lineRight;
                const qreal spaceW = baseFm.horizontalAdvance(QStringLiteral(" ")) * pl.lineScale;
                for (int wi = 0; wi < pl.parsed.size(); ++wi) {
                    const qreal ww = baseFm.horizontalAdvance(pl.words[wi]) * pl.lineScale;
                    const QRectF box(cursor - ww - 2, yCenter - lineH * 0.46, ww + 4, lineH * 0.92);
                    if (outHitBoxes)
                        outHitBoxes->append({box, pl.parsed[wi].key});
                    if (!selectedKey.isEmpty() && pl.parsed[wi].key == selectedKey) {
                        QColor hl = palette.accent;
                        hl.setAlphaF(0.16);
                        p->fillRect(box, hl);
                    }
                    if (!pl.parsed[wi].waqf.isEmpty()) {
                        const bool isEnd = (wi == pl.parsed.size() - 1);
                        const qreal wordLeftX = cursor - ww;
                        const qreal nextWw = isEnd ? 0.0 : (baseFm.horizontalAdvance(pl.words[wi + 1]) * pl.lineScale);
                        waqfs.append({pl.parsed[wi].waqf,
                                      wordLeftX,
                                      isEnd ? 0.0 : (wordLeftX - spaceW - nextWw),
                                      spaceW,
                                      padX,
                                      rightX,
                                      pl.words[wi],
                                      isEnd ? QString() : pl.words[wi + 1],
                                      isEnd});
                    }
                    cursor -= (ww + spaceW);
                }
                drawLineWithGoldAyahMarkers(p, pl.parsed, pl.words, pl.txt, pl.curW, pl.lineRight, yCenter,
                                            pl.lineScale, baseFont, baseFm, baseFmH, palette);
            } else {
                const int spaces = pl.words.size() - 1;
                const QFontMetricsF lineFm = (pl.ws > 0.0) ? QFontMetricsF(pl.font) : baseFm;
                if (needHitBoxesOrHighlights) {
                    QVector<qreal> wordWidths(pl.parsed.size());
                    qreal sumWW = 0.0;
                    for (int wi = 0; wi < pl.parsed.size(); ++wi) {
                        wordWidths[wi] = lineFm.horizontalAdvance(pl.words[wi]);
                        sumWW += wordWidths[wi];
                    }
                    const qreal spAdv = (spaces > 0 ? (pl.finalW - sumWW) / qreal(spaces) : 0.0) * pl.lineScale;
                    qreal cursor = rightX;
                    for (int wi = 0; wi < pl.parsed.size(); ++wi) {
                        const qreal ww = wordWidths[wi] * pl.lineScale;
                        const QRectF box(cursor - ww - 2, yCenter - lineH * 0.47, ww + 4, lineH * 0.94);
                        if (outHitBoxes)
                            outHitBoxes->append({box, pl.parsed[wi].key});
                        if (!selectedKey.isEmpty() && pl.parsed[wi].key == selectedKey) {
                            QColor hl = palette.accent;
                            hl.setAlphaF(0.16);
                            p->fillRect(box, hl);
                        }
                        if (pl.parsed[wi].end && bookmarkedSet.contains(pl.parsed[wi].key)) {
                            QColor bm = palette.accent;
                            bm.setAlphaF(0.82);
                            p->fillRect(QRectF(cursor - ww * 0.78, yCenter + lineH * 0.38, ww * 0.56, 2.0), bm);
                        }
                        if (!pl.parsed[wi].waqf.isEmpty()) {
                            const bool isEnd = (wi == pl.parsed.size() - 1);
                            const qreal wordLeftX = cursor - ww;
                            const qreal nextWw = isEnd ? 0.0 : (wordWidths[wi + 1] * pl.lineScale);
                            waqfs.append({pl.parsed[wi].waqf,
                                          wordLeftX,
                                          isEnd ? 0.0 : (wordLeftX - spAdv - nextWw),
                                          spAdv,
                                          padX,
                                          rightX,
                                          pl.words[wi],
                                          isEnd ? QString() : pl.words[wi + 1],
                                          isEnd});
                        }
                        cursor -= (ww + spAdv);
                    }
                } else {
                    const qreal spAdv = (baseFm.horizontalAdvance(QStringLiteral(" ")) + pl.ws) * pl.lineScale;
                    for (int wi = 0; wi < pl.parsed.size(); ++wi) {
                        if (pl.parsed[wi].waqf.isEmpty())
                            continue;
                        const bool isEnd = (wi == pl.parsed.size() - 1);
                        const QString prefix = pl.words.mid(0, wi + 1).join(QChar(0x0020));
                        const qreal prefixW = (baseFm.horizontalAdvance(prefix) + qreal(wi) * pl.ws) * pl.lineScale;
                        const qreal wordLeftX = rightX - prefixW;
                        const qreal nextWw = isEnd ? 0.0 : (baseFm.horizontalAdvance(pl.words[wi + 1]) * pl.lineScale);
                        waqfs.append({pl.parsed[wi].waqf,
                                      wordLeftX,
                                      isEnd ? 0.0 : (wordLeftX - spAdv - nextWw),
                                      spAdv,
                                      padX,
                                      rightX,
                                      pl.words[wi],
                                      isEnd ? QString() : pl.words[wi + 1],
                                      isEnd});
                    }
                }

                drawLineWithGoldAyahMarkers(p, pl.parsed, pl.words, pl.txt, pl.finalW, rightX, yCenter,
                                            pl.lineScale, pl.font, lineFm, baseFmH, palette);
            }

            for (const auto &wq : waqfs)
                paintWaqfMark(p, wq, yCenter, lineH, pl.lineScale, baseFont, baseFm, palette.ink, prevLine);

            prevLine = {true, pl.txt, pl.font, pl.leftX, yCenter, pl.lineScale, baseLineOff};
        }
    }

    // Hyper-realistic PBR open-book spine gutter & gentle page-arch curvature lighting:
    // 1. Subtle warm luminous paper crest where the arched page catches overhead light,
    // 2. Smooth exponential warm-sepia V-valley slope dipping into the binding (asymmetric
    //    directional light so the two facing slopes read unmistakably as 3D curved paper),
    // 3. Soft velvety binding ambient occlusion crease (zero harsh solid black bar!),
    // 4. Whisper-subtle fore-edge curvature shading at the outer paper edge.
    const qreal gutterW = qMax(54.0, w * 0.175);
    const QColor umber = palette.dark ? QColor(3, 4, 8) : QColor(58, 39, 18);
    const QColor crestHi = palette.dark ? QColor(200, 212, 236) : QColor(255, 252, 245);

    auto paintSpineGutter = [&](bool onRight) {
        // Build a 16-stop continuous exponential profile so there is zero linear banding.
        const qreal x0 = onRight ? (w - gutterW) : 0.0;
        QLinearGradient g(onRight ? w : 0.0, 0.0, onRight ? (w - gutterW) : gutterW, 0.0);

        // Directional reading light slightly from the upper-left: the left-facing slope
        // (right page, spine on left) falls slightly deeper into warm shadow, while the
        // right-facing slope (left page, spine on right) catches slightly more soft bounce light.
        const qreal slopeBoost = onRight ? 0.88 : 1.08;
        const qreal peakAO = (palette.dark ? 0.64 : 0.34) * slopeBoost;
        const qreal valleyAO = (palette.dark ? 0.32 : 0.145) * slopeBoost;

        auto umberAt = [&](qreal a) {
            QColor c = umber;
            c.setAlphaF(qBound(0.0, a, 0.92));
            return c;
        };
        auto hiAt = [&](qreal a) {
            QColor c = crestHi;
            c.setAlphaF(qBound(0.0, a, 0.35));
            return c;
        };

        // Deep velvety V-trough right at binding u = 0, smoothly transitioning to warm arch sheen!
        g.setColorAt(0.000, umberAt(peakAO));
        g.setColorAt(0.014, umberAt(peakAO * 0.72));
        g.setColorAt(0.036, umberAt(peakAO * 0.44 + valleyAO * 0.55));
        g.setColorAt(0.075, umberAt(valleyAO * 0.95));
        g.setColorAt(0.140, umberAt(valleyAO * 0.64));
        g.setColorAt(0.240, umberAt(valleyAO * 0.34));
        g.setColorAt(0.380, umberAt(valleyAO * 0.13));
        g.setColorAt(0.540, umberAt(0.0));
        // Gentle luminous convex paper-arch highlight catching overhead light (~10-14% from spine).
        g.setColorAt(0.720, hiAt(palette.dark ? 0.025 : (onRight ? 0.075 : 0.055)));
        g.setColorAt(0.880, hiAt(palette.dark ? 0.012 : 0.028));
        g.setColorAt(1.000, hiAt(0.0));

        p->fillRect(QRectF(x0, 0, gutterW, h), g);

        // Subtle outer fore-edge curvature falloff where the top sheet meets the stacked block.
        const qreal outerW = qMax(14.0, w * 0.032);
        QLinearGradient og(onRight ? 0.0 : w, 0.0, onRight ? outerW : (w - outerW), 0.0);
        og.setColorAt(0.0, umberAt(palette.dark ? 0.18 : 0.065));
        og.setColorAt(0.45, umberAt(palette.dark ? 0.06 : 0.020));
        og.setColorAt(1.0, umberAt(0.0));
        p->fillRect(QRectF(onRight ? 0.0 : (w - outerW), 0, outerW, h), og);
    };

    if (spineSide == "right")
        paintSpineGutter(true);
    else if (spineSide == "left")
        paintSpineGutter(false);

    // Pre-swizzle to native GPU GL_RGBA8 layout (RGBA8888_Premultiplied) off-render-thread
    // so Qt's OpenGL/Vulkan texture upload does zero CPU pixel format conversion!
    painter.end();
    QImage gpuReady = image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    gpuReady.setDevicePixelRatio(dpr);
    return gpuReady;
}
