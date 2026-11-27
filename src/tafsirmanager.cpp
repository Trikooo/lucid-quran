#include "tafsirmanager.h"

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>

#include "backend.h"
#include "mushafrenderer.h"

namespace {

constexpr int kRequestTimeoutMs = 15000;

QNetworkRequest makeOfficialRequest(const QUrl &url) {
    QNetworkRequest req(url);
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "QuranDesktopMushaf/1.0");
    return req;
}

} // namespace

TafsirManager::TafsirManager(Backend *backend, const QString &cacheRootDir, QObject *parent)
    : QObject(parent),
      m_backend(backend) {
    const QString baseDir = !cacheRootDir.isEmpty()
        ? cacheRootDir
        : (m_backend ? m_backend->stateDirectory() : QString());
    if (!baseDir.isEmpty())
        m_cacheDir = baseDir + QStringLiteral("/tafsir");

    // 10 verified official Tafasir (live-verified against api.qurancdn.com v4 and quranenc.com v1).
    m_editions = {
        { QStringLiteral("ar-tafsir-muyassar"), 16, QString(),
          QStringLiteral("الميسر"),
          QStringLiteral("التفسير الميسر"),
          QStringLiteral("مجمع الملك فهد لطباعة المصحف الشريف"),
          QStringLiteral("Quran.com API v4"), true, true },
        { QStringLiteral("arabic_mokhtasar"), 0, QStringLiteral("arabic_mokhtasar"),
          QStringLiteral("المختصر"),
          QStringLiteral("المختصر في تفسير القرآن الكريم"),
          QStringLiteral("مركز تفسير للدراسات القرآنية"),
          QStringLiteral("QuranEnc API v1"), true, true },
        { QStringLiteral("ar-tafseer-al-saddi"), 91, QString(),
          QStringLiteral("السعدي"),
          QStringLiteral("تيسير الكريم الرحمن — السعدي"),
          QStringLiteral("الشيخ عبد الرحمن بن ناصر السعدي"),
          QStringLiteral("Quran.com API v4"), true, true },
        { QStringLiteral("ar-tafsir-ibn-kathir"), 14, QString(),
          QStringLiteral("ابن كثير"),
          QStringLiteral("تفسير القرآن العظيم — ابن كثير"),
          QStringLiteral("الحافظ عماد الدين ابن كثير"),
          QStringLiteral("Quran.com API v4"), true, false },
        { QStringLiteral("ar-tafsir-al-tabari"), 15, QString(),
          QStringLiteral("الطبري"),
          QStringLiteral("جامع البيان — الطبري"),
          QStringLiteral("الإمام محمد بن جرير الطبري"),
          QStringLiteral("Quran.com API v4"), true, false },
        { QStringLiteral("ar-tafseer-al-qurtubi"), 90, QString(),
          QStringLiteral("القرطبي"),
          QStringLiteral("الجامع لأحكام القرآن — القرطبي"),
          QStringLiteral("الإمام شمس الدين القرطبي"),
          QStringLiteral("Quran.com API v4"), true, false },
        { QStringLiteral("ar-tafsir-al-baghawi"), 94, QString(),
          QStringLiteral("البغوي"),
          QStringLiteral("معالم التنزيل — البغوي"),
          QStringLiteral("الإمام محيي السنة البغوي"),
          QStringLiteral("Quran.com API v4"), true, true },
        { QStringLiteral("ar-tafsir-al-wasit"), 93, QString(),
          QStringLiteral("الوسيط"),
          QStringLiteral("التفسير الوسيط للقرآن الكريم"),
          QStringLiteral("الشيخ محمد سيد طنطاوي"),
          QStringLiteral("Quran.com API v4"), true, false },
        { QStringLiteral("en-tafisr-ibn-kathir"), 169, QString(),
          QStringLiteral("Ibn Kathir (EN)"),
          QStringLiteral("Tafsir Ibn Kathir (Abridged)"),
          QStringLiteral("Hafiz Ibn Kathir"),
          QStringLiteral("Quran.com API v4"), false, false },
        { QStringLiteral("en-tafsir-maarif-ul-quran"), 168, QString(),
          QStringLiteral("Ma'arif (EN)"),
          QStringLiteral("Ma'arif al-Qur'an"),
          QStringLiteral("Mufti Muhammad Shafi"),
          QStringLiteral("Quran.com API v4"), false, false },
    };

    m_activeSlug = m_editions.first().slug;
    if (m_backend) {
        if (editionForSlug(m_backend->savedTafsirSlug()))
            m_activeSlug = m_backend->savedTafsirSlug();
        m_fontSize = m_backend->savedTafsirFontSize();
    }

    refreshCacheStats();
}

TafsirManager::~TafsirManager() {
    abortActiveReply();
}

QVariantList TafsirManager::editions() const {
    QVariantList list;
    list.reserve(m_editions.size());
    for (int i = 0; i < m_editions.size(); ++i) {
        const Edition &e = m_editions[i];
        QVariantMap m;
        m.insert("index", i);
        m.insert("slug", e.slug);
        m.insert("shortName", e.shortName);
        m.insert("fullName", e.fullName);
        m.insert("author", e.author);
        m.insert("sourceLabel", e.sourceLabel);
        m.insert("rtl", e.rtl);
        list.append(m);
    }
    return list;
}

QVariantMap TafsirManager::activeEdition() const {
    const Edition *e = editionForSlug(m_activeSlug);
    if (!e)
        e = &m_editions.first();
    QVariantMap m;
    m.insert("slug", e->slug);
    m.insert("shortName", e->shortName);
    m.insert("fullName", e->fullName);
    m.insert("author", e->author);
    m.insert("sourceLabel", e->sourceLabel);
    m.insert("rtl", e->rtl);
    return m;
}

const TafsirManager::Edition *TafsirManager::editionForSlug(const QString &slug) const {
    for (const Edition &e : m_editions) {
        if (e.slug == slug)
            return &e;
    }
    return nullptr;
}

bool TafsirManager::parseVerseKey(const QString &key, int &surah, int &ayah) {
    const int colon = key.indexOf(QLatin1Char(':'));
    if (colon <= 0)
        return false;
    bool ok1 = false, ok2 = false;
    surah = key.left(colon).toInt(&ok1);
    ayah = key.mid(colon + 1).toInt(&ok2);
    return ok1 && ok2 && surah >= 1 && surah <= 114 && ayah >= 1;
}

QString TafsirManager::chapterCachePath(const QString &slug, int surah) const {
    return QStringLiteral("%1/%2/s%3.json")
        .arg(m_cacheDir, slug)
        .arg(surah, 3, 10, QLatin1Char('0'));
}

QString TafsirManager::ayahCachePath(const QString &slug, const QString &verseKey) const {
    int s = 0, a = 0;
    parseVerseKey(verseKey, s, a);
    return QStringLiteral("%1/%2/%3_%4.json")
        .arg(m_cacheDir, slug)
        .arg(s, 3, 10, QLatin1Char('0'))
        .arg(a, 3, 10, QLatin1Char('0'));
}

bool TafsirManager::isCachedForVerse(const QString &slug, const QString &verseKey) const {
    if (m_cacheDir.isEmpty())
        return false;
    const Edition *ed = editionForSlug(slug);
    int s = 0, a = 0;
    if (!ed || !parseVerseKey(verseKey, s, a))
        return false;
    if (ed->perChapter && QFile::exists(chapterCachePath(slug, s)))
        return true;
    return QFile::exists(ayahCachePath(slug, verseKey));
}

bool TafsirManager::readChapterCache(const Edition &ed, int surah, const QString &verseKey, CachedEntry &out) const {
    if (m_cacheDir.isEmpty())
        return false;
    QFile f(chapterCachePath(ed.slug, surah));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject entries = root.value("entries").toObject();
    if (!entries.contains(verseKey))
        return false;
    const QJsonObject item = entries.value(verseKey).toObject();
    out.html = item.value("html").toString();
    out.rangeLabel = item.value("range").toString();
    return !out.html.isEmpty();
}

bool TafsirManager::readAyahCache(const Edition &ed, const QString &verseKey, CachedEntry &out) const {
    if (m_cacheDir.isEmpty())
        return false;
    QFile f(ayahCachePath(ed.slug, verseKey));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject item = QJsonDocument::fromJson(f.readAll()).object();
    out.html = item.value("html").toString();
    out.rangeLabel = item.value("range").toString();
    return !out.html.isEmpty();
}

void TafsirManager::saveChapterCache(const QString &slug, int surah, const QHash<QString, CachedEntry> &entries) {
    if (m_cacheDir.isEmpty() || entries.isEmpty())
        return;
    const QString path = chapterCachePath(slug, surah);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject mapObj;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
        QJsonObject e;
        e.insert("html", it.value().html);
        if (!it.value().rangeLabel.isEmpty())
            e.insert("range", it.value().rangeLabel);
        mapObj.insert(it.key(), e);
    }
    QJsonObject root;
    root.insert("slug", slug);
    root.insert("surah", surah);
    root.insert("entries", mapObj);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        if (f.commit())
            refreshCacheStats();
    }
}

void TafsirManager::saveAyahCache(const QString &slug, const QString &verseKey, const CachedEntry &entry) {
    if (m_cacheDir.isEmpty() || entry.html.isEmpty())
        return;
    const QString path = ayahCachePath(slug, verseKey);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject obj;
    obj.insert("html", entry.html);
    if (!entry.rangeLabel.isEmpty())
        obj.insert("range", entry.rangeLabel);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        if (f.commit())
            refreshCacheStats();
    }
}

void TafsirManager::abortActiveReply() {
    if (m_activeReply) {
        QNetworkReply *r = m_activeReply;
        m_activeReply = nullptr;
        r->abort();
        r->deleteLater();
    }
}

void TafsirManager::selectEdition(const QString &slug) {
    if (!editionForSlug(slug) || slug == m_activeSlug)
        return;
    m_activeSlug = slug;
    if (m_backend)
        m_backend->saveTafsirPrefs(m_activeSlug, m_fontSize);
    emit editionChanged();
    if (!m_activeVerseKey.isEmpty())
        loadForVerse(m_activeVerseKey);
}

void TafsirManager::selectEditionByIndex(int index) {
    if (index < 0 || index >= m_editions.size())
        return;
    selectEdition(m_editions[index].slug);
}

void TafsirManager::cycleEdition(int delta) {
    if (m_editions.isEmpty())
        return;
    int cur = 0;
    for (int i = 0; i < m_editions.size(); ++i) {
        if (m_editions[i].slug == m_activeSlug) {
            cur = i;
            break;
        }
    }
    const int n = m_editions.size();
    const int next = ((cur + delta) % n + n) % n;
    selectEdition(m_editions[next].slug);
}

void TafsirManager::setFontSize(int px) {
    const int clamped = qBound(14, px, 26);
    if (clamped == m_fontSize)
        return;
    m_fontSize = clamped;
    if (m_backend)
        m_backend->saveTafsirPrefs(m_activeSlug, m_fontSize);
    emit prefsChanged();
}

void TafsirManager::adjustFontSize(int delta) {
    setFontSize(m_fontSize + delta);
}

void TafsirManager::retry() {
    if (!m_activeVerseKey.isEmpty())
        loadForVerse(m_activeVerseKey);
}

void TafsirManager::loadForVerse(const QString &verseKey) {
    int surah = 0, ayah = 0;
    if (!parseVerseKey(verseKey, surah, ayah))
        return;

    const Edition *ed = editionForSlug(m_activeSlug);
    if (!ed)
        ed = &m_editions.first();

    abortActiveReply();
    m_activeVerseKey = verseKey;
    m_error.clear();

    // 1. Instant local cache hit!
    CachedEntry cached;
    if ((ed->perChapter && readChapterCache(*ed, surah, verseKey, cached))
        || readAyahCache(*ed, verseKey, cached)) {
        m_rawHtml = cached.html;
        m_verseRangeLabel = cached.rangeLabel;
        m_loading = false;
        emit contentChanged();
        if (!ed->perChapter)
            scheduleLookahead(*ed, verseKey);
        return;
    }

    // 2. Cache miss -> on-demand download from official source.
    m_rawHtml.clear();
    m_verseRangeLabel.clear();
    m_loading = true;
    emit contentChanged();

    if (ed->perChapter)
        fetchChapter(*ed, surah, verseKey);
    else
        fetchAyah(*ed, verseKey, false);
}

void TafsirManager::fetchChapter(const Edition &ed, int surah, const QString &targetVerseKey) {
    QUrl url;
    if (!ed.quranEncKey.isEmpty()) {
        url = QUrl(QStringLiteral("https://quranenc.com/api/v1/translation/sura/%1/%2")
                       .arg(ed.quranEncKey).arg(surah));
    } else {
        url = QUrl(QStringLiteral("https://api.qurancdn.com/api/v4/tafsirs/%1/by_chapter/%2?per_page=300")
                       .arg(ed.quranComId).arg(surah));
    }

    const QString slug = ed.slug;
    const bool isQuranEnc = !ed.quranEncKey.isEmpty();
    QNetworkReply *reply = m_nam.get(makeOfficialRequest(url));
    m_activeReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, slug, surah, targetVerseKey, isQuranEnc]() {
        const bool isCurrent = (m_activeReply == reply);
        if (isCurrent)
            m_activeReply = nullptr;
        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray body = (netErr == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (!isCurrent || m_activeSlug != slug || m_activeVerseKey != targetVerseKey)
            return;

        if (netErr != QNetworkReply::NoError) {
            m_loading = false;
            m_error = tr("Could not download Tafsir. Check your internet connection and try again.");
            emit contentChanged();
            return;
        }

        const QJsonObject root = QJsonDocument::fromJson(body).object();
        QHash<QString, CachedEntry> parsed;

        if (isQuranEnc) {
            const QJsonArray arr = root.value("result").toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                const QString k = QStringLiteral("%1:%2").arg(o.value("sura").toString(), o.value("aya").toString());
                const QString text = o.value("translation").toString().trimmed();
                if (!text.isEmpty())
                    parsed.insert(k, { QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped()), QString() });
            }
        } else {
            const QJsonArray arr = root.value("tafsirs").toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                const QString k = o.value("verse_key").toString();
                const QString text = o.value("text").toString().trimmed();
                if (!k.isEmpty() && !text.isEmpty())
                    parsed.insert(k, { text, QString() });
            }
        }

        if (!parsed.isEmpty())
            saveChapterCache(slug, surah, parsed);

        if (parsed.contains(targetVerseKey)) {
            const CachedEntry &e = parsed[targetVerseKey];
            m_rawHtml = e.html;
            m_verseRangeLabel = e.rangeLabel;
            m_loading = false;
            m_error.clear();
            emit contentChanged();
            return;
        }

        // Some scholars (e.g. Al-Sa'di) group several verses under one entry; fall back cleanly to by_ayah!
        if (const Edition *edPtr = editionForSlug(slug)) {
            if (edPtr->quranComId > 0) {
                fetchAyah(*edPtr, targetVerseKey, false);
                return;
            }
        }

        m_loading = false;
        m_error = tr("No Tafsir entry found for this verse in this edition.");
        emit contentChanged();
    });
}

void TafsirManager::fetchAyah(const Edition &ed, const QString &verseKey, bool isPrefetch) {
    if (ed.quranComId <= 0)
        return;

    const QString prefetchKey = ed.slug + QLatin1Char('|') + verseKey;
    if (isPrefetch) {
        if (isCachedForVerse(ed.slug, verseKey) || m_inFlightPrefetch.contains(prefetchKey))
            return;
        m_inFlightPrefetch.insert(prefetchKey);
    }

    const QUrl url(QStringLiteral("https://api.qurancdn.com/api/v4/tafsirs/%1/by_ayah/%2")
                       .arg(ed.quranComId).arg(verseKey));
    const QString slug = ed.slug;
    const bool rtl = ed.rtl;

    QNetworkReply *reply = m_nam.get(makeOfficialRequest(url));
    if (!isPrefetch)
        m_activeReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, slug, rtl, verseKey, isPrefetch, prefetchKey]() {
        if (isPrefetch)
            m_inFlightPrefetch.remove(prefetchKey);
        const bool isCurrent = (!isPrefetch && m_activeReply == reply);
        if (isCurrent)
            m_activeReply = nullptr;

        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray body = (netErr == QNetworkReply::NoError) ? reply->readAll() : QByteArray();
        reply->deleteLater();

        if (netErr != QNetworkReply::NoError) {
            if (isCurrent && m_activeSlug == slug && m_activeVerseKey == verseKey) {
                m_loading = false;
                m_error = tr("Could not download Tafsir. Check your internet connection and try again.");
                emit contentChanged();
            }
            return;
        }

        const QJsonObject root = QJsonDocument::fromJson(body).object();
        const QJsonObject tafsir = root.value("tafsir").toObject();
        const QString html = tafsir.value("text").toString().trimmed();
        const QJsonObject versesObj = tafsir.value("verses").toObject();
        const QStringList coveredKeys = versesObj.keys();
        const QString rangeLabel = makeRangeLabel(coveredKeys, rtl);

        if (!html.isEmpty()) {
            const CachedEntry entry{ html, rangeLabel };
            if (coveredKeys.isEmpty()) {
                saveAyahCache(slug, verseKey, entry);
            } else {
                // Save for every verse covered by a grouped commentary so stepping through them is instant!
                for (const QString &ck : coveredKeys)
                    saveAyahCache(slug, ck, entry);
            }
        }

        if (isCurrent && m_activeSlug == slug && m_activeVerseKey == verseKey) {
            m_loading = false;
            if (html.isEmpty()) {
                m_error = tr("No Tafsir entry found for this verse in this edition.");
            } else {
                m_rawHtml = html;
                m_verseRangeLabel = rangeLabel;
                m_error.clear();
                if (const Edition *edPtr = editionForSlug(slug))
                    scheduleLookahead(*edPtr, verseKey);
            }
            emit contentChanged();
        }
    });
}

void TafsirManager::scheduleLookahead(const Edition &ed, const QString &verseKey) {
    if (!m_backend || ed.perChapter)
        return;
    const QString next1 = m_backend->nextVerseKey(verseKey);
    if (!next1.isEmpty()) {
        fetchAyah(ed, next1, true);
        const QString next2 = m_backend->nextVerseKey(next1);
        if (!next2.isEmpty())
            fetchAyah(ed, next2, true);
    }
}

QString TafsirManager::makeRangeLabel(const QStringList &verseKeys, bool rtl) {
    if (verseKeys.size() <= 1)
        return {};
    int minAyah = 999999, maxAyah = 0, surah = 0;
    for (const QString &k : verseKeys) {
        int s = 0, a = 0;
        if (parseVerseKey(k, s, a)) {
            surah = s;
            minAyah = qMin(minAyah, a);
            maxAyah = qMax(maxAyah, a);
        }
    }
    if (surah <= 0 || minAyah >= maxAyah)
        return {};
    if (rtl) {
        return QStringLiteral("يشمل تفسير الآيات %1–%2")
            .arg(MushafRenderer::arabicDigits(minAyah), MushafRenderer::arabicDigits(maxAyah));
    }
    return QStringLiteral("Covers verses %1:%2–%3").arg(surah).arg(minAyah).arg(maxAyah);
}

QString TafsirManager::formattedHtml(bool isDark, int paperMode) const {
    if (m_rawHtml.isEmpty())
        return {};

    const Edition *ed = editionForSlug(m_activeSlug);
    const bool rtl = !ed || ed->rtl;
    const bool isSepia = !isDark && (paperMode == 2);

    // Harmonized scholarly color tokens matched to Cream / Sepia / Night palettes.
    const QString textCol    = isDark ? "#eae4d7" : (isSepia ? "#231a10" : "#1f1912");
    const QString quranCol   = isDark ? "#e2bc6b" : (isSepia ? "#7c4f14" : "#865917");
    const QString hadithCol  = isDark ? "#df9696" : (isSepia ? "#7c2d26" : "#872d27");
    const QString narrCol    = isDark ? "#91b8ce" : (isSepia ? "#365669" : "#2e556b");
    const QString refCol     = isDark ? "#969cad" : (isSepia ? "#756146" : "#736550");
    const QString headCol    = isDark ? "#e6c67c" : (isSepia ? "#704714" : "#784f15");

    QString body = m_rawHtml;

    // Normalize Quran.com v4 semantic classes into inline styles Qt RichText renders crisply.
    body.replace(QRegularExpression(QStringLiteral("<span\\s+class=\"[^\"]*(?:qpc-hafs|green)[^\"]*\"[^>]*>")),
                 QStringLiteral("<span style=\"color:%1; font-weight:600;\">").arg(quranCol));
    body.replace(QRegularExpression(QStringLiteral("<span\\s+class=\"[^\"]*red[^\"]*\"[^>]*>")),
                 QStringLiteral("<span style=\"color:%1;\">").arg(hadithCol));
    body.replace(QRegularExpression(QStringLiteral("<span\\s+class=\"[^\"]*blue[^\"]*\"[^>]*>")),
                 QStringLiteral("<span style=\"color:%1; font-weight:600;\">").arg(narrCol));
    body.replace(QRegularExpression(QStringLiteral("<span\\s+class=\"[^\"]*(?:brown|reference)[^\"]*\"[^>]*>")),
                 QStringLiteral("<span style=\"color:%1; font-size:%2px;\">").arg(refCol).arg(qMax(12, m_fontSize - 3)));

    // Wrap plain text (no <p> tags, e.g. Al-Muyassar) cleanly in <p>.
    if (!body.contains(QStringLiteral("<p"), Qt::CaseInsensitive))
        body = QStringLiteral("<p>%1</p>").arg(body);

    // Qt QTextDocument requires explicit align/dir on each <p> tag for flush-right Arabic RTL paragraphs.
    if (rtl) {
        body.replace(QRegularExpression(QStringLiteral("<p(\\s|>)"), QRegularExpression::CaseInsensitiveOption),
                     QStringLiteral("<p align=\"right\" dir=\"rtl\"\\1"));
    }

    const QString dir = rtl ? QStringLiteral("rtl") : QStringLiteral("ltr");
    const QString align = rtl ? QStringLiteral("right") : QStringLiteral("left");
    const QString fontFam = rtl ? QStringLiteral("'Amiri', serif") : QStringLiteral("sans-serif");
    const int linePct = rtl ? 185 : 165;

    return QStringLiteral(
        "<html><head><style>"
        "body { color:%1; font-family:%2; font-size:%3px; line-height:%4%; direction:%5; text-align:%6; }"
        "p { margin-top:0px; margin-bottom:14px; text-align:%6; }"
        "h1, h2, h3, h4 { color:%7; font-size:%8px; margin-top:14px; margin-bottom:8px; text-align:%6; }"
        "</style></head><body dir=\"%5\"><div dir=\"%5\" align=\"%6\">%9</div></body></html>")
        .arg(textCol, fontFam)
        .arg(m_fontSize)
        .arg(linePct)
        .arg(dir, align, headCol)
        .arg(m_fontSize + 2)
        .arg(body);
}

QString TafsirManager::stripHtmlToPlain(const QString &html) {
    QString s = html;
    s.replace(QRegularExpression(QStringLiteral("</p\\s*>")), QStringLiteral("\n\n"));
    s.replace(QRegularExpression(QStringLiteral("<br\\s*/?>")), QStringLiteral("\n"));
    s.replace(QRegularExpression(QStringLiteral("<[^>]*>")), QString());
    s.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    return s.trimmed();
}

bool TafsirManager::copyCurrent(const QString &verseReference, const QString &verseArabic) const {
    if (m_rawHtml.isEmpty())
        return false;
    const Edition *ed = editionForSlug(m_activeSlug);
    const QString title = ed ? ed->fullName : m_activeSlug;
    QString out;
    if (!verseArabic.isEmpty())
        out += verseArabic + QStringLiteral("\n");
    if (!verseReference.isEmpty())
        out += QStringLiteral("— %1 (%2)\n\n").arg(verseReference, title);
    out += stripHtmlToPlain(m_rawHtml);
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(out);
        return true;
    }
    return false;
}

void TafsirManager::clearCache() {
    if (m_cacheDir.isEmpty())
        return;
    QDir dir(m_cacheDir);
    if (dir.exists())
        dir.removeRecursively();
    refreshCacheStats();
}

void TafsirManager::refreshCacheStats() {
    qint64 total = 0;
    if (!m_cacheDir.isEmpty() && QDir(m_cacheDir).exists()) {
        QDirIterator it(m_cacheDir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
    }
    if (total != m_cacheBytes) {
        m_cacheBytes = total;
        emit cacheChanged();
    }
}

QString TafsirManager::cacheSummary() const {
    return formatSize(m_cacheBytes);
}

QString TafsirManager::formatSize(qint64 bytes) {
    if (bytes <= 0)
        return QStringLiteral("0 KB");
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(qMax<qint64>(1, bytes / 1024));
    return QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
}
