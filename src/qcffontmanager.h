#pragma once

#include <QColor>
#include <QString>

// On-demand, thread-safe manager for the compressed 604-page official King Fahd Complex
// QCF V4 (COLR/CPAL) font pack (`qcf_v4.pack`).
// Decompresses only the requested page (~0.6 ms via libzstd), patches its 16-entry CPAL
// color palette in RAM for Cream/Sepia/Night + Tajweed ON/OFF (with illuminated bronze-gold
// Ayah rosettes), and maintains a small bounded LRU cache in QFontDatabase (< 6 MB RAM).
class QcfFontManager {
public:
    static QcfFontManager &instance();

    bool isAvailable() const;

    // Returns the loaded QFont family name for `pageNum` (1..604) tuned to the given paper
    // palette (`themeMode`: 0 = Cream, 1 = Sepia, 2 = Night) and Tajweed toggle.
    // Returns an empty string if the pack is unavailable (renderer gracefully falls back).
    QString fontFamilyForPage(int pageNum, int themeMode, bool tajweedEnabled, const QColor &ink);

private:
    QcfFontManager();
    ~QcfFontManager();
    QcfFontManager(const QcfFontManager &) = delete;
    QcfFontManager &operator=(const QcfFontManager &) = delete;

    struct Impl;
    Impl *d = nullptr;
};
