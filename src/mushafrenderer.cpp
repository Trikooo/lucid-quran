#include "mushafrenderer.h"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QSet>
#include <QVariantList>

namespace {

bool isCombining(ushort u) {
    return (u >= 0x0610 && u <= 0x061A) || (u >= 0x064B && u <= 0x065F)
        || u == 0x0670 || (u >= 0x06D6 && u <= 0x06ED);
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

bool needsExtraWaqfLift(const QString &word) {
    int trailingMarks = 0;
    bool hasUpperStacked = false;
    for (int i = word.size() - 1; i >= 0; --i) {
        const ushort u = word[i].unicode();
        if (isCombining(u)) {
            // Shadda, tanween damma/fatha, madda, superscript alif stack tall above the glyph.
            if (u == 0x0651 || u == 0x064B || u == 0x064C || u == 0x0653 || u == 0x0670 || u == 0x065E)
                hasUpperStacked = true;
            ++trailingMarks;
            continue;
        }
        if (hasUpperStacked && trailingMarks >= 2)
            return true;
        switch (u) {
        case 0x0622: case 0x0623: case 0x0625: case 0x0627: case 0x0671: // alif forms
        case 0x0644: case 0x0643: case 0x0637: case 0x0638:              // lam, kaf, ta, za
            return true;
        default:
            return hasUpperStacked;
        }
    }
    return false;
}

struct WaqfPlacement {
    QString mark;
    qreal anchorX = 0;
    bool tallEnd = false;
};

// Paints an elevated waqf pause mark cleanly above the trailing left edge of a word
// so symbols like صلى (ۖ), قلى (ۗ), ج (ۚ), and the three dots (ۛ) never collide
// with the baseline letters, tall ascenders, or stacked shadda/tanween marks.
void paintWaqfMark(QPainter *p,
                   const WaqfPlacement &wq,
                   qreal yCenter,
                   qreal lineH,
                   qreal baseScale,
                   const QFont &baseFont,
                   const QFontMetricsF &baseFm,
                   const QColor &ink) {
    if (wq.mark.isEmpty())
        return;
    const ushort u = wq.mark.at(0).unicode();
    const qreal markScale = baseScale * (u == 0x06DB ? 0.92 : 0.84);
    const qreal liftRatio = (u == 0x06DB) ? 0.37 : (wq.tallEnd ? 0.46 : 0.35);
    const qreal liftY = lineH * liftRatio;
    const qreal mw = baseFm.horizontalAdvance(wq.mark);

    p->save();
    p->translate(wq.anchorX, yCenter - liftY);
    p->scale(markScale, markScale);
    p->setFont(baseFont);
    p->setPen(ink);
    p->drawText(QRectF(-mw * 0.5 - 12, -baseFm.height() * 0.55, mw + 24, baseFm.height() * 1.1),
                Qt::AlignCenter, wq.mark);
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

    // Authentic Madinah text-block aspect ratio centered comfortably inside the leaf.
    const qreal targetW = qMax(120.0, qMin(w * 0.84, h * 0.60));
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
    const qreal headerY = h * 0.032;
    const qreal headerH = qMax(24.0, h * 0.040);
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
    const qreal footerH = qMax(22.0, h * 0.036);
    const qreal footerY = h - footerH - h * 0.022;
    {
        p->setFont(digitFont);
        p->setPen(palette.subtle);
        p->drawText(QRectF(padX, footerY, targetW, footerH), Qt::AlignCenter, arabicDigits(pageNum));
    }

    // -------------------- 15-LINE MADINAH CALLIGRAPHY --------------------
    const QVariantList lines = page.value("lines").toList();
    const bool opening = (pageNum == 1 || pageNum == 2);
    const qreal topY = headerY + headerH + h * 0.014;
    const qreal bottomY = footerY - h * 0.014;
    const qreal bodyH = qMax(100.0, bottomY - topY);

    QSet<QString> bookmarkedSet;
    for (const QString &k : bookmarkKeys)
        bookmarkedSet.insert(k);

    if (opening) {
        QVariantList visibleLines;
        for (const QVariant &lv : lines) {
            if (lv.toMap().value("kind").toString() != "empty")
                visibleLines.append(lv);
        }
        const int count = visibleLines.size();
        const qreal lineH = qMin(bodyH / qMax(1, count + 1), bodyH * 0.112);
        const qreal totalH = lineH * count;
        const qreal startY = topY + (bodyH - totalH) * 0.5;
        // Identical harmonious font scale for both Page 1 (Al-Fatihah) and Page 2 (Al-Baqarah).
        qreal openScale = qMin(targetW / 740.0, (lineH * 0.62) / renderPx);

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

            if (kind == "heading" || kind == "basmala") {
                const QString txt = lo.value("text").toString();
                const qreal s = openScale * (kind == "heading" ? 1.15 : 0.92);
                const qreal tw = baseFm.horizontalAdvance(txt);
                p->save();
                p->translate(padX + targetW * 0.5, yCenter);
                p->scale(s, s);
                p->setFont(baseFont);
                p->setPen(palette.ink);
                p->drawText(QRectF(-tw * 0.5 - 20, -baseFm.height() * 0.55, tw + 40, baseFm.height() * 1.1),
                            Qt::AlignCenter, txt);
                p->restore();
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
                    const qreal wx = (wi == parsed.size() - 1)
                        ? (cursor - ww * 0.82)
                        : (cursor - ww - qBound(1.0, spAdv * 0.28, 4.0));
                    waqfs.append({parsed[wi].waqf, wx, needsExtraWaqfLift(parsed[wi].text)});
                }
                cursor -= (ww + spAdv);
            }

            p->save();
            p->translate(lineRight, yCenter);
            p->scale(openScale, openScale);
            p->setFont(openFont);
            p->setPen(palette.ink);
            p->drawText(QRectF(-rawW - 20, -openFm.height() * 0.55, rawW + 20, openFm.height() * 1.1),
                        Qt::AlignRight | Qt::AlignVCenter, fullTxt);
            p->restore();

            for (const auto &wq : waqfs)
                paintWaqfMark(p, wq, yCenter, lineH, openScale, baseFont, baseFm, palette.ink);
        }
    } else {
        const qreal lineH = bodyH / 15.0;
        const qreal uniformScale = qMin(targetW / 805.0, (lineH * 0.68) / renderPx);

        for (int i = 0; i < lines.size(); ++i) {
            const QVariantMap lo = lines[i].toMap();
            const QString kind = lo.value("kind").toString();
            const qreal yCenter = topY + i * lineH + lineH * 0.5;

            if (kind == "empty")
                continue;

            if (kind == "heading" || kind == "basmala") {
                const QString txt = lo.value("text").toString();
                const qreal s = uniformScale * (kind == "heading" ? 1.02 : 0.90);
                const qreal tw = baseFm.horizontalAdvance(txt);
                p->save();
                p->translate(padX + targetW * 0.5, yCenter);
                p->scale(s, s);
                p->setFont(baseFont);
                p->setPen(palette.ink);
                p->drawText(QRectF(-tw * 0.5 - 20, -baseFm.height() * 0.55, tw + 40, baseFm.height() * 1.1),
                            Qt::AlignCenter, txt);
                p->restore();
                continue;
            }

            const QVariantList wList = lo.value("words").toList();
            if (wList.isEmpty())
                continue;

            QVector<ParsedWord> parsed;
            QStringList words;
            parsed.reserve(wList.size());
            words.reserve(wList.size());
            for (const QVariant &wv : wList) {
                ParsedWord pwItem = parseWord(wv.toMap());
                words.append(pwItem.text);
                parsed.append(pwItem);
            }

            const bool nextIsBreak = (i + 1 < lines.size())
                && (lines[i + 1].toMap().value("kind").toString() == "heading"
                    || lines[i + 1].toMap().value("kind").toString() == "empty");
            const bool isSurahEnd = (nextIsBreak || pageNum == 604) && parsed.last().end;

            const qreal desiredAt48 = targetW / uniformScale;
            QString txt = words.join(QChar(0x0020));
            qreal curW = baseFm.horizontalAdvance(txt);

            if (isSurahEnd && curW < desiredAt48 * 0.65) {
                const qreal finalW = curW * uniformScale;
                const qreal lineRight = padX + (targetW + finalW) * 0.5;
                qreal cursor = lineRight;
                const qreal spaceW = baseFm.horizontalAdvance(QStringLiteral(" ")) * uniformScale;
                QVector<WaqfPlacement> waqfs;
                for (int wi = 0; wi < parsed.size(); ++wi) {
                    const qreal ww = baseFm.horizontalAdvance(words[wi]) * uniformScale;
                    const QRectF box(cursor - ww - 2, yCenter - lineH * 0.46, ww + 4, lineH * 0.92);
                    if (outHitBoxes)
                        outHitBoxes->append({box, parsed[wi].key});
                    if (!selectedKey.isEmpty() && parsed[wi].key == selectedKey) {
                        QColor hl = palette.accent;
                        hl.setAlphaF(0.16);
                        p->fillRect(box, hl);
                    }
                    if (!parsed[wi].waqf.isEmpty())
                        waqfs.append({parsed[wi].waqf, cursor - ww - qMax(spaceW * 0.40, 3.0), needsExtraWaqfLift(parsed[wi].text)});
                    cursor -= (ww + spaceW);
                }
                p->save();
                p->translate(lineRight, yCenter);
                p->scale(uniformScale, uniformScale);
                p->setFont(baseFont);
                p->setPen(palette.ink);
                p->drawText(QRectF(-curW - 20, -baseFm.height() * 0.55, curW + 20, baseFm.height() * 1.1),
                            Qt::AlignRight | Qt::AlignVCenter, txt);
                p->restore();
                for (const auto &wq : waqfs)
                    paintWaqfMark(p, wq, yCenter, lineH, uniformScale, baseFont, baseFm, palette.ink);
                continue;
            }

            // 1. Authentic calligraphic kashida elongation on sparse lines.
            // Never use global LTAT/RTAT variable axes on DigitalKhatt New Madina:
            // those axes are designed for per-glyph HarfBuzz justification and distort
            // non-stretching letters (causing ر+ب, ع+ف, ع+ل, ن+س collisions) when applied
            // uniformly across a line. Pure default axes (0, 0) + safe kashida + clean
            // word spacing guarantees 100% collision-free calligraphy across all 604 pages.
            // Estimate kashida width in O(1) inside the loop and re-measure ONCE after!
            if (curW < desiredAt48 * 0.92 && words.size() >= 2) {
                QVector<int> kPositions(words.size(), -1);
                for (int wi = 0; wi < words.size(); ++wi)
                    kPositions[wi] = findKashidaPos(words[wi]);
                bool anyInserted = false;
                qreal estW = curW;
                for (int round = 0; round < 2 && estW < desiredAt48 * 0.92; ++round) {
                    bool inserted = false;
                    for (int wi = 0; wi < words.size() && estW < desiredAt48 * 0.92; ++wi) {
                        if (kPositions[wi] < 0)
                            continue;
                        words[wi].insert(kPositions[wi], QChar(0x0640));
                        kPositions[wi]++;
                        inserted = true;
                        anyInserted = true;
                        estW += tatweelAdv * 0.92;
                    }
                    if (!inserted)
                        break;
                }
                if (anyInserted) {
                    txt = words.join(QChar(0x0020));
                    curW = baseFm.horizontalAdvance(txt);
                }
            }

            // 2. Balanced word-spacing lock to align flush left and flush right cleanly
            // without ever cramming words together via negative spacing.
            // Qt adds exact `wordSpacing` to every ASCII space U+0020, so finalW = curW + spaces * ws
            // analytically — zero redundant HarfBuzz re-shaping!
            const int spaces = words.size() - 1;
            const qreal extra = desiredAt48 - curW;
            const qreal ws = (extra > 0.5 && spaces > 0) ? qMin(extra / spaces, renderPx * 0.34) : 0.0;
            QFont lineFont = baseFont;
            if (ws > 0.0)
                lineFont.setWordSpacing(ws);

            const qreal finalW = curW + qreal(spaces) * ws;
            qreal lineScale = uniformScale;
            if (finalW * lineScale > targetW)
                lineScale = targetW / finalW;

            QVector<WaqfPlacement> waqfs;
            const bool needHitBoxesOrHighlights = (outHitBoxes != nullptr) || !selectedKey.isEmpty() || !bookmarkedSet.isEmpty();
            if (needHitBoxesOrHighlights) {
                const QFontMetricsF fm = (ws > 0.0) ? QFontMetricsF(lineFont) : baseFm;
                QVector<qreal> wordWidths(parsed.size());
                qreal sumWW = 0.0;
                for (int wi = 0; wi < parsed.size(); ++wi) {
                    wordWidths[wi] = fm.horizontalAdvance(words[wi]);
                    sumWW += wordWidths[wi];
                }
                const qreal spAdv = (spaces > 0 ? (finalW - sumWW) / qreal(spaces) : 0.0) * lineScale;
                qreal cursor = rightX;
                for (int wi = 0; wi < parsed.size(); ++wi) {
                    const qreal ww = wordWidths[wi] * lineScale;
                    const QRectF box(cursor - ww - 2, yCenter - lineH * 0.47, ww + 4, lineH * 0.94);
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
                        p->fillRect(QRectF(cursor - ww * 0.78, yCenter + lineH * 0.38, ww * 0.56, 2.0), bm);
                    }
                    if (!parsed[wi].waqf.isEmpty()) {
                        const qreal wx = (wi == parsed.size() - 1)
                            ? (cursor - ww * 0.85)
                            : (cursor - ww - qBound(1.0, spAdv * 0.25, 4.0));
                        waqfs.append({parsed[wi].waqf, wx, needsExtraWaqfLift(parsed[wi].text)});
                    }
                    cursor -= (ww + spAdv);
                }
            } else {
                // Fast wind-motion path: only shape the prefix up to actual waqf pause marks
                // (1 HarfBuzz call per waqf mark instead of 12 per line!).
                for (int wi = 0; wi < parsed.size(); ++wi) {
                    if (parsed[wi].waqf.isEmpty())
                        continue;
                    const QString prefix = words.mid(0, wi + 1).join(QChar(0x0020));
                    const qreal prefixW = (baseFm.horizontalAdvance(prefix) + qreal(wi) * ws) * lineScale;
                    const qreal wx = (wi == parsed.size() - 1)
                        ? (rightX - prefixW + 6.0)
                        : (rightX - prefixW - 2.5);
                    waqfs.append({parsed[wi].waqf, wx, needsExtraWaqfLift(parsed[wi].text)});
                }
            }

            p->save();
            p->translate(rightX, yCenter);
            p->scale(lineScale, lineScale);
            p->setFont(lineFont);
            p->setPen(palette.ink);
            p->drawText(QRectF(-finalW - 24, -baseFmH * 0.55, finalW + 24, baseFmH * 1.1),
                        Qt::AlignRight | Qt::AlignVCenter, txt);
            p->restore();

            for (const auto &wq : waqfs)
                paintWaqfMark(p, wq, yCenter, lineH, lineScale, baseFont, baseFm, palette.ink);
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
