#include "qcffontmanager.h"

#include <QCoreApplication>
#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QtEndian>
#include <zstd.h>

namespace {

struct PackEntry {
    quint32 offset = 0;
    quint32 compSize = 0;
    quint32 rawSize = 0;
};

QString findPackFile() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/../data/qcf_v4.pack"),
        appDir + QStringLiteral("/../../data/qcf_v4.pack"),
        appDir + QStringLiteral("/../share/quran/qcf_v4.pack"),
        QStringLiteral("/usr/share/quran/qcf_v4.pack"),
        QStringLiteral("/home/trikoo/Work/quran/data/qcf_v4.pack"),
    };
    for (const QString &path : candidates) {
        if (QFile::exists(path))
            return path;
    }
    return {};
}

void setCpalEntry(QByteArray &data, int firstColorOff, int idx, const QColor &c) {
    const int p = firstColorOff + idx * 4;
    if (p < 0 || p + 4 > data.size())
        return;
    const uchar origA = static_cast<uchar>(data[p + 3]);
    if (origA == 0)
        return;
    data[p + 0] = static_cast<char>(c.blue());
    data[p + 1] = static_cast<char>(c.green());
    data[p + 2] = static_cast<char>(c.red());
    data[p + 3] = static_cast<char>(c.alpha());
}

QByteArray patchQcfV4Ttf(QByteArray data, int themeMode, bool tajweedEnabled, const QColor &ink) {
    if (data.size() < 12)
        return data;

    QColor rosetteStroke, rosetteHalo, rosetteDigit;
    if (themeMode == 2) { // Night
        rosetteStroke = QColor(198, 158, 96, 238);
        rosetteHalo = QColor(42, 35, 26, 230);
        rosetteDigit = QColor(218, 182, 122, 245);
    } else if (themeMode == 1) { // Sepia
        rosetteStroke = QColor(138, 92, 36, 255);
        rosetteHalo = QColor(232, 212, 178, 255);
        rosetteDigit = QColor(126, 82, 30, 255);
    } else { // Cream
        rosetteStroke = QColor(152, 102, 42, 255);
        rosetteHalo = QColor(242, 226, 200, 255);
        rosetteDigit = QColor(138, 90, 34, 255);
    }

    const char modeTag = static_cast<char>('A' + (themeMode * 2 + (tajweedEnabled ? 1 : 0)));

    const quint16 numTables = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + 4));
    for (int i = 0; i < numTables; ++i) {
        const int rec = 12 + i * 16;
        if (rec + 16 > data.size())
            break;
        const QByteArray tag = data.mid(rec, 4);
        const quint32 off = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + rec + 8));
        const quint32 len = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + rec + 12));

        if (tag == "CPAL" && int(off + 12) <= data.size()) {
            const quint16 numPaletteEntries = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + off + 2));
            const quint16 numPalettes = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + off + 4));
            const quint16 numColorRecords = qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + off + 6));
            const quint32 firstRel = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + off + 8));
            const int firstOff = int(off + firstRel);

            if (numPaletteEntries >= 16 && numColorRecords >= 16 && firstOff + 16 * 4 <= data.size()) {
                if (tajweedEnabled) {
                    if (themeMode == 2 && numPalettes >= 2 && numColorRecords >= 32 && firstOff + 32 * 4 <= data.size()) {
                        for (int c = 0; c < 16; ++c) {
                            const int src = firstOff + (16 + c) * 4;
                            const int dst = firstOff + c * 4;
                            data[dst + 0] = data[src + 0];
                            data[dst + 1] = data[src + 1];
                            data[dst + 2] = data[src + 2];
                            data[dst + 3] = data[src + 3];
                        }
                    }
                    setCpalEntry(data, firstOff, 0, ink);
                    setCpalEntry(data, firstOff, 14, QColor(0, 0, 0, 0));
                    setCpalEntry(data, firstOff, 10, rosetteStroke);
                    setCpalEntry(data, firstOff, 11, rosetteStroke);
                    setCpalEntry(data, firstOff, 12, rosetteHalo);
                    setCpalEntry(data, firstOff, 13, rosetteDigit);
                } else {
                    for (int c = 0; c < 16; ++c) {
                        if (c == 10 || c == 11)
                            setCpalEntry(data, firstOff, c, rosetteStroke);
                        else if (c == 12)
                            setCpalEntry(data, firstOff, c, rosetteHalo);
                        else if (c == 13)
                            setCpalEntry(data, firstOff, c, rosetteDigit);
                        else if (c == 14)
                            setCpalEntry(data, firstOff, c, QColor(0, 0, 0, 0));
                        else
                            setCpalEntry(data, firstOff, c, ink);
                    }
                }
            }
        } else if (tag == "name" && int(off + len) <= data.size()) {
            for (int p = int(off); p + 8 <= int(off + len); ++p) {
                if (data[p] == 0 && data[p + 1] == 'Q' && data[p + 2] == 0 && data[p + 3] == 'C'
                    && data[p + 4] == 0 && data[p + 5] == 'F' && data[p + 6] == 0 && data[p + 7] == '4') {
                    data[p + 3] = modeTag;
                } else if (data[p] == 'Q' && data[p + 1] == 'C' && data[p + 2] == 'F' && data[p + 3] == '4') {
                    data[p + 1] = modeTag;
                }
            }
        }
    }

    return data;
}

// Registers raw TTF bytes strictly on the GUI thread.
// BookCurlItem preloads every page's QCF font on the GUI thread before dispatching async workers,
// so worker threads always hit the in-memory hash without ever touching QFontDatabase or blocking.
QString registerFontOnGuiThread(const QByteArray &ttfData) {
    QCoreApplication *app = QCoreApplication::instance();
    if (!app || QCoreApplication::closingDown() || QThread::currentThread() != app->thread())
        return {};

    const int id = QFontDatabase::addApplicationFontFromData(ttfData);
    if (id < 0)
        return {};
    return QFontDatabase::applicationFontFamilies(id).value(0);
}

} // namespace

struct QcfFontManager::Impl {
    QMutex mutex;
    QString packPath;
    QVector<PackEntry> entries;
    QHash<quint32, QString> loadedFamilies;

    bool ensureIndexedLocked() {
        if (!entries.isEmpty())
            return true;
        packPath = findPackFile();
        if (packPath.isEmpty())
            return false;
        QFile f(packPath);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        const QByteArray hdr = f.read(8);
        if (hdr.size() != 8 || hdr.left(4) != "QCF4")
            return false;
        const quint32 count = qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(hdr.constData() + 4));
        if (count != 604)
            return false;
        const QByteArray idxBytes = f.read(qint64(count) * 12);
        if (idxBytes.size() != int(count) * 12)
            return false;
        entries.resize(int(count));
        for (int i = 0; i < int(count); ++i) {
            const uchar *ptr = reinterpret_cast<const uchar *>(idxBytes.constData() + i * 12);
            entries[i].offset = qFromLittleEndian<quint32>(ptr + 0);
            entries[i].compSize = qFromLittleEndian<quint32>(ptr + 4);
            entries[i].rawSize = qFromLittleEndian<quint32>(ptr + 8);
        }
        return true;
    }
};

QcfFontManager &QcfFontManager::instance() {
    static QcfFontManager inst;
    return inst;
}

QcfFontManager::QcfFontManager()
    : d(new Impl) {}

QcfFontManager::~QcfFontManager() {
    // Do NOT touch QFontDatabase during static process teardown (QGuiApplication is already gone).
    delete d;
    d = nullptr;
}

bool QcfFontManager::isAvailable() const {
    QMutexLocker lock(&d->mutex);
    return d->ensureIndexedLocked();
}

QString QcfFontManager::fontFamilyForPage(int pageNum, int themeMode, bool tajweedEnabled, const QColor &ink) {
    if (pageNum < 1 || pageNum > 604 || QCoreApplication::closingDown())
        return {};
    themeMode = qBound(0, themeMode, 2);
    const quint32 key = (quint32(pageNum) << 3) | (quint32(themeMode) << 1) | (tajweedEnabled ? 1u : 0u);

    QString packPath;
    PackEntry entry;
    {
        QMutexLocker lock(&d->mutex);
        auto it = d->loadedFamilies.constFind(key);
        if (it != d->loadedFamilies.constEnd())
            return *it;
        if (!d->ensureIndexedLocked())
            return {};
        packPath = d->packPath;
        entry = d->entries[pageNum - 1];
    }

    // Pure CPU/IO decompression & CPAL patching outside any lock!
    QFile f(packPath);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(entry.offset))
        return {};
    const QByteArray comp = f.read(entry.compSize);
    if (comp.size() != int(entry.compSize))
        return {};

    QByteArray raw(int(entry.rawSize), Qt::Uninitialized);
    const size_t dec = ZSTD_decompress(raw.data(), size_t(raw.size()), comp.constData(), size_t(comp.size()));
    if (ZSTD_isError(dec) || dec != size_t(entry.rawSize))
        return {};

    const QByteArray patched = patchQcfV4Ttf(raw, themeMode, tajweedEnabled, ink);

    // Register strictly on the GUI thread (never while holding d->mutex to prevent deadlock!).
    const QString family = registerFontOnGuiThread(patched);
    if (family.isEmpty())
        return {};

    {
        QMutexLocker lock(&d->mutex);
        d->loadedFamilies.insert(key, family);
    }
    return family;
}
