#include "mushafcanvas.h"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QSet>
#include <QVariantList>
#include <algorithm>

namespace {

bool isCombining(ushort u) {
    return (u >= 0x0610 && u <= 0x061A) || (u >= 0x064B && u <= 0x065F)
        || u == 0x0670 || (u >= 0x06D6 && u <= 0x06ED);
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

QString displayToken(const QVariantMap &word) {
    const QString text = word.value("text").toString();
    return word.value("end").toBool() ? (QString(QChar(0x06DD)) + text) : text;
}

} // namespace

MushafCanvas::MushafCanvas(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    setMipmap(true);
    setOpaquePainting(true);
}

void MushafCanvas::setPage(const QVariantMap &page) {
    m_page = page;
    emit pageChanged();
    update();
}

void MushafCanvas::setFontFamily(const QString &family) {
    if (family == m_fontFamily) return;
    m_fontFamily = family;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setSpineSide(const QString &side) {
    if (side == m_spineSide) return;
    m_spineSide = side;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setSelectedKey(const QString &key) {
    if (key == m_selectedKey) return;
    m_selectedKey = key;
    emit selectionChanged();
    update();
}

void MushafCanvas::setBookmarkKeys(const QStringList &keys) {
    if (keys == m_bookmarkKeys) return;
    m_bookmarkKeys = keys;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setPaperColor(const QColor &c) {
    if (c == m_paperColor) return;
    m_paperColor = c;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setPaperEdgeColor(const QColor &c) {
    if (c == m_paperEdgeColor) return;
    m_paperEdgeColor = c;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setInkColor(const QColor &c) {
    if (c == m_inkColor) return;
    m_inkColor = c;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setSubtleColor(const QColor &c) {
    if (c == m_subtleColor) return;
    m_subtleColor = c;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setAccentColor(const QColor &c) {
    if (c == m_accentColor) return;
    m_accentColor = c;
    emit appearanceChanged();
    update();
}

void MushafCanvas::setDarkPaper(bool dark) {
    if (dark == m_darkPaper) return;
    m_darkPaper = dark;
    emit appearanceChanged();
    update();
}

QString MushafCanvas::verseAt(qreal x, qreal y) const {
    for (const HitBox &box : m_hitBoxes) {
        if (box.rect.contains(x, y))
            return box.key;
    }
    return {};
}

QString MushafCanvas::arabicDigits(int value) {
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

bool MushafCanvas::isAllahWord(const QString &word) {
    const QString plain = stripMarks(word);
    return plain == QStringLiteral("الله") || plain == QStringLiteral("لله")
        || plain == QStringLiteral("بالله") || plain == QStringLiteral("والله")
        || plain == QStringLiteral("تالله") || plain == QStringLiteral("فالله");
}

int MushafCanvas::findKashidaPos(const QString &word) {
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
        // Never break lam-alef or double-lam ligatures.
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

void MushafCanvas::paint(QPainter *p) {
    m_hitBoxes.clear();
    const qreal w = width();
    const qreal h = height();
    if (w <= 4 || h <= 4)
        return;

    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

    const int pageNum = m_page.value("number").toInt();
    // Pure matte paper fill spanning the full leaf — zero decorative borders.
    QLinearGradient paperGrad(0, 0, 0, h);
    paperGrad.setColorAt(0.0, m_paperColor);
    paperGrad.setColorAt(1.0, m_paperEdgeColor);
    p->fillRect(QRectF(0, 0, w, h), paperGrad);

    if (pageNum <= 0)
        return;

    // Keep the 15-line text column at authentic printed Madinah proportions
    // even when the window itself is stretched wide or narrow.
    const qreal maxTextW = qMin(w * 0.84, h * 0.60);
    const qreal targetW = qMax(120.0, maxTextW);
    const qreal padX = (w - targetW) * 0.5;
    const qreal rightX = padX + targetW;

    // Subtle bookmark ribbon tab at top edge if user bookmarked this page.
    if (m_page.value("bookmarked").toBool()) {
        const qreal tabX = (m_spineSide == "right") ? padX : (rightX - 9.0);
        QColor ribbon = m_accentColor;
        ribbon.setAlphaF(0.88);
        p->fillRect(QRectF(tabX, 0, 9.0, 26.0), ribbon);
    }

    // Always render DigitalKhatt New Madina at >= 48px and scale cleanly via
    // QPainter so FreeType's CFF2 small-size threshold (< 32px) is never hit.
    const qreal renderPx = 48.0;
    QFont baseFont(m_fontFamily);
    baseFont.setPixelSize(int(renderPx));
    const QFontMetricsF baseFm(baseFont);

    // -------------------- MINIMAL HEADER (Surah + Juz') --------------------
    const qreal headerY = h * 0.032;
    const qreal headerH = qMax(24.0, h * 0.040);
    const qreal headerScale = qBound(0.28, (targetW * 0.036) / renderPx, 0.55);

    const QString surahArabic = m_page.value("surahArabic").toString();
    if (!surahArabic.isEmpty()) {
        p->save();
        p->translate(rightX, headerY + headerH * 0.5);
        p->scale(headerScale, headerScale);
        p->setFont(baseFont);
        p->setPen(m_subtleColor);
        const qreal sw = baseFm.horizontalAdvance(surahArabic);
        p->drawText(QRectF(-sw - 16, -baseFm.height() * 0.55, sw + 16, baseFm.height() * 1.1),
                    Qt::AlignRight | Qt::AlignVCenter, surahArabic);
        p->restore();
    }

    const int juz = m_page.value("juz", 1).toInt();
    {
        QFont digitFont(QStringLiteral("Amiri"));
        digitFont.setPixelSize(qMax(14, qRound(targetW * 0.032)));
        const QFontMetricsF dfm(digitFont);
        const QString juzNum = arabicDigits(juz);
        const qreal numW = dfm.horizontalAdvance(juzNum);

        p->setFont(digitFont);
        p->setPen(m_subtleColor);
        p->drawText(QRectF(padX, headerY, numW + 4, headerH), Qt::AlignLeft | Qt::AlignVCenter, juzNum);

        const QString juzWord = QStringLiteral("الجزء");
        const qreal jw = baseFm.horizontalAdvance(juzWord);
        p->save();
        p->translate(padX + numW + 7.0, headerY + headerH * 0.5);
        p->scale(headerScale, headerScale);
        p->setFont(baseFont);
        p->setPen(m_subtleColor);
        p->drawText(QRectF(0, -baseFm.height() * 0.55, jw + 16, baseFm.height() * 1.1),
                    Qt::AlignLeft | Qt::AlignVCenter, juzWord);
        p->restore();
    }

    // -------------------- MINIMAL FOOTER (Page Number) --------------------
    const qreal footerH = qMax(22.0, h * 0.036);
    const qreal footerY = h - footerH - h * 0.022;
    {
        QFont pageFont(QStringLiteral("Amiri"));
        pageFont.setPixelSize(qMax(14, qRound(targetW * 0.031)));
        p->setFont(pageFont);
        p->setPen(m_subtleColor);
        p->drawText(QRectF(padX, footerY, targetW, footerH), Qt::AlignCenter, arabicDigits(pageNum));
    }

    // -------------------- 15-LINE MADINAH CALLIGRAPHY --------------------
    const QVariantList lines = m_page.value("lines").toList();
    const bool opening = (pageNum == 1 || pageNum == 2);
    const qreal topY = headerY + headerH + h * 0.014;
    const qreal bottomY = footerY - h * 0.014;
    const qreal bodyH = qMax(100.0, bottomY - topY);

    QSet<QString> bookmarkedSet;
    for (const QString &k : m_bookmarkKeys)
        bookmarkedSet.insert(k);

    if (opening) {
        QVariantList visibleLines;
        for (const QVariant &lv : lines) {
            if (lv.toMap().value("kind").toString() != "empty")
                visibleLines.append(lv);
        }
        const int count = visibleLines.size();
        const qreal lineH = qMin(bodyH / qMax(1, count + 1), bodyH * 0.115);
        const qreal totalH = lineH * count;
        const qreal startY = topY + (bodyH - totalH) * 0.5;
        qreal openScale = qMin(targetW / 690.0, (lineH * 0.64) / renderPx);

        // Fit widest opening line comfortably inside targetW.
        for (const QVariant &lv : visibleLines) {
            const QVariantMap lo = lv.toMap();
            if (lo.value("kind").toString() != "text")
                continue;
            QStringList tokens;
            for (const QVariant &wv : lo.value("words").toList())
                tokens.append(displayToken(wv.toMap()));
            const qreal tw = baseFm.horizontalAdvance(tokens.join(QChar(0x0020)));
            if (tw * openScale > targetW * 0.96)
                openScale = (targetW * 0.96) / tw;
        }

        for (int i = 0; i < count; ++i) {
            const QVariantMap lo = visibleLines[i].toMap();
            const QString kind = lo.value("kind").toString();
            const qreal yCenter = startY + i * lineH + lineH * 0.5;

            if (kind == "heading" || kind == "basmala") {
                const QString txt = lo.value("text").toString();
                const qreal s = openScale * (kind == "heading" ? 1.12 : 0.90);
                const qreal tw = baseFm.horizontalAdvance(txt);
                p->save();
                p->translate(padX + targetW * 0.5, yCenter);
                p->scale(s, s);
                p->setFont(baseFont);
                p->setPen(m_inkColor);
                p->drawText(QRectF(-tw * 0.5 - 20, -baseFm.height() * 0.55, tw + 40, baseFm.height() * 1.1),
                            Qt::AlignCenter, txt);
                p->restore();
                continue;
            }

            const QVariantList wList = lo.value("words").toList();
            QStringList tokens;
            QStringList keys;
            for (const QVariant &wv : wList) {
                const QVariantMap wm = wv.toMap();
                tokens.append(displayToken(wm));
                keys.append(wm.value("key").toString());
            }
            const QString fullTxt = tokens.join(QChar(0x0020));
            const qreal fullW = baseFm.horizontalAdvance(fullTxt) * openScale;
            const qreal lineRight = padX + (targetW + fullW) * 0.5;

            // Record hitboxes & draw subtle verse selection highlight.
            qreal cursor = lineRight;
            const qreal spaceW = baseFm.horizontalAdvance(QStringLiteral(" ")) * openScale;
            for (int wi = 0; wi < tokens.size(); ++wi) {
                const qreal ww = baseFm.horizontalAdvance(tokens[wi]) * openScale;
                const QRectF box(cursor - ww - 2, yCenter - lineH * 0.44, ww + 4, lineH * 0.88);
                m_hitBoxes.append({box, keys[wi]});
                if (!m_selectedKey.isEmpty() && keys[wi] == m_selectedKey) {
                    QColor hl = m_accentColor;
                    hl.setAlphaF(0.16);
                    p->fillRect(box, hl);
                }
                if (wList[wi].toMap().value("end").toBool() && bookmarkedSet.contains(keys[wi])) {
                    QColor bm = m_accentColor;
                    bm.setAlphaF(0.8);
                    p->fillRect(QRectF(cursor - ww * 0.78, yCenter + lineH * 0.36, ww * 0.56, 2.0), bm);
                }
                cursor -= (ww + spaceW);
            }

            p->save();
            p->translate(lineRight, yCenter);
            p->scale(openScale, openScale);
            p->setFont(baseFont);
            p->setPen(m_inkColor);
            const qreal rawW = baseFm.horizontalAdvance(fullTxt);
            p->drawText(QRectF(-rawW - 20, -baseFm.height() * 0.55, rawW + 20, baseFm.height() * 1.1),
                        Qt::AlignRight | Qt::AlignVCenter, fullTxt);
            p->restore();
        }
    } else {
        const qreal lineH = bodyH / 15.0;
        // Uniform mushaf typography scale across left & right leaves.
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
                p->setPen(m_inkColor);
                p->drawText(QRectF(-tw * 0.5 - 20, -baseFm.height() * 0.55, tw + 40, baseFm.height() * 1.1),
                            Qt::AlignCenter, txt);
                p->restore();
                continue;
            }

            const QVariantList wList = lo.value("words").toList();
            if (wList.isEmpty())
                continue;

            QStringList words;
            QStringList keys;
            words.reserve(wList.size());
            keys.reserve(wList.size());
            for (const QVariant &wv : wList) {
                const QVariantMap wm = wv.toMap();
                words.append(displayToken(wm));
                keys.append(wm.value("key").toString());
            }

            // Detect genuine surah-ending short line (next line is heading/empty or
            // end of page 604) so short surah closings center gracefully while EVERY
            // normal body line justifies flush right-to-left like the printed mushaf.
            const bool nextIsBreak = (i + 1 < lines.size())
                && (lines[i + 1].toMap().value("kind").toString() == "heading"
                    || lines[i + 1].toMap().value("kind").toString() == "empty");
            const bool isSurahEnd = (nextIsBreak || pageNum == 604) && wList.last().toMap().value("end").toBool();

            const qreal desiredAt48 = targetW / uniformScale;
            QString txt = words.join(QChar(0x0020));
            qreal curW = baseFm.horizontalAdvance(txt);

            if (isSurahEnd && curW < desiredAt48 * 0.65) {
                const qreal finalW = curW * uniformScale;
                const qreal lineRight = padX + (targetW + finalW) * 0.5;
                qreal cursor = lineRight;
                const qreal spaceW = baseFm.horizontalAdvance(QStringLiteral(" ")) * uniformScale;
                for (int wi = 0; wi < words.size(); ++wi) {
                    const qreal ww = baseFm.horizontalAdvance(words[wi]) * uniformScale;
                    const QRectF box(cursor - ww - 2, yCenter - lineH * 0.46, ww + 4, lineH * 0.92);
                    m_hitBoxes.append({box, keys[wi]});
                    if (!m_selectedKey.isEmpty() && keys[wi] == m_selectedKey) {
                        QColor hl = m_accentColor;
                        hl.setAlphaF(0.16);
                        p->fillRect(box, hl);
                    }
                    cursor -= (ww + spaceW);
                }
                p->save();
                p->translate(lineRight, yCenter);
                p->scale(uniformScale, uniformScale);
                p->setFont(baseFont);
                p->setPen(m_inkColor);
                p->drawText(QRectF(-curW - 20, -baseFm.height() * 0.55, curW + 20, baseFm.height() * 1.1),
                            Qt::AlignRight | Qt::AlignVCenter, txt);
                p->restore();
                continue;
            }

            // 1. Calligraphic kashida insertion on sparse lines (authentic Naskh elongation).
            if (curW < desiredAt48 * 0.95 && words.size() >= 2) {
                QVector<int> kPositions(words.size(), -1);
                for (int wi = 0; wi < words.size(); ++wi)
                    kPositions[wi] = findKashidaPos(words[wi]);
                for (int round = 0; round < 3 && curW < desiredAt48 * 0.94; ++round) {
                    bool inserted = false;
                    for (int wi = 0; wi < words.size() && curW < desiredAt48 * 0.94; ++wi) {
                        if (kPositions[wi] < 0)
                            continue;
                        words[wi].insert(kPositions[wi], QChar(0x0640));
                        kPositions[wi]++;
                        inserted = true;
                        txt = words.join(QChar(0x0020));
                        curW = baseFm.horizontalAdvance(txt);
                    }
                    if (!inserted)
                        break;
                }
            }

            // 2. Gentle, collision-free variable tatweel axis tuning in [-1.8, +0.9].
            float bestAx = 0.0f;
            if (qAbs(desiredAt48 - curW) > 6.0) {
                float loAx = -1.8f, hiAx = 0.9f;
                for (int iter = 0; iter < 8; ++iter) {
                    const float mid = 0.5f * (loAx + hiAx);
                    QFont tf(m_fontFamily);
                    tf.setPixelSize(int(renderPx));
                    tf.setVariableAxis(QFont::Tag("LTAT"), mid);
                    tf.setVariableAxis(QFont::Tag("RTAT"), mid);
                    const qreal tw = QFontMetricsF(tf).horizontalAdvance(txt);
                    bestAx = mid;
                    curW = tw;
                    if (tw < desiredAt48) loAx = mid;
                    else hiAx = mid;
                }
            }

            QFont lineFont(m_fontFamily);
            lineFont.setPixelSize(int(renderPx));
            if (bestAx != 0.0f) {
                lineFont.setVariableAxis(QFont::Tag("LTAT"), bestAx);
                lineFont.setVariableAxis(QFont::Tag("RTAT"), bestAx);
            }

            // 3. Micro word-spacing polish to lock exact flush margins without giant gaps.
            const int spaces = words.size() - 1;
            const qreal extra = desiredAt48 - curW;
            if (extra > 0 && spaces > 0)
                lineFont.setWordSpacing(qMin(extra / spaces, renderPx * 0.34));
            else if (extra < 0 && spaces > 0)
                lineFont.setWordSpacing(qMax(extra / spaces, -renderPx * 0.10));

            const QFontMetricsF fm(lineFont);
            const qreal finalW = fm.horizontalAdvance(txt);
            qreal lineScale = uniformScale;
            if (finalW * lineScale > targetW)
                lineScale = targetW / finalW;

            // Record hitboxes & render subtle verse focus / bookmark ticks.
            {
                const qreal spAdv = (fm.horizontalAdvance(QStringLiteral(" ")) + lineFont.wordSpacing()) * lineScale;
                qreal cursor = rightX;
                for (int wi = 0; wi < words.size(); ++wi) {
                    const qreal ww = fm.horizontalAdvance(words[wi]) * lineScale;
                    const QRectF box(cursor - ww - 2, yCenter - lineH * 0.47, ww + 4, lineH * 0.94);
                    m_hitBoxes.append({box, keys[wi]});
                    if (!m_selectedKey.isEmpty() && keys[wi] == m_selectedKey) {
                        QColor hl = m_accentColor;
                        hl.setAlphaF(0.16);
                        p->fillRect(box, hl);
                    }
                    if (wList[wi].toMap().value("end").toBool() && bookmarkedSet.contains(keys[wi])) {
                        QColor bm = m_accentColor;
                        bm.setAlphaF(0.82);
                        p->fillRect(QRectF(cursor - ww * 0.78, yCenter + lineH * 0.38, ww * 0.56, 2.0), bm);
                    }
                    cursor -= (ww + spAdv);
                }
            }

            p->save();
            p->translate(rightX, yCenter);
            p->scale(lineScale, lineScale);
            p->setFont(lineFont);
            p->setPen(m_inkColor);
            p->drawText(QRectF(-finalW - 24, -fm.height() * 0.55, finalW + 24, fm.height() * 1.1),
                        Qt::AlignRight | Qt::AlignVCenter, txt);
            p->restore();
        }
    }

    // Natural physical book-gutter shading along the center spine edge.
    const qreal spineW = qMax(24.0, w * 0.068);
    if (m_spineSide == "right") {
        QLinearGradient g(w - spineW, 0, w, 0);
        g.setColorAt(0.0, Qt::transparent);
        g.setColorAt(0.55, QColor(0, 0, 0, m_darkPaper ? 36 : 12));
        g.setColorAt(0.85, QColor(0, 0, 0, m_darkPaper ? 76 : 28));
        g.setColorAt(1.0, QColor(0, 0, 0, m_darkPaper ? 112 : 46));
        p->fillRect(QRectF(w - spineW, 0, spineW, h), g);
    } else if (m_spineSide == "left") {
        QLinearGradient g(0, 0, spineW, 0);
        g.setColorAt(0.0, QColor(0, 0, 0, m_darkPaper ? 112 : 46));
        g.setColorAt(0.15, QColor(0, 0, 0, m_darkPaper ? 76 : 28));
        g.setColorAt(0.45, QColor(0, 0, 0, m_darkPaper ? 36 : 12));
        g.setColorAt(1.0, Qt::transparent);
        p->fillRect(QRectF(0, 0, spineW, h), g);
    }
}
