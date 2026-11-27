#pragma once

#include <QColor>
#include <QImage>
#include <QString>
#include <memory>

// Lock-free, thread-safe direct FreeType2 COLR/CPAL renderer for the compressed 604-page
// official King Fahd Complex QCF V4 font pack (`qcf_v4.pack`).
//
// Zero QFontDatabase / Fontconfig calls, zero GUI-thread stalls, zero global mutex contention:
// each worker thread uses its own thread_local FT_Library and decodes a page directly from the
// read-only memory-mapped zstd archive in ~0.5 ms, rasterizing COLR v0 layers straight into
// QImage scanlines (~4-5 ms/page at 2.0x HiDPI) while reporting exact pixel ink bounds for free!
class QcfPageFace {
public:
    QcfPageFace();
    ~QcfPageFace();
    QcfPageFace(QcfPageFace &&other) noexcept;
    QcfPageFace &operator=(QcfPageFace &&other) noexcept;
    QcfPageFace(const QcfPageFace &) = delete;
    QcfPageFace &operator=(const QcfPageFace &) = delete;

    bool isValid() const;

    // Font vertical metrics in logical pixels at the given `logicalPx` size.
    qreal ascent(qreal logicalPx) const;
    qreal descent(qreal logicalPx) const;

    // Fast O(1) horizontal advance width in logical pixels (no HarfBuzz shaping needed!).
    qreal wordAdvance(const QString &glyphs, qreal logicalPx) const;

    // Configures physical FreeType pixel size + horizontal scale (for crisp lineScale < 1.0).
    void setPixelSize(qreal physPx, qreal scaleX = 1.0);

    // Rasterizes a QCF V4 word directly into `target` (supports both Format_RGBA8888_Premultiplied
    // and Format_ARGB32_Premultiplied) with `xRightPx` and `baselineYPx` in physical pixels.
    // Writes exact tight horizontal ink bounds (in physical pixels) into outInkMinX / outInkMaxX.
    void drawWord(QImage &target,
                  const QString &glyphs,
                  qreal xRightPx,
                  qreal baselineYPx,
                  qreal scaleX,
                  qreal &outInkMinX,
                  qreal &outInkMaxX) const;

private:
    friend class QcfFontManager;
    struct Impl;
    std::unique_ptr<Impl> d;
};

class QcfFontManager {
public:
    static QcfFontManager &instance();

    bool isAvailable() const;

    // Opens a thread-local FreeType2 face for `pageNum` (1..604) tuned to `themeMode`
    // (0 = Cream, 1 = Sepia, 2 = Night) and `tajweedEnabled`. Safe to call concurrently
    // from ANY worker thread with zero GUI-thread involvement!
    QcfPageFace openPageFace(int pageNum, int themeMode, bool tajweedEnabled, const QColor &ink) const;

    // Single source of truth for the tuned high-contrast standardized Tajweed color
    // corresponding to KFGQPC QCF V4 CPAL entry `cpalIndex` in `themeMode` (0=Cream, 1=Sepia, 2=Night).
    static QColor tajweedColor(int themeMode, int cpalIndex);

private:
    QcfFontManager();
    ~QcfFontManager();
    QcfFontManager(const QcfFontManager &) = delete;
    QcfFontManager &operator=(const QcfFontManager &) = delete;

    struct Impl;
    Impl *d = nullptr;
};
