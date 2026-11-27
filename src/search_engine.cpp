#include "search_engine.h"

#include <QChar>
#include <algorithm>
#include <limits>

namespace {

inline int popcount64(uint64_t x) {
    return __builtin_popcountll(x);
}

constexpr int kExactScore    = 5000000;
constexpr int kPrefixScore   = 4000000;
constexpr int kWordScore     = 3500000;
constexpr int kSubstrScore   = 3000000;
constexpr int kSubseqScore   = 2000000;
constexpr int kTypoScore     = 1000000;
constexpr int kHitSpan       = 100000;
constexpr int kDead          = std::numeric_limits<int>::min() / 4;
constexpr int kRunBonus      = 8;
constexpr int kBoundaryBonus = 6;
constexpr int kBaseBonus     = 4;

inline bool isSeparator(char32_t c) {
    return c == U' ' || c == U'-' || c == U'_' || c == U'\'' || c == U'/' || c == U'.' || c == U':';
}

inline bool isAlphaNum(char32_t c) {
    return QChar::isLetterOrNumber(c);
}

inline uint64_t letterBit(char32_t c) {
    // 29 dedicated collision-free bits for canonical Arabic letters (bits 0..28)
    switch (c) {
    case 0x0621: return 1ULL << 0;  // ء
    case 0x0627: return 1ULL << 1;  // ا
    case 0x0628: return 1ULL << 2;  // ب
    case 0x062A: return 1ULL << 3;  // ت
    case 0x062B: return 1ULL << 4;  // ث
    case 0x062C: return 1ULL << 5;  // ج
    case 0x062D: return 1ULL << 6;  // ح
    case 0x062E: return 1ULL << 7;  // خ
    case 0x062F: return 1ULL << 8;  // د
    case 0x0630: return 1ULL << 9;  // ذ
    case 0x0631: return 1ULL << 10; // ر
    case 0x0632: return 1ULL << 11; // ز
    case 0x0633: return 1ULL << 12; // س
    case 0x0634: return 1ULL << 13; // ش
    case 0x0635: return 1ULL << 14; // ص
    case 0x0636: return 1ULL << 15; // ض
    case 0x0637: return 1ULL << 16; // ط
    case 0x0638: return 1ULL << 17; // ظ
    case 0x0639: return 1ULL << 18; // ع
    case 0x063A: return 1ULL << 19; // غ
    case 0x0641: return 1ULL << 20; // ف
    case 0x0642: return 1ULL << 21; // ق
    case 0x0643: return 1ULL << 22; // ك
    case 0x0644: return 1ULL << 23; // ل
    case 0x0645: return 1ULL << 24; // م
    case 0x0646: return 1ULL << 25; // ن
    case 0x0647: return 1ULL << 26; // ه
    case 0x0648: return 1ULL << 27; // و
    case 0x064A: return 1ULL << 28; // ي
    default: break;
    }
    // 26 dedicated bits for ASCII Latin letters (bits 29..54)
    if (c >= U'a' && c <= U'z')
        return 1ULL << (29 + (c - U'a'));
    // 9 bits for digits (bits 55..63)
    if (c >= U'0' && c <= U'9')
        return 1ULL << (55 + ((c - U'0') % 9));
    return 0ULL;
}

inline int editBudgetFor(int len) {
    if (len >= 8)
        return 2;
    if (len >= 4)
        return 1;
    return 0;
}

// Converts a single codepoint into canonical Arabic/Latin character (or 0 to strip).
inline ushort canonicalChar(ushort u) {
    // Strip BOM, bidi controls, tatweel, Arabic diacritics, waqf & small Quranic annotations
    if (u == 0xFEFF || u == 0x200E || u == 0x200F || u == 0x061C || u == 0x0640)
        return 0;
    if ((u >= 0x0610 && u <= 0x061A) || (u >= 0x064B && u <= 0x065F)
        || (u >= 0x06D6 && u <= 0x06ED) || (u >= 0x08D3 && u <= 0x08FF))
        return 0;
    if (u == 0x060C || u == 0x061B || u == 0x061F || u == 0x06D4 || u == 0x06DD)
        return 0;
    // Arabic-Indic & Extended Arabic-Indic digits -> ASCII
    if (u >= 0x0660 && u <= 0x0669)
        return ushort('0' + (u - 0x0660));
    if (u >= 0x06F0 && u <= 0x06F9)
        return ushort('0' + (u - 0x06F0));
    // Alef variants -> plain alef ا
    if (u == 0x0622 || u == 0x0623 || u == 0x0625 || u == 0x0671 || u == 0x0672 || u == 0x0673 || u == 0x0675)
        return 0x0627;
    // Alef maqsura / yeh hamza / Farsi yeh -> ي
    if (u == 0x0649 || u == 0x0626 || u == 0x06CC || u == 0x06D2)
        return 0x064A;
    // Waw hamza -> و
    if (u == 0x0624)
        return 0x0648;
    // Teh marbuta / heh variants -> ه
    if (u == 0x0629 || u == 0x06C0 || u == 0x06C1 || u == 0x06C3)
        return 0x0647;
    // Kaf variant -> ك
    if (u == 0x06A9)
        return 0x0643;
    return u;
}

void buildPreparedFromBuf(const QString &text, const std::vector<int> &origMap, QuranSearchEngine::PreparedText &out) {
    out.text = text;
    out.origMap = origMap;
    out.letters.clear();
    out.letters.reserve(size_t(text.size()));
    uint64_t bits = 0;
    bool hasPrev = false;
    char32_t prev = 0;
    for (int i = 0; i < text.size(); ++i) {
        const char32_t c = text.at(i).unicode();
        const bool boundary = !hasPrev || isSeparator(prev);
        out.letters.push_back({c, boundary});
        bits |= letterBit(c);
        prev = c;
        hasPrev = true;
    }
    out.bits = bits;
}

void extractWords(const QuranSearchEngine::PreparedText &pt, std::vector<QuranSearchEngine::PreparedWord> &words) {
    words.clear();
    const int n = int(pt.letters.size());
    int i = 0;
    while (i < n) {
        while (i < n && isSeparator(pt.letters[i].ch))
            ++i;
        if (i >= n)
            break;
        const int start = i;
        uint64_t wBits = 0;
        while (i < n && !isSeparator(pt.letters[i].ch)) {
            wBits |= letterBit(pt.letters[i].ch);
            ++i;
        }
        const int origPos = (start < int(pt.origMap.size())) ? pt.origMap[start] : 0;
        words.push_back({start, i - start, origPos, wBits});
    }
}

void buildCompactLatinArabic(const QString &input, QuranSearchEngine::PreparedText &out) {
    QuranSearchEngine::PreparedText imla, bare;
    QuranSearchEngine::normalizeDual(input, imla, bare);
    QString compact;
    std::vector<int> map;
    compact.reserve(imla.text.size());
    map.reserve(imla.text.size());
    for (int i = 0; i < imla.text.size(); ++i) {
        const QChar c = imla.text.at(i);
        if (c.isLetterOrNumber()) {
            compact.append(c);
            map.push_back(imla.origMap[i]);
        }
    }
    buildPreparedFromBuf(compact, map, out);
}

// Arabizi consonant hint bits for high-precision disambiguation when users type 2/3/5/6/7/8/9.
enum ArabiziBit : uint8_t {
    kArBitHamza = 1 << 0, // 2 -> أ / إ / آ / ء / ؤ / ئ
    kArBitAyn   = 1 << 1, // 3 -> ع
    kArBitKha   = 1 << 2, // 5 / 7' -> خ
    kArBitTa    = 1 << 3, // 6 -> ط
    kArBitHa    = 1 << 4, // 7 -> ح
    kArBitGhayn = 1 << 5, // 8 / 3' -> غ
    kArBitQaf   = 1 << 6, // 9 -> ق
};

bool hasAsciiLatin(const QString &s) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z'))
            return true;
    }
    return false;
}

uint8_t computeArabicSurahMask(const QString &rawArabic) {
    // Strip the leading "سورة " prefix so only the actual Surah name contributes consonant bits.
    QString body = rawArabic;
    const int sp = body.indexOf(QLatin1Char(' '));
    if (sp > 0 && sp + 1 < body.size())
        body = body.mid(sp + 1);

    uint8_t mask = 0;
    for (int i = 0; i < body.size(); ++i) {
        const ushort u = body.at(i).unicode();
        switch (u) {
        case 0x0621: // ء
        case 0x0622: // آ
        case 0x0623: // أ
        case 0x0624: // ؤ
        case 0x0625: // إ
        case 0x0626: // ئ
            mask |= kArBitHamza;
            break;
        case 0x0639: mask |= kArBitAyn;   break; // ع
        case 0x062E: mask |= kArBitKha;   break; // خ
        case 0x0637: mask |= kArBitTa;    break; // ط
        case 0x062D: mask |= kArBitHa;    break; // ح
        case 0x063A: mask |= kArBitGhayn; break; // غ
        case 0x0642: mask |= kArBitQaf;   break; // ق
        default: break;
        }
    }
    return mask;
}

bool isArabicDefiniteArticleWord(const QString &w) {
    return w == QLatin1String("al") || w == QLatin1String("an") || w == QLatin1String("ar")
        || w == QLatin1String("as") || w == QLatin1String("ash") || w == QLatin1String("at")
        || w == QLatin1String("az") || w == QLatin1String("ad") || w == QLatin1String("adh")
        || w == QLatin1String("l");
}

bool isSurahPrefixWord(const QString &w) {
    return w == QLatin1String("sura") || w == QLatin1String("surah")
        || w == QLatin1String("surat") || w == QLatin1String("sur");
}

// Normalizes Latin & Arabizi/Franco-Arabic transliterations (Algerian/Maghrebi + pan-Arabic
// conventions: 3=ع, 7=ح, 9=ق, 2=أ/ء, 5=خ, 6=ط, 8/3'=غ, 7'=خ, ch=sh, ou=u, o=u, e=a,
// optional trailing h/e, doubled letters) into canonical phonetic full & stem forms.
void normalizePhoneticLatin(const QString &input,
                            QString &outFull,
                            QString &outStem,
                            uint8_t *outArabiziHint = nullptr) {
    outFull.clear();
    outStem.clear();
    if (outArabiziHint)
        *outArabiziHint = 0;

    if (!hasAsciiLatin(input))
        return;

    // 1. Lowercase, strip Latin accents, convert Arabic-Indic digits -> ASCII.
    QString raw;
    raw.reserve(input.size() + 4);
    for (const QChar qc : input) {
        const ushort u = qc.unicode();
        if (u >= 0x0660 && u <= 0x0669) {
            raw.append(QChar('0' + (u - 0x0660)));
        } else if (u >= 0x06F0 && u <= 0x06F9) {
            raw.append(QChar('0' + (u - 0x06F0)));
        } else if (u >= 0x00C0 && u <= 0x024F) {
            const QString nfd = QString(qc).normalized(QString::NormalizationForm_D);
            for (const QChar dc : nfd) {
                if (dc.category() != QChar::Mark_NonSpacing)
                    raw.append(dc.toLower());
            }
        } else if (u < 128) {
            raw.append(qc.toLower());
        } else {
            raw.append(QLatin1Char(' '));
        }
    }

    // 2. Decode Arabizi digits & digraphs while preserving word boundaries on spaces/hyphens.
    QString decoded;
    decoded.reserve(raw.size() + 8);
    uint8_t hint = 0;
    const int rn = raw.size();
    for (int i = 0; i < rn; ++i) {
        const QChar c = raw.at(i);
        const QChar next = (i + 1 < rn) ? raw.at(i + 1) : QChar();
        if (c == QLatin1Char('3') && next == QLatin1Char('\'')) {
            decoded.append(QStringLiteral("gh"));
            hint |= kArBitGhayn;
            ++i;
            continue;
        }
        if (c == QLatin1Char('7') && next == QLatin1Char('\'')) {
            decoded.append(QStringLiteral("kh"));
            hint |= kArBitKha;
            ++i;
            continue;
        }
        if (c == QLatin1Char('6') && next == QLatin1Char('\'')) {
            decoded.append(QStringLiteral("dh"));
            ++i;
            continue;
        }
        switch (c.unicode()) {
        case '2': hint |= kArBitHamza; break; // hamza/alef (matches stripped apostrophe in Ma'idah, Isra, Mu'minun)
        case '3': hint |= kArBitAyn;   break; // ع (matches stripped apostrophe in 'Asr, 'Imran, Waqi'ah, Ra'd)
        case '4': decoded.append(QStringLiteral("dh")); break;
        case '5': decoded.append(QStringLiteral("kh")); hint |= kArBitKha; break;
        case '6': decoded.append(QLatin1Char('t'));     hint |= kArBitTa;  break;
        case '7': decoded.append(QLatin1Char('h'));     hint |= kArBitHa;  break;
        case '8': decoded.append(QStringLiteral("gh")); hint |= kArBitGhayn; break;
        case '9': decoded.append(QLatin1Char('q'));     hint |= kArBitQaf; break;
        case '\'':
        case '`':
        case 0x2019:
            // Apostrophe inside Arabic transliteration (e.g. Al-'Asr, Ar-Ra'd, Al-Ma'idah) is silent!
            break;
        default:
            if (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
                decoded.append(c);
            else if (c == QLatin1Char(' ') || c == QLatin1Char('-') || c == QLatin1Char('_'))
                decoded.append(QLatin1Char(' '));
            break;
        }
    }
    if (outArabiziHint)
        *outArabiziHint = hint;

    // 3. Phonetic canonicalization per word (French/Maghrebi + English transliteration harmony).
    auto canonWord = [](const QString &w) -> QString {
        if (w.isEmpty())
            return {};
        QString s;
        s.reserve(w.size());
        const int n = w.size();
        for (int i = 0; i < n; ++i) {
            const QChar c = w.at(i);
            const QChar next = (i + 1 < n) ? w.at(i + 1) : QChar();
            if (c == QLatin1Char('c') && next == QLatin1Char('h')) {
                s.append(QStringLiteral("sh"));
                ++i;
            } else if (c == QLatin1Char('p') && next == QLatin1Char('h')) {
                s.append(QLatin1Char('f'));
                ++i;
            } else if ((c == QLatin1Char('o') && next == QLatin1Char('u'))
                       || (c == QLatin1Char('o') && next == QLatin1Char('o'))) {
                s.append(QLatin1Char('u'));
                ++i;
            } else if (c == QLatin1Char('e') && next == QLatin1Char('e')) {
                s.append(QLatin1Char('i'));
                ++i;
            } else if (c == QLatin1Char('a') && next == QLatin1Char('w')) {
                s.append(QStringLiteral("au"));
                ++i;
            } else if ((c == QLatin1Char('e') && next == QLatin1Char('i'))
                       || (c == QLatin1Char('e') && next == QLatin1Char('y'))) {
                s.append(QStringLiteral("ai"));
                ++i;
            } else if (c == QLatin1Char('o')) {
                s.append(QLatin1Char('u'));
            } else if (c == QLatin1Char('y')) {
                s.append(QLatin1Char('i'));
            } else {
                s.append(c);
            }
        }

        // Strip silent French-style trailing 'e' after a consonant (e.g. rahmane -> rahman, yassine -> yasin).
        if (s.size() >= 4 && s.endsWith(QLatin1Char('e'))) {
            const QChar prev = s.at(s.size() - 2);
            if (prev != QLatin1Char('a') && prev != QLatin1Char('e')
                && prev != QLatin1Char('i') && prev != QLatin1Char('u')) {
                s.chop(1);
            }
        }

        // Map remaining 'e' -> 'a' (el->al, mohamed->muhamad, beled->balad, qelem->qalam).
        for (int i = 0; i < s.size(); ++i) {
            if (s.at(i) == QLatin1Char('e'))
                s[i] = QLatin1Char('a');
        }

        // Collapse consecutive duplicate characters (muhammad->muhamad, haqqa->haqa, shuraa->shura, hajj->haj).
        QString dedup;
        dedup.reserve(s.size());
        for (const QChar c : s) {
            if (dedup.isEmpty() || dedup.back() != c)
                dedup.append(c);
        }

        // Normalize Arabic ta marbuta trailing "-ah" -> "-a" (fatihah == fatiha, baqarah == baqara, waqiah == waqia).
        if (dedup.size() >= 4 && dedup.endsWith(QLatin1String("ah")))
            dedup.chop(1);

        return dedup;
    };

    const QStringList rawWords = decoded.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList words;
    words.reserve(rawWords.size());
    for (const QString &rw : rawWords) {
        const QString cw = canonWord(rw);
        if (!cw.isEmpty())
            words.append(cw);
    }
    if (words.isEmpty())
        return;

    // Drop optional leading "surah" / "sura" / "sourat" prefix word if followed by the Surah name.
    if (words.size() >= 2 && isSurahPrefixWord(words.first()))
        words.removeFirst();

    outFull = words.join(QString());

    // Build stem form by stripping Arabic definite article ("al-", "el-", "ar-", "as-", "ash-", etc.).
    if (words.size() >= 2 && isArabicDefiniteArticleWord(words.first())) {
        QStringList stemWords = words.mid(1);
        outStem = stemWords.join(QString());
    } else if (words.size() == 1 && outFull.size() >= 5 && outFull.startsWith(QLatin1String("al"))) {
        // Also support compact "alfati7a" / "elba9ara" / "el3asr" / "alra7man" without spaces!
        outStem = outFull.mid(2);
    } else {
        outStem = outFull;
    }
}

void buildPreparedSimple(const QString &text, QuranSearchEngine::PreparedText &out) {
    std::vector<int> map;
    map.reserve(size_t(text.size()));
    for (int i = 0; i < text.size(); ++i)
        map.push_back(i);
    buildPreparedFromBuf(text, map, out);
}

// Kite-style Flea matcher with reusable zero-allocation DP & Damerau-Levenshtein buffers.
class TokenMatcher {
public:
    explicit TokenMatcher(const QString &normToken) {
        m_needle.reserve(size_t(normToken.size()));
        for (const QChar qc : normToken) {
            const char32_t c = qc.unicode();
            m_needle.push_back(c);
            m_bits |= letterBit(c);
        }
        m_budget = editBudgetFor(int(m_needle.size()));
        m_best.resize(m_needle.size() + 1, kDead);
        m_end.resize(m_needle.size() + 1, kDead);
    }

    bool empty() const { return m_needle.empty(); }
    int size() const { return int(m_needle.size()); }
    int budget() const { return m_budget; }
    uint64_t bits() const { return m_bits; }

    // Matches this single token against a single word slice inside a PreparedText.
    // Returns score >= 0 on match, -1 on miss.
    int matchWord(const std::vector<QuranSearchEngine::FoldedLetter> &letters,
                  const QuranSearchEngine::PreparedWord &word) {
        const int qLen = int(m_needle.size());
        if (qLen == 0 || word.len == 0)
            return -1;

        const int wStart = word.start;
        const int wLen = word.len;

        // 1. Exact & prefix match (fastest path, highest tier!)
        if (wLen >= qLen) {
            bool pref = true;
            for (int i = 0; i < qLen; ++i) {
                if (letters[wStart + i].ch != m_needle[i]) {
                    pref = false;
                    break;
                }
            }
            if (pref) {
                if (wLen == qLen)
                    return kExactScore;
                // Slight preference for tighter prefixes (e.g. "بلاغ" in "بلاغا" over a 10-letter word)
                return kPrefixScore - std::min(50000, (wLen - qLen) * 800);
            }
        }

        // 2. Contiguous substring match inside the word (handles Arabic prefixes like الـ, و, ف, ب, ل, ك!)
        if (wLen > qLen && (word.bits & m_bits) == m_bits) {
            for (int off = 1; off + qLen <= wLen; ++off) {
                bool ok = true;
                for (int i = 0; i < qLen; ++i) {
                    if (letters[wStart + off + i].ch != m_needle[i]) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    // Arabic definite article "ال" or proclitic "و/ف/ب/ل" followed by exact stem gets huge boost!
                    const bool isDefArt = (off == 2 && letters[wStart].ch == 0x0627 && letters[wStart + 1].ch == 0x0644);
                    const bool isProclitic = (off == 1 && (letters[wStart].ch == 0x0648 || letters[wStart].ch == 0x0641
                                                           || letters[wStart].ch == 0x0628 || letters[wStart].ch == 0x0644
                                                           || letters[wStart].ch == 0x0643));
                    const bool exactStem = (off + qLen == wLen);
                    if ((isDefArt || isProclitic) && exactStem)
                        return kExactScore - 250000;
                    if (isDefArt || isProclitic)
                        return kPrefixScore - 250000 - (wLen - off - qLen) * 500;
                    return kSubstrScore - off * 1000 - (wLen - off - qLen) * 400;
                }
            }
        }

        // 3. Banded Damerau-Levenshtein typo match (only if length >= 4 and bitmask distance <= budget!)
        if (m_budget <= 0)
            return -1;
        if (std::abs(wLen - qLen) > m_budget + 2)
            return -1;
        if (popcount64(m_bits & ~word.bits) > m_budget)
            return -1;

        const int dist = damerauWordDist(letters, wStart, wLen);
        if (dist >= 0 && dist <= m_budget) {
            return kTypoScore - dist * 100000 - std::abs(wLen - qLen) * 1000;
        }
        return -1;
    }

    // Full Kite Flea field matcher (for Surah titles, meanings, Latin transliterations).
    int matchField(const QuranSearchEngine::PreparedText &field) {
        const int qLen = int(m_needle.size());
        if (qLen == 0)
            return 0;
        const auto &letters = field.letters;
        const int n = int(letters.size());
        if (n == 0)
            return -1;

        auto prefixAt = [&](int at) -> bool {
            if (at + qLen > n)
                return false;
            for (int i = 0; i < qLen; ++i) {
                if (letters[at + i].ch != m_needle[i])
                    return false;
            }
            return true;
        };

        if (prefixAt(0))
            return (n == qLen) ? kExactScore : (kPrefixScore - std::min(50000, (n - qLen) * 400));

        for (int at = 1; at < n; ++at) {
            if (letters[at].boundary && prefixAt(at))
                return kWordScore - std::min(50000, at * 200);
        }

        // Contiguous substring
        if ((field.bits & m_bits) == m_bits && n > qLen) {
            for (int at = 1; at + qLen <= n; ++at) {
                if (prefixAt(at))
                    return kSubstrScore - std::min(50000, at * 200);
            }
        }

        // Kite DP subsequence check when all query chars exist in field bitmask
        if ((field.bits & m_bits) == m_bits) {
            int qi = 0;
            for (int i = 0; i < n && qi < qLen; ++i) {
                if (letters[i].ch == m_needle[qi])
                    ++qi;
            }
            if (qi == qLen) {
                std::fill(m_best.begin(), m_best.end(), kDead);
                std::fill(m_end.begin(), m_end.end(), kDead);
                m_best[0] = 0;
                int hit = kDead;
                for (const auto &letter : letters) {
                    for (int k = qLen; k >= 1; --k) {
                        int matched = kDead;
                        if (m_needle[k - 1] == letter.ch) {
                            matched = std::max(m_best[k - 1], m_end[k - 1] + kRunBonus)
                                      + (letter.boundary ? kBoundaryBonus : 0)
                                      + kBaseBonus;
                        }
                        m_best[k] = std::max(m_best[k] - 1, matched);
                        m_end[k] = matched;
                    }
                    hit = std::max(hit, m_end[qLen]);
                }
                if (hit > kDead / 2)
                    return kSubseqScore + std::clamp(hit, -kHitSpan, kHitSpan);
            }
        }

        // Typo match at word boundaries inside field
        if (m_budget <= 0 || popcount64(m_bits & ~field.bits) > m_budget)
            return -1;

        int bestDist = m_budget + 1;
        for (int start = 0; start < n; ++start) {
            if (!letters[start].boundary)
                continue;
            int wEnd = start;
            while (wEnd < n && !isSeparator(letters[wEnd].ch))
                ++wEnd;
            const int d = damerauWordDist(letters, start, wEnd - start);
            if (d >= 0 && d < bestDist)
                bestDist = d;
            // Also try full suffix from boundary for multi-word queries like "al baqra"
            if (n - start > wEnd - start && n - start <= qLen + m_budget + 2) {
                const int d2 = damerauWordDist(letters, start, n - start);
                if (d2 >= 0 && d2 < bestDist)
                    bestDist = d2;
            }
        }
        if (bestDist <= m_budget)
            return kTypoScore - bestDist * 100000;
        return -1;
    }

private:
    int damerauWordDist(const std::vector<QuranSearchEngine::FoldedLetter> &letters, int wStart, int wLen) {
        const int qLen = int(m_needle.size());
        if (wLen <= 0 || qLen <= 0)
            return -1;
        // Allow comparing against whole word OR prefix of word of length up to qLen + budget
        const int len = std::min(wLen, qLen + m_budget);
        if (std::abs(len - qLen) > m_budget)
            return -1;

        const int stride = len + 1;
        const int inf = m_budget + 1;
        if (int(m_dOlder.size()) < stride) {
            m_dOlder.resize(size_t(stride));
            m_dPrev.resize(size_t(stride));
            m_dCur.resize(size_t(stride));
        }

        std::fill_n(m_dOlder.begin(), stride, inf);
        for (int j = 0; j <= len; ++j)
            m_dPrev[j] = (j <= m_budget) ? j : inf;

        for (int i = 1; i <= qLen; ++i) {
            std::fill_n(m_dCur.begin(), stride, inf);
            m_dCur[0] = (i <= m_budget) ? i : inf;
            const char32_t a = m_needle[i - 1];
            const int jMin = std::max(1, i - m_budget);
            const int jMax = std::min(len, i + m_budget);
            int rowMin = m_dCur[0];
            for (int j = jMin; j <= jMax; ++j) {
                const char32_t b = letters[wStart + j - 1].ch;
                int v = m_dPrev[j - 1] + (a == b ? 0 : 1);
                v = std::min(v, m_dPrev[j] + 1);
                v = std::min(v, m_dCur[j - 1] + 1);
                if (i > 1 && j > 1 && a == letters[wStart + j - 2].ch && m_needle[i - 2] == b)
                    v = std::min(v, m_dOlder[j - 2] + 1);
                v = std::min(v, inf);
                m_dCur[j] = v;
                rowMin = std::min(rowMin, v);
            }
            m_dOlder.swap(m_dPrev);
            m_dPrev.swap(m_dCur);
            if (rowMin > m_budget)
                return -1;
        }

        // Accept match at exact word end OR prefix end when the remaining suffix is short
        int best = inf;
        if (wLen <= len) {
            best = m_dPrev[wLen];
        } else {
            for (int j = std::max(1, qLen - m_budget); j <= len; ++j)
                best = std::min(best, m_dPrev[j]);
        }
        return (best <= m_budget) ? best : -1;
    }

    std::vector<char32_t> m_needle;
    uint64_t m_bits = 0;
    int m_budget = 0;
    std::vector<int> m_best;
    std::vector<int> m_end;
    std::vector<int> m_dOlder;
    std::vector<int> m_dPrev;
    std::vector<int> m_dCur;
};

} // namespace

void QuranSearchEngine::clear() {
    m_surahs.clear();
    m_verses.clear();
}

QString QuranSearchEngine::normalizeDigits(const QString &input) {
    QString out;
    out.reserve(input.size());
    for (const QChar qc : input) {
        const ushort u = qc.unicode();
        if (u >= 0x0660 && u <= 0x0669)
            out.append(QChar('0' + (u - 0x0660)));
        else if (u >= 0x06F0 && u <= 0x06F9)
            out.append(QChar('0' + (u - 0x06F0)));
        else
            out.append(qc);
    }
    return out;
}

void QuranSearchEngine::normalizeDual(const QString &input, PreparedText &outImla, PreparedText &outBare) {
    QString imlaStr, bareStr;
    std::vector<int> imlaMap, bareMap;
    imlaStr.reserve(input.size() + 8);
    bareStr.reserve(input.size());
    imlaMap.reserve(size_t(input.size() + 8));
    bareMap.reserve(size_t(input.size()));

    auto appendNormalizedSpace = [](QString &s, std::vector<int> &m, int idx) {
        if (!s.isEmpty() && s.back() != QLatin1Char(' ')) {
            s.append(QLatin1Char(' '));
            m.push_back(idx);
        }
    };

    const int n = input.size();
    ushort lastRawBase = 0;
    for (int i = 0; i < n; ++i) {
        const QChar qc = input.at(i);
        const ushort u = qc.unicode();

        if (u == 0x0670) {
            // Uthmani dagger alif (ٰ):
            // - In Imla'i form:
            //   * After و (e.g. الصَّلَوٰة, الزَّكَوٰة, الحَيَوٰة, الرِّبَوٰا): replace preceding و with ا -> الصلاه / الزكاه / الحياه!
            //   * After ى (e.g. مُوسَىٰ, عَلَىٰ, هُدًى): keep ي without doubling!
            //   * After any other letter (e.g. بَلَٰغٌ, الْكِتَٰبُ, الرَّحْمَٰن, إِبْرَٰهِيم, صِرَٰطَ): insert ا -> بلاغ, الكتاب, الرحمان, ابراهيم, صراط!
            // - In Bare form: strip completely so الرحمن / هذا / ذلك / لكن / اله ALSO match exact!
            if (lastRawBase == 0x0648 && !imlaStr.isEmpty() && imlaStr.back().unicode() == 0x0648) {
                imlaStr[imlaStr.size() - 1] = QChar(0x0627);
            } else if (lastRawBase != 0x0649 && lastRawBase != 0x0627 && lastRawBase != 0x0671) {
                if (imlaStr.isEmpty() || imlaStr.back().unicode() != 0x0627) {
                    imlaStr.append(QChar(0x0627));
                    imlaMap.push_back(i);
                }
            }
            continue;
        }

        if (qc.isSpace()) {
            appendNormalizedSpace(imlaStr, imlaMap, i);
            appendNormalizedSpace(bareStr, bareMap, i);
            lastRawBase = 0;
            continue;
        }

        // Latin diacritics decomposition (e.g. Al-Fātiḥah -> al-fatihah)
        if (u >= 0x00C0 && u <= 0x024F) {
            const QString nfd = QString(qc).normalized(QString::NormalizationForm_D);
            for (const QChar dc : nfd) {
                if (dc.category() == QChar::Mark_NonSpacing)
                    continue;
                const QChar low = dc.toLower();
                imlaStr.append(low);
                imlaMap.push_back(i);
                bareStr.append(low);
                bareMap.push_back(i);
            }
            lastRawBase = 0;
            continue;
        }

        const ushort cu = canonicalChar(u);
        if (cu == 0)
            continue;

        // Track original base letter (before mapping ى->ي) so ىٰ vs يٰ are handled accurately.
        if ((u >= 0x0621 && u <= 0x064A) || u == 0x0671)
            lastRawBase = u;
        else if (!QChar(u).isMark())
            lastRawBase = 0;

        const QChar outCh = (cu < 128) ? QChar(cu).toLower() : QChar(cu);
        imlaStr.append(outCh);
        imlaMap.push_back(i);
        bareStr.append(outCh);
        bareMap.push_back(i);
    }

    while (!imlaStr.isEmpty() && imlaStr.back() == QLatin1Char(' ')) {
        imlaStr.chop(1);
        imlaMap.pop_back();
    }
    while (!bareStr.isEmpty() && bareStr.back() == QLatin1Char(' ')) {
        bareStr.chop(1);
        bareMap.pop_back();
    }

    buildPreparedFromBuf(imlaStr, imlaMap, outImla);
    buildPreparedFromBuf(bareStr, bareMap, outBare);
}

QString QuranSearchEngine::normalizeQuery(const QString &input) {
    PreparedText imla, bare;
    normalizeDual(input, imla, bare);
    return imla.text;
}

void QuranSearchEngine::indexSurahs(const QVector<SurahInput> &surahs) {
    m_surahs.clear();
    m_surahs.reserve(size_t(surahs.size()));
    for (const SurahInput &s : surahs) {
        IndexedSurah idx;
        idx.surahIndex = s.index;
        idx.number = s.number;
        PreparedText dummy;
        normalizeDual(s.name, idx.name, dummy);
        buildCompactLatinArabic(s.name, idx.nameCompact);
        QString phonFull, phonStem;
        normalizePhoneticLatin(s.name, phonFull, phonStem);
        buildPreparedSimple(phonFull, idx.phoneticFull);
        buildPreparedSimple(phonStem, idx.phoneticStem);
        normalizeDual(s.arabic, idx.arabicImla, idx.arabicBare);
        normalizeDual(s.meaning, idx.meaning, dummy);
        idx.arabiziMask = computeArabicSurahMask(s.arabic);
        m_surahs.push_back(std::move(idx));
    }
}

void QuranSearchEngine::indexVerses(const QVector<VerseInput> &verses) {
    m_verses.clear();
    m_verses.reserve(size_t(verses.size()));
    for (const VerseInput &v : verses) {
        IndexedVerse idx;
        idx.verseIndex = v.index;
        idx.surah = v.surah;
        idx.ayah = v.ayah;
        idx.page = v.page;
        idx.juz = v.juz;
        normalizeDual(v.text, idx.imla, idx.bare);
        extractWords(idx.imla, idx.imlaWords);
        extractWords(idx.bare, idx.bareWords);
        idx.combinedBits = idx.imla.bits | idx.bare.bits;
        m_verses.push_back(std::move(idx));
    }
}

QVector<QuranSearchEngine::SurahHit> QuranSearchEngine::searchSurahs(const QString &query, int limit) const {
    const QString trimmed = normalizeDigits(query).trimmed();
    if (trimmed.isEmpty())
        return {};

    bool isNum = false;
    const int num = trimmed.toInt(&isNum);
    const QString normQ = normalizeQuery(trimmed);
    QString compactQ;
    compactQ.reserve(normQ.size());
    for (const QChar c : normQ) {
        if (c.isLetterOrNumber())
            compactQ.append(c);
    }

    TokenMatcher matcher(normQ);
    TokenMatcher compactMatcher(compactQ);

    QString phonFullQ, phonStemQ;
    uint8_t arabiziHint = 0;
    if (!isNum)
        normalizePhoneticLatin(trimmed, phonFullQ, phonStemQ, &arabiziHint);

    TokenMatcher phonFullMatcher(phonFullQ);
    TokenMatcher phonStemMatcher((phonStemQ != phonFullQ) ? phonStemQ : QString());

    QVector<SurahHit> hits;
    hits.reserve(16);

    for (const IndexedSurah &s : m_surahs) {
        int best = -1;
        if (isNum) {
            if (s.number == num)
                best = kExactScore + 500000;
            else if (QString::number(s.number).startsWith(trimmed))
                best = kPrefixScore + 100000 - s.number;
        }
        if (!matcher.empty()) {
            best = std::max(best, matcher.matchField(s.name));
            best = std::max(best, matcher.matchField(s.arabicImla));
            best = std::max(best, matcher.matchField(s.arabicBare));
            const int meanScore = matcher.matchField(s.meaning);
            if (meanScore >= 0)
                best = std::max(best, meanScore - 400000);
        }
        if (!compactMatcher.empty()) {
            const int cScore = compactMatcher.matchField(s.nameCompact);
            if (cScore >= 0)
                best = std::max(best, cScore - 50000);
        }
        if (!phonFullMatcher.empty()) {
            int pBest = -1;
            const int pf = phonFullMatcher.matchField(s.phoneticFull);
            if (pf >= 0)
                pBest = std::max(pBest, pf - 20000);
            const int ps = phonFullMatcher.matchField(s.phoneticStem);
            if (ps >= 0)
                pBest = std::max(pBest, ps - 10000);
            if (!phonStemMatcher.empty()) {
                const int ps2 = phonStemMatcher.matchField(s.phoneticStem);
                if (ps2 >= 0)
                    pBest = std::max(pBest, ps2 - 15000);
                const int pf2 = phonStemMatcher.matchField(s.phoneticFull);
                if (pf2 >= 0)
                    pBest = std::max(pBest, pf2 - 35000);
            }
            if (pBest >= 0 && arabiziHint != 0) {
                // Boost Surahs whose Arabic name actually contains the Arabizi-indicated consonants (3=ع, 7=ح, 9=ق, 5=خ, 2=أ/ء, 6=ط).
                if ((s.arabiziMask & arabiziHint) == arabiziHint)
                    pBest += 120000;
                else
                    pBest -= 250000;
            }
            best = std::max(best, pBest);
        }
        if (best >= 0)
            hits.append({s.surahIndex, best});
    }

    std::stable_sort(hits.begin(), hits.end(), [&](const SurahHit &a, const SurahHit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.surahIndex < b.surahIndex;
    });
    if (limit > 0 && hits.size() > limit)
        hits.resize(limit);
    return hits;
}

QVector<QuranSearchEngine::VerseHit> QuranSearchEngine::searchVerses(const QString &textQuery,
                                                                     const QStringList &quotedPhrases,
                                                                     int surahFilter,
                                                                     int pageFilter,
                                                                     int juzFilter,
                                                                     int limit) const {
    const QString normFull = normalizeQuery(textQuery);
    const QStringList rawTokens = normFull.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    QStringList normPhrases;
    normPhrases.reserve(quotedPhrases.size());
    for (const QString &ph : quotedPhrases) {
        const QString np = normalizeQuery(ph);
        if (!np.isEmpty())
            normPhrases.append(np);
    }

    if (rawTokens.isEmpty() && normPhrases.isEmpty())
        return {};

    // Build reusable Kite matchers for each query token.
    std::vector<TokenMatcher> matchers;
    matchers.reserve(size_t(rawTokens.size()));
    uint64_t requiredExactBits = 0;
    int totalEditBudget = 0;
    for (const QString &tok : rawTokens) {
        TokenMatcher m(tok);
        if (!m.empty()) {
            requiredExactBits |= m.bits();
            totalEditBudget += m.budget();
            matchers.push_back(std::move(m));
        }
    }

    // Require bits from quoted phrases strictly (exact match).
    uint64_t phraseBits = 0;
    for (const QString &ph : normPhrases) {
        for (const QChar c : ph)
            phraseBits |= letterBit(c.unicode());
    }

    const bool multiToken = (matchers.size() >= 2);
    const int nTok = int(matchers.size());

    QVector<VerseHit> hits;
    hits.reserve(256);

    for (const IndexedVerse &v : m_verses) {
        if (surahFilter > 0 && v.surah != surahFilter)
            continue;
        if (pageFilter > 0 && v.page != pageFilter)
            continue;
        if (juzFilter > 0 && v.juz != juzFilter)
            continue;

        // O(1) bitmask pre-filter across all 6,236 verses!
        if ((v.combinedBits & phraseBits) != phraseBits)
            continue;
        if (nTok > 0 && popcount64(requiredExactBits & ~v.combinedBits) > totalEditBudget)
            continue;

        // Verify quoted exact phrases on either Imla'i or Bare orthography.
        int firstMatchOrigPos = -1;
        bool phrasesOk = true;
        for (const QString &ph : normPhrases) {
            int pos = v.imla.text.indexOf(ph);
            int origPos = (pos >= 0 && pos < int(v.imla.origMap.size())) ? v.imla.origMap[pos] : -1;
            if (pos < 0) {
                pos = v.bare.text.indexOf(ph);
                origPos = (pos >= 0 && pos < int(v.bare.origMap.size())) ? v.bare.origMap[pos] : -1;
            }
            if (pos < 0) {
                phrasesOk = false;
                break;
            }
            if (firstMatchOrigPos < 0 || origPos < firstMatchOrigPos)
                firstMatchOrigPos = origPos;
        }
        if (!phrasesOk)
            continue;

        int totalScore = normPhrases.size() * kExactScore;

        if (nTok > 0) {
            // Bonus if the entire multi-token query matches as a contiguous phrase!
            int phraseBonus = 0;
            if (multiToken) {
                int pIdx = v.imla.text.indexOf(normFull);
                if (pIdx >= 0) {
                    const bool atBound = (pIdx == 0 || v.imla.text.at(pIdx - 1) == QLatin1Char(' '));
                    phraseBonus = atBound ? 2500000 : 1800000;
                    if (pIdx < int(v.imla.origMap.size()))
                        firstMatchOrigPos = v.imla.origMap[pIdx];
                } else {
                    pIdx = v.bare.text.indexOf(normFull);
                    if (pIdx >= 0) {
                        const bool atBound = (pIdx == 0 || v.bare.text.at(pIdx - 1) == QLatin1Char(' '));
                        phraseBonus = atBound ? 2400000 : 1700000;
                        if (pIdx < int(v.bare.origMap.size()))
                            firstMatchOrigPos = v.bare.origMap[pIdx];
                    }
                }
            }

            // Match every token against both Imla'i and Bare word lists.
            bool allMatched = true;
            int minWordIdx = std::numeric_limits<int>::max();
            int maxWordIdx = -1;
            int prevWordIdx = -1;
            int inOrderCount = 0;
            int minTokenScore = std::numeric_limits<int>::max();

            for (int ti = 0; ti < nTok; ++ti) {
                TokenMatcher &tm = matchers[ti];
                int bestTokScore = -1;
                int bestWordIdx = -1;
                int bestOrigPos = -1;

                auto scanWords = [&](const PreparedText &pt, const std::vector<PreparedWord> &words) {
                    for (int wi = 0; wi < int(words.size()); ++wi) {
                        const int sc = tm.matchWord(pt.letters, words[wi]);
                        if (sc > bestTokScore) {
                            bestTokScore = sc;
                            bestWordIdx = wi;
                            bestOrigPos = words[wi].origPos;
                            if (bestTokScore == kExactScore)
                                break;
                        }
                    }
                };

                scanWords(v.imla, v.imlaWords);
                if (bestTokScore < kExactScore)
                    scanWords(v.bare, v.bareWords);

                if (bestTokScore < 0) {
                    allMatched = false;
                    break;
                }

                totalScore += bestTokScore / nTok;
                minTokenScore = std::min(minTokenScore, bestTokScore);
                if (bestWordIdx >= 0) {
                    if (prevWordIdx >= 0 && bestWordIdx > prevWordIdx)
                        ++inOrderCount;
                    prevWordIdx = bestWordIdx;
                    minWordIdx = std::min(minWordIdx, bestWordIdx);
                    maxWordIdx = std::max(maxWordIdx, bestWordIdx);
                }
                if (firstMatchOrigPos < 0 || (bestOrigPos >= 0 && bestOrigPos < firstMatchOrigPos))
                    firstMatchOrigPos = bestOrigPos;
            }

            if (!allMatched)
                continue;

            totalScore += phraseBonus;
            if (multiToken && maxWordIdx >= minWordIdx) {
                const int span = maxWordIdx - minWordIdx;
                // Reward tight proximity and matching query word order.
                totalScore += inOrderCount * 150000;
                totalScore -= std::min(300000, span * 12000);
            }
            // Gently prefer shorter, more focused verses on ties.
            totalScore -= std::min(80000, int(v.imlaWords.size()) * 150);
            // Penalize pure typo matches slightly below exact/prefix matches.
            if (minTokenScore < kSubstrScore)
                totalScore -= 200000;
        }

        hits.append({v.verseIndex, totalScore, firstMatchOrigPos});
    }

    std::stable_sort(hits.begin(), hits.end(), [&](const VerseHit &a, const VerseHit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.verseIndex < b.verseIndex;
    });

    if (limit > 0 && hits.size() > limit)
        hits.resize(limit);
    return hits;
}
