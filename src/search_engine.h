#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>
#include <vector>

// Standalone, zero-allocation-hot-path Quranic fuzzy finder modeled on Kite's Flea ranker,
// combining 64-bit Arabic+Latin bitmask pre-filtering, dual Uthmani/Imla'i orthography
// normalization (so modern Arabic like "بلاغ", "الصلاة", "الكتاب", "الرحمن" always match
// Uthmani dagger-alif spellings like "بَلَٰغٌ", "الصَّلَوٰةَ", "الْكِتَٰبُ"), contiguous
// phrase/proximity scoring, and banded Damerau-Levenshtein typo tolerance.
class QuranSearchEngine {
public:
    struct FoldedLetter {
        char32_t ch = 0;
        bool boundary = false;
    };

    struct PreparedText {
        std::vector<FoldedLetter> letters;
        QString text;
        std::vector<int> origMap; // maps index in `text`/`letters` -> index in original string
        uint64_t bits = 0;
    };

    struct PreparedWord {
        int start = 0;       // start offset inside parent PreparedText
        int len = 0;
        int origPos = 0;
        uint64_t bits = 0;
    };

    struct VerseInput {
        int index = 0;
        int surah = 0;
        int ayah = 0;
        int page = 1;
        int juz = 1;
        QString text;
    };

    struct SurahInput {
        int index = 0;
        int number = 0;
        QString name;
        QString arabic;
        QString meaning;
    };

    struct VerseHit {
        int verseIndex = -1;
        int score = 0;
        int matchOrigPos = -1;
    };

    struct SurahHit {
        int surahIndex = -1;
        int score = 0;
    };

    void clear();
    void indexSurahs(const QVector<SurahInput> &surahs);
    void indexVerses(const QVector<VerseInput> &verses);

    // Converts Arabic-Indic digits (٠-٩, ۰-۹) to ASCII digits (0-9) for seamless Arabic input.
    static QString normalizeDigits(const QString &input);

    // Normalizes query text into canonical Arabic/Latin searchable form (handles Uthmani
    // dagger-alif, hamza/alef variants, teh marbuta, alef maqsura, diacritics, Latin accents).
    static QString normalizeQuery(const QString &input);

    // Dual-orthography normalization of a Quranic string (returns both Imla'i & bare forms).
    static void normalizeDual(const QString &input, PreparedText &outImla, PreparedText &outBare);

    // Fuzzy-ranks surahs (Arabic name, Latin transliteration, English meaning, number).
    QVector<SurahHit> searchSurahs(const QString &query, int limit = 114) const;

    // Fuzzy-ranks verses with optional surah/page/juz filters and quoted exact phrases.
    QVector<VerseHit> searchVerses(const QString &textQuery,
                                   const QStringList &quotedPhrases,
                                   int surahFilter = -1,
                                   int pageFilter = -1,
                                   int juzFilter = -1,
                                   int limit = 100) const;

private:
    struct IndexedVerse {
        int verseIndex = 0;
        int surah = 0;
        int ayah = 0;
        int page = 1;
        int juz = 1;
        PreparedText imla;
        PreparedText bare;
        std::vector<PreparedWord> imlaWords;
        std::vector<PreparedWord> bareWords;
        uint64_t combinedBits = 0;
    };

    struct IndexedSurah {
        int surahIndex = 0;
        int number = 0;
        PreparedText name;
        PreparedText nameCompact;
        PreparedText phoneticFull;
        PreparedText phoneticStem;
        PreparedText arabicImla;
        PreparedText arabicBare;
        PreparedText meaning;
        uint8_t arabiziMask = 0; // bitmask of exact Arabic consonants present in Surah name
    };

    std::vector<IndexedSurah> m_surahs;
    std::vector<IndexedVerse> m_verses;
};
