#include "backend.h"
#include "qcffontmanager.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

Backend::Backend(const QString &dataPath, const QString &stateDirectory, QObject *parent)
    : QObject(parent),
      m_dataPath(dataPath),
      m_stateDirectory(stateDirectory.isEmpty()
                           ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                           : stateDirectory) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(300);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);
    load();
    loadState();
    m_jumpHistory.append(m_page);
    m_jumpCursor = 0;
}

Backend::~Backend() {
    if (m_saveTimer.isActive()) {
        m_saveTimer.stop();
        saveNow();
    }
}

void Backend::load() {
    QFile file(m_dataPath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = tr("The bundled Quran data could not be opened.");
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        m_error = tr("The bundled Quran data is not valid JSON.");
        return;
    }

    const QJsonObject root = document.object();
    m_pages.resize(604);
    for (const QJsonValue &value : root.value("pages").toArray()) {
        const QJsonObject object = value.toObject();
        Page page;
        page.number = object.value("number").toInt();
        page.juz = object.value("juz").toInt(1);
        page.surah = object.value("surah").toInt();
        if (page.number < 1 || page.number > 604)
            continue;
        for (const QJsonValue &lineValue : object.value("lines").toArray()) {
            const QJsonObject lineObject = lineValue.toObject();
            Line line;
            line.kind = lineObject.value("kind").toString();
            line.text = lineObject.value("text").toString();
            line.surah = lineObject.value("surah").toInt();
            for (const QJsonValue &wordValue : lineObject.value("words").toArray()) {
                const QJsonObject wordObject = wordValue.toObject();
                Word word;
                word.text = wordObject.value("text").toString();
                word.glyph = wordObject.value("g").toString();
                word.key = wordObject.value("key").toString();
                word.end = wordObject.value("end").toBool();
                line.words.append(word);
            }
            page.lines.append(line);
        }
        m_pages[page.number - 1] = page;
    }

    for (const QJsonValue &value : root.value("surahs").toArray()) {
        const QJsonObject object = value.toObject();
        Surah surah;
        surah.number = object.value("number").toInt();
        surah.name = object.value("name").toString();
        surah.arabic = object.value("arabic").toString();
        surah.meaning = object.value("meaning").toString();
        surah.revelation = object.value("revelation").toString();
        surah.ayahs = object.value("ayahs").toInt();
        surah.page = object.value("page").toInt(1);
        m_surahs.append(surah);
    }

    m_juzStartPages.fill(0, 31);
    m_verses.reserve(6236);
    for (const QJsonValue &value : root.value("verses").toArray()) {
        const QJsonObject object = value.toObject();
        Verse verse;
        verse.key = object.value("key").toString();
        verse.text = object.value("t").toString();
        verse.surah = object.value("s").toInt();
        verse.ayah = object.value("a").toInt();
        verse.page = object.value("p").toInt(1);
        verse.juz = object.value("j").toInt(1);
        if (verse.juz >= 1 && verse.juz <= 30 && m_juzStartPages[verse.juz] == 0)
            m_juzStartPages[verse.juz] = verse.page;
        m_verseIndex.insert(verse.key, m_verses.size());
        m_verses.append(verse);
    }

    // Build standalone Kite-style dual-orthography (Uthmani + Imla'i) fuzzy search index.
    QVector<QuranSearchEngine::SurahInput> sInputs;
    sInputs.reserve(m_surahs.size());
    for (int i = 0; i < m_surahs.size(); ++i) {
        const Surah &s = m_surahs[i];
        sInputs.append({i, s.number, s.name, s.arabic, s.meaning});
    }
    m_searchEngine.indexSurahs(sInputs);

    QVector<QuranSearchEngine::VerseInput> vInputs;
    vInputs.reserve(m_verses.size());
    for (int i = 0; i < m_verses.size(); ++i) {
        const Verse &v = m_verses[i];
        vInputs.append({i, v.surah, v.ayah, v.page, v.juz, v.text});
    }
    m_searchEngine.indexVerses(vInputs);

    if (m_pages.size() != 604 || m_surahs.size() != 114 || m_verses.size() != 6236) {
        m_error = tr("The bundled Quran data is incomplete (%1 pages, %2 surahs, %3 verses).")
                      .arg(m_pages.size()).arg(m_surahs.size()).arg(m_verses.size());
    }
}

void Backend::loadState() {
    if (!QDir().mkpath(m_stateDirectory))
        return;

    QFile file(m_stateDirectory + "/state.json");
    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    const int page = object.value("page").toInt(1);
    if (page >= 1 && page <= m_pages.size())
        m_page = page;
    m_singlePage = object.value("singlePage").toBool(false);
    m_tajweed = object.value("tajweed").toBool(false);
    m_tajweedLegendPreferred = object.value("tajweedLegendPreferred").toBool(true);
    m_tajweedLegend = m_tajweed ? object.value("tajweedLegend").toBool(m_tajweedLegendPreferred) : false;
    if (object.contains("paperTextureIntensity")) {
        m_lighting.paperGrain = float(qBound(0.0, object.value("paperTextureIntensity").toDouble(0.40), 1.0));
    } else {
        m_lighting.paperGrain = object.value("paperTexture").toBool(true) ? 0.40f : 0.0f;
    }
    m_lighting.direction = qBound(-1, object.value("lightDirection").toInt(0), 4);
    if (object.contains("lightAzimuth") || object.contains("lightElevation")) {
        float az = float(object.value("lightAzimuth").toDouble(216.0));
        az = std::fmod(az, 360.0f);
        if (az < 0.0f) az += 360.0f;
        m_lighting.azimuthDeg = az;
        m_lighting.elevationDeg = float(qBound(12.0, object.value("lightElevation").toDouble(32.5), 85.0));
    } else if (m_lighting.direction >= 0) {
        BookLighting::presetAngles(m_lighting.direction, m_lighting.azimuthDeg, m_lighting.elevationDeg);
    }
    m_lighting.temperatureK    = float(qBound(2500.0, object.value("lightTemperature").toDouble(4900.0), 9000.0));
    m_lighting.directIntensity = float(qBound(0.40, object.value("directIntensity").toDouble(1.00), 1.60));
    m_lighting.ambientFill     = float(qBound(0.15, object.value("ambientFill").toDouble(0.54), 0.85));
    m_lighting.shadowSoftness  = float(qBound(0.00, object.value("shadowSoftness").toDouble(1.00), 1.00));
    m_lighting.shadowWarmth    = float(qBound(0.00, object.value("shadowWarmth").toDouble(1.00), 1.60));
    m_lighting.spineDepth      = float(qBound(0.00, object.value("spineDepth").toDouble(1.50), 1.80));
    m_lighting.creaseDarkness  = float(qBound(0.00, object.value("creaseDarkness").toDouble(0.26), 1.00));
    m_lighting.interPageBounce = float(qBound(0.00, object.value("interPageBounce").toDouble(0.95), 1.60));
    m_lighting.chiaroscuro     = object.value("chiaroscuro").toBool(false);
    m_lighting.beamContrast    = float(qBound(0.00, object.value("beamContrast").toDouble(0.70), 1.00));
    m_lighting.beamWidth       = float(qBound(0.08, object.value("beamWidth").toDouble(0.23), 0.65));
    m_lighting.beamSoftness    = float(qBound(0.01, object.value("beamSoftness").toDouble(0.01), 0.32));
    m_lighting.beamOffset      = float(qBound(-0.55, object.value("beamOffset").toDouble(0.00), 0.55));
    m_lighting.paperSheen      = float(qBound(0.00, object.value("paperSheen").toDouble(1.00), 2.00));
    m_savedPaperMode = qBound(0, object.value("paperMode").toInt(0), 2);
    const QString savedTafsir = object.value("tafsirSlug").toString();
    if (!savedTafsir.isEmpty())
        m_savedTafsirSlug = savedTafsir;
    m_savedTafsirFontSize = qBound(14, object.value("tafsirFontSize").toInt(18), 26);
    m_savedAudioMode = qBound(0, object.value("audioMode").toInt(0), 2);
    m_savedShortcuts = object.value("shortcuts").toObject().toVariantMap();
    m_savedLanguage = object.value("language").toString().trimmed();

    for (const QJsonValue &value : object.value("bookmarks").toArray()) {
        const QString key = value.toString();
        if (m_verseIndex.contains(key) && !m_bookmarkSet.contains(key)) {
            m_bookmarkKeys.append(key);
            m_bookmarkSet.insert(key);
        }
    }
    std::sort(m_bookmarkKeys.begin(), m_bookmarkKeys.end(), [this](const QString &a, const QString &b) {
        return m_verseIndex.value(a) < m_verseIndex.value(b);
    });

    for (const QJsonValue &value : object.value("pageBookmarks").toArray()) {
        const int p = value.toInt();
        if (p >= 1 && p <= m_pages.size() && !m_bookmarkedPageSet.contains(p)) {
            m_bookmarkedPages.append(p);
            m_bookmarkedPageSet.insert(p);
        }
    }
    std::sort(m_bookmarkedPages.begin(), m_bookmarkedPages.end());
}

void Backend::saveNow() {
    if (m_stateDirectory.isEmpty())
        return;
    QDir().mkpath(m_stateDirectory);
    QSaveFile file(m_stateDirectory + "/state.json");
    if (!file.open(QIODevice::WriteOnly))
        return;

    QJsonObject object;
    object.insert("page", m_page);
    object.insert("singlePage", m_singlePage);
    object.insert("tajweed", m_tajweed);
    object.insert("tajweedLegend", m_tajweedLegend);
    object.insert("tajweedLegendPreferred", m_tajweedLegendPreferred);
    object.insert("paperTexture", paperTexture());
    object.insert("paperTextureIntensity", double(m_lighting.paperGrain));
    object.insert("lightDirection", m_lighting.direction);
    object.insert("lightAzimuth", double(m_lighting.azimuthDeg));
    object.insert("lightElevation", double(m_lighting.elevationDeg));
    object.insert("lightTemperature", double(m_lighting.temperatureK));
    object.insert("directIntensity", double(m_lighting.directIntensity));
    object.insert("ambientFill", double(m_lighting.ambientFill));
    object.insert("shadowSoftness", double(m_lighting.shadowSoftness));
    object.insert("shadowWarmth", double(m_lighting.shadowWarmth));
    object.insert("spineDepth", double(m_lighting.spineDepth));
    object.insert("creaseDarkness", double(m_lighting.creaseDarkness));
    object.insert("interPageBounce", double(m_lighting.interPageBounce));
    object.insert("chiaroscuro", m_lighting.chiaroscuro);
    object.insert("beamContrast", double(m_lighting.beamContrast));
    object.insert("beamWidth", double(m_lighting.beamWidth));
    object.insert("beamSoftness", double(m_lighting.beamSoftness));
    object.insert("beamOffset", double(m_lighting.beamOffset));
    object.insert("paperSheen", double(m_lighting.paperSheen));
    object.insert("paperMode", m_savedPaperMode);
    object.insert("tafsirSlug", m_savedTafsirSlug);
    object.insert("tafsirFontSize", m_savedTafsirFontSize);
    object.insert("audioMode", m_savedAudioMode);
    if (!m_savedShortcuts.isEmpty())
        object.insert("shortcuts", QJsonObject::fromVariantMap(m_savedShortcuts));
    if (!m_savedLanguage.isEmpty())
        object.insert("language", m_savedLanguage);

    QJsonArray bookmarks;
    for (const QString &key : m_bookmarkKeys)
        bookmarks.append(key);
    object.insert("bookmarks", bookmarks);

    QJsonArray pageBookmarks;
    for (const int p : m_bookmarkedPages)
        pageBookmarks.append(p);
    object.insert("pageBookmarks", pageBookmarks);

    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    file.commit();
}

void Backend::scheduleSave() {
    m_saveTimer.start();
}

void Backend::savePaperMode(int mode) {
    const int clamped = qBound(0, mode, 2);
    if (clamped == m_savedPaperMode)
        return;
    m_savedPaperMode = clamped;
    scheduleSave();
}

void Backend::saveTafsirPrefs(const QString &slug, int fontSize) {
    const int clamped = qBound(14, fontSize, 26);
    if (slug == m_savedTafsirSlug && clamped == m_savedTafsirFontSize)
        return;
    if (!slug.isEmpty())
        m_savedTafsirSlug = slug;
    m_savedTafsirFontSize = clamped;
    scheduleSave();
}

void Backend::saveAudioMode(int mode) {
    const int clamped = qBound(0, mode, 2);
    if (clamped == m_savedAudioMode)
        return;
    m_savedAudioMode = clamped;
    scheduleSave();
}

void Backend::saveShortcuts(const QVariantMap &shortcuts) {
    if (shortcuts == m_savedShortcuts)
        return;
    m_savedShortcuts = shortcuts;
    scheduleSave();
}

void Backend::saveLanguage(const QString &language) {
    const QString trimmed = language.trimmed();
    if (trimmed == m_savedLanguage)
        return;
    m_savedLanguage = trimmed;
    scheduleSave();
}

void Backend::setSinglePage(bool single) {
    if (single == m_singlePage)
        return;
    m_singlePage = single;
    emit viewModeChanged();
    emit changed();
    scheduleSave();
}

void Backend::setCompactViewport(bool compact) {
    if (compact == m_compactViewport)
        return;
    const bool prevEffective = singlePage();
    m_compactViewport = compact;
    emit viewModeChanged();
    if (singlePage() != prevEffective)
        emit changed();
}

void Backend::toggleViewMode() {
    setSinglePage(!m_singlePage);
}

void Backend::setTajweed(bool enabled) {
    if (enabled == m_tajweed)
        return;
    m_tajweed = enabled;
    // First time enabling Tajweed colors shows the carved legend automatically (default preference = true).
    // Turning Tajweed off always hides the legend; turning it back on restores the user's saved choice!
    const bool wantLegend = m_tajweed ? m_tajweedLegendPreferred : false;
    const bool legendChanged = (wantLegend != m_tajweedLegend);
    m_tajweedLegend = wantLegend;
    emit tajweedChanged();
    if (legendChanged)
        emit tajweedLegendChanged();
    scheduleSave();
}

void Backend::toggleTajweed() {
    setTajweed(!m_tajweed);
}

void Backend::setTajweedLegend(bool enabled) {
    m_tajweedLegendPreferred = enabled;
    if (enabled && !m_tajweed) {
        m_tajweed = true;
        m_tajweedLegend = true;
        emit tajweedChanged();
        emit tajweedLegendChanged();
        scheduleSave();
        return;
    }
    const bool wantLegend = m_tajweed ? enabled : false;
    if (wantLegend != m_tajweedLegend) {
        m_tajweedLegend = wantLegend;
        emit tajweedLegendChanged();
    }
    scheduleSave();
}

void Backend::toggleTajweedLegend() {
    setTajweedLegend(!m_tajweedLegend);
}

void Backend::setPaperTexture(bool enabled) {
    setPaperTextureIntensity(enabled ? 0.40 : 0.0);
}

void Backend::togglePaperTexture() {
    setPaperTexture(!paperTexture());
}

void Backend::setPaperTextureIntensity(double intensity) {
    const float clamped = float(qBound(0.0, intensity, 1.0));
    if (std::fabs(clamped - m_lighting.paperGrain) < 0.004f)
        return;
    m_lighting.paperGrain = clamped;
    emit paperTextureChanged();
    scheduleSave();
}

void Backend::setLightDirection(int direction) {
    const int clamped = qBound(0, direction, 4);
    float az = 0.0f, el = 0.0f;
    BookLighting::presetAngles(clamped, az, el);
    if (clamped == m_lighting.direction
        && std::fabs(m_lighting.azimuthDeg - az) < 0.2f
        && std::fabs(m_lighting.elevationDeg - el) < 0.2f)
        return;
    m_lighting.direction = clamped;
    m_lighting.azimuthDeg = az;
    m_lighting.elevationDeg = el;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setLightAzimuth(double deg) {
    setLightAngles(deg, double(m_lighting.elevationDeg));
}

void Backend::setLightElevation(double deg) {
    setLightAngles(double(m_lighting.azimuthDeg), deg);
}

void Backend::setLightAngles(double azimuthDeg, double elevationDeg) {
    float az = float(std::fmod(azimuthDeg, 360.0));
    if (az < 0.0f) az += 360.0f;
    const float el = float(qBound(12.0, elevationDeg, 85.0));
    if (std::fabs(az - m_lighting.azimuthDeg) < 0.15f && std::fabs(el - m_lighting.elevationDeg) < 0.15f)
        return;
    m_lighting.azimuthDeg = az;
    m_lighting.elevationDeg = el;
    // Match closest cardinal preset if within 4 deg, else mark custom (-1)
    int matched = -1;
    for (int d = 0; d <= 4; ++d) {
        float paz = 0.0f, pel = 0.0f;
        BookLighting::presetAngles(d, paz, pel);
        float daz = std::fabs(az - paz);
        if (daz > 180.0f) daz = 360.0f - daz;
        if (daz < 4.0f && std::fabs(el - pel) < 4.0f) {
            matched = d;
            break;
        }
    }
    m_lighting.direction = matched;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setLightTemperature(double kelvin) {
    const float clamped = float(qBound(2500.0, kelvin, 9000.0));
    if (std::fabs(clamped - m_lighting.temperatureK) < 5.0f)
        return;
    m_lighting.temperatureK = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setDirectIntensity(double v) {
    const float clamped = float(qBound(0.40, v, 1.60));
    if (std::fabs(clamped - m_lighting.directIntensity) < 0.004f)
        return;
    m_lighting.directIntensity = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setAmbientFill(double v) {
    const float clamped = float(qBound(0.15, v, 0.85));
    if (std::fabs(clamped - m_lighting.ambientFill) < 0.004f)
        return;
    m_lighting.ambientFill = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setShadowSoftness(double v) {
    const float clamped = float(qBound(0.0, v, 1.0));
    if (std::fabs(clamped - m_lighting.shadowSoftness) < 0.004f)
        return;
    m_lighting.shadowSoftness = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setShadowWarmth(double v) {
    const float clamped = float(qBound(0.0, v, 1.60));
    if (std::fabs(clamped - m_lighting.shadowWarmth) < 0.005f)
        return;
    m_lighting.shadowWarmth = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setSpineDepth(double v) {
    const float clamped = float(qBound(0.0, v, 1.80));
    if (std::fabs(clamped - m_lighting.spineDepth) < 0.004f)
        return;
    m_lighting.spineDepth = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setCreaseDarkness(double v) {
    const float clamped = float(qBound(0.0, v, 1.0));
    if (std::fabs(clamped - m_lighting.creaseDarkness) < 0.004f)
        return;
    m_lighting.creaseDarkness = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setInterPageBounce(double v) {
    const float clamped = float(qBound(0.0, v, 1.60));
    if (std::fabs(clamped - m_lighting.interPageBounce) < 0.004f)
        return;
    m_lighting.interPageBounce = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setChiaroscuro(bool enabled) {
    if (enabled == m_lighting.chiaroscuro)
        return;
    m_lighting.chiaroscuro = enabled;
    emit lightingChanged();
    scheduleSave();
}

void Backend::toggleChiaroscuro() {
    setChiaroscuro(!m_lighting.chiaroscuro);
}

void Backend::setBeamContrast(double v) {
    const float clamped = float(qBound(0.0, v, 1.0));
    if (std::fabs(clamped - m_lighting.beamContrast) < 0.004f)
        return;
    m_lighting.beamContrast = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setBeamWidth(double v) {
    const float clamped = float(qBound(0.08, v, 0.65));
    if (std::fabs(clamped - m_lighting.beamWidth) < 0.003f)
        return;
    m_lighting.beamWidth = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setBeamSoftness(double v) {
    const float clamped = float(qBound(0.01, v, 0.32));
    if (std::fabs(clamped - m_lighting.beamSoftness) < 0.002f)
        return;
    m_lighting.beamSoftness = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setBeamOffset(double v) {
    const float clamped = float(qBound(-0.55, v, 0.55));
    if (std::fabs(clamped - m_lighting.beamOffset) < 0.004f)
        return;
    m_lighting.beamOffset = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::setPaperSheen(double v) {
    const float clamped = float(qBound(0.0, v, 2.0));
    if (std::fabs(clamped - m_lighting.paperSheen) < 0.005f)
        return;
    m_lighting.paperSheen = clamped;
    emit lightingChanged();
    scheduleSave();
}

void Backend::resetLightingDefaults() {
    m_lighting = BookLighting::Config{};
    emit paperTextureChanged();
    emit lightingChanged();
    scheduleSave();
}

bool Backend::copyLightingPresetJson() const {
    QJsonObject obj;
    obj.insert("lightAzimuth", std::round(double(m_lighting.azimuthDeg) * 10.0) / 10.0);
    obj.insert("lightElevation", std::round(double(m_lighting.elevationDeg) * 10.0) / 10.0);
    obj.insert("lightTemperature", int(std::lround(m_lighting.temperatureK)));
    obj.insert("directIntensity", std::round(double(m_lighting.directIntensity) * 100.0) / 100.0);
    obj.insert("ambientFill", std::round(double(m_lighting.ambientFill) * 100.0) / 100.0);
    obj.insert("shadowSoftness", std::round(double(m_lighting.shadowSoftness) * 100.0) / 100.0);
    obj.insert("shadowWarmth", std::round(double(m_lighting.shadowWarmth) * 100.0) / 100.0);
    obj.insert("spineDepth", std::round(double(m_lighting.spineDepth) * 100.0) / 100.0);
    obj.insert("creaseDarkness", std::round(double(m_lighting.creaseDarkness) * 100.0) / 100.0);
    obj.insert("interPageBounce", std::round(double(m_lighting.interPageBounce) * 100.0) / 100.0);
    obj.insert("chiaroscuro", m_lighting.chiaroscuro);
    obj.insert("beamContrast", std::round(double(m_lighting.beamContrast) * 100.0) / 100.0);
    obj.insert("beamWidth", std::round(double(m_lighting.beamWidth) * 1000.0) / 1000.0);
    obj.insert("beamSoftness", std::round(double(m_lighting.beamSoftness) * 1000.0) / 1000.0);
    obj.insert("beamOffset", std::round(double(m_lighting.beamOffset) * 100.0) / 100.0);
    obj.insert("paperTextureIntensity", std::round(double(m_lighting.paperGrain) * 100.0) / 100.0);
    obj.insert("paperSheen", std::round(double(m_lighting.paperSheen) * 100.0) / 100.0);
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)));
        return true;
    }
    return false;
}

int Backend::spreadStartFor(int page) const {
    if (m_pages.isEmpty())
        return 1;
    const int bounded = qBound(1, page, m_pages.size());
    return ((bounded - 1) / 2) * 2 + 1;
}

bool Backend::inVisibleView(int page) const {
    if (singlePage())
        return page == m_page;
    const int start = spreadStartFor(m_page);
    return page == start || page == start + 1;
}

int Backend::firstPageOfJuz(int juz) const {
    if (juz < 1 || juz > 30)
        return 0;
    return m_juzStartPages.value(juz, 0);
}

QString Backend::pageLabel() const {
    if (m_pages.isEmpty())
        return {};
    const bool single = singlePage();
    const int start = single ? m_page : spreadStartFor(m_page);
    const int left = (!single && start + 1 <= m_pages.size()) ? start + 1 : 0;
    return left ? QString("%1–%2").arg(start).arg(left) : QString::number(start);
}

QString Backend::surahName() const {
    if (m_pages.isEmpty())
        return {};
    return surahFor(m_pages[m_page - 1].surah).name;
}

QString Backend::surahArabic() const {
    if (m_pages.isEmpty())
        return {};
    return surahFor(m_pages[m_page - 1].surah).arabic;
}

int Backend::juz() const {
    if (m_pages.isEmpty())
        return 1;
    return m_pages[m_page - 1].juz;
}

QVariantMap Backend::spread() const {
    if (m_pages.isEmpty())
        return {};
    const bool single = singlePage();
    const int start = single ? m_page : spreadStartFor(m_page);
    const int left = (!single && start + 1 <= m_pages.size()) ? start + 1 : 0;
    QVariantMap map;
    map.insert("start", start);
    map.insert("right", pageMap(start));
    map.insert("left", pageMap(left));
    map.insert("pageLabel", left ? QString("%1–%2").arg(start).arg(left) : QString::number(start));
    map.insert("total", m_pages.size());
    const Page &active = m_pages[m_page - 1];
    const Surah &surah = surahFor(active.surah);
    map.insert("surah", surah.number);
    map.insert("surahName", surah.name);
    map.insert("surahArabic", surah.arabic);
    map.insert("juz", active.juz);
    return map;
}

QVariantMap Backend::pageData(int page) const {
    return pageMap(page);
}

QVariantMap Backend::pageMap(int number) const {
    if (number < 1 || number > m_pages.size())
        return {};
    const Page &page = m_pages[number - 1];
    QVariantMap map;
    map.insert("number", page.number);
    map.insert("juz", page.juz);
    map.insert("surah", page.surah);
    const Surah &surah = surahFor(page.surah);
    map.insert("surahName", surah.name);
    map.insert("surahArabic", surah.arabic);
    map.insert("bookmarked", m_bookmarkedPageSet.contains(page.number));

    QVariantList lines;
    lines.reserve(page.lines.size());
    for (const Line &line : page.lines) {
        QVariantMap lineMap;
        lineMap.insert("kind", line.kind);
        lineMap.insert("text", line.text);
        lineMap.insert("surah", line.surah);
        QVariantList words;
        words.reserve(line.words.size());
        for (const Word &word : line.words) {
            QVariantMap wordMap;
            wordMap.insert("text", word.text);
            if (!word.glyph.isEmpty())
                wordMap.insert("g", word.glyph);
            wordMap.insert("key", word.key);
            wordMap.insert("end", word.end);
            words.append(wordMap);
        }
        lineMap.insert("words", words);
        lines.append(lineMap);
    }
    map.insert("lines", lines);
    return map;
}

const Backend::Surah &Backend::surahFor(int number) const {
    static const Surah fallback;
    if (number < 1 || number > m_surahs.size())
        return fallback;
    return m_surahs[number - 1];
}

const Backend::Verse *Backend::verseFor(const QString &key) const {
    const auto it = m_verseIndex.constFind(key);
    if (it == m_verseIndex.constEnd())
        return nullptr;
    return &m_verses[it.value()];
}

QVariantMap Backend::verseMap(const Verse &verse) const {
    const Surah &surah = surahFor(verse.surah);
    QVariantMap map;
    map.insert("kind", "verse");
    map.insert("key", verse.key);
    map.insert("reference", QString("%1 %2").arg(surah.name, verse.key));
    map.insert("referenceArabic", QString("%1 %2").arg(surah.arabic, verse.key));
    map.insert("surah", verse.surah);
    map.insert("ayah", verse.ayah);
    map.insert("surahName", surah.name);
    map.insert("surahArabic", surah.arabic);
    map.insert("page", verse.page);
    map.insert("juz", verse.juz);
    map.insert("text", verse.text);
    return map;
}

QVariantMap Backend::surahMap(const Surah &surah) const {
    QVariantMap map;
    map.insert("number", surah.number);
    map.insert("name", surah.name);
    map.insert("arabic", surah.arabic);
    map.insert("meaning", surah.meaning);
    map.insert("revelation", surah.revelation == "Meccan" ? tr("Meccan") : tr("Medinan"));
    map.insert("ayahs", surah.ayahs);
    map.insert("page", surah.page);
    return map;
}

QVariantList Backend::surahs() const {
    QVariantList list;
    list.reserve(m_surahs.size());
    for (const Surah &surah : m_surahs)
        list.append(surahMap(surah));
    return list;
}

QVariantList Backend::filterSurahs(const QString &query) const {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
        return surahs();

    const QVector<QuranSearchEngine::SurahHit> hits = m_searchEngine.searchSurahs(trimmed, m_surahs.size());
    QVariantList out;
    out.reserve(hits.size());
    for (const auto &hit : hits) {
        if (hit.surahIndex >= 0 && hit.surahIndex < m_surahs.size())
            out.append(surahMap(m_surahs[hit.surahIndex]));
    }
    return out;
}

QVariantList Backend::tajweedLegend(int paperMode) const {
    // Map Theme::PaperMode (0=Cream, 1=Night, 2=Sepia) -> QcfFontManager themeMode (0=Cream, 1=Sepia, 2=Night).
    const int themeMode = (paperMode == 1) ? 2 : (paperMode == 2 ? 1 : 0);

    // Classic Dar Al-Ma'rifah printed-Mushaf 2-row legend order (4 columns x 2 rows, RTL):
    // Row 0: [مدّ ٦ حركات لزوماً]  [مدّ ٢ أو ٤ أو ٦ جوازاً]  [إخفاء، ومواقع الغنّة (حركتان)]  [تفخيم]
    // Row 1: [مدّ واجب ٤ أو ٥ حركات] [مدّ حركتان]            [إدغام، وما لا يُلفَظ]            [قلقلة]
    struct RuleDef {
        int cpalIdx;
        int row;
        int col;
        const char *arabic;
        const char *english;
    };

    static const RuleDef kRules[] = {
        { 3, 0, 0, "مدّ ٦ حركات لزوماً",             "Madd 6" },
        { 4, 0, 1, "مدّ ٢ أو ٤ أو ٦ جوازاً",         "Madd 2·4·6" },
        { 6, 0, 2, "إخفاء، ومواقع الغنّة (حركتان)",   "Ghunnah · Ikhfa'" },
        { 7, 0, 3, "تفخيم",                          "Tafkheem" },
        { 9, 1, 0, "مدّ واجب ٤ أو ٥ حركات",          "Madd 4–5" },
        { 5, 1, 1, "مدّ حركتان",                     "Madd 2" },
        { 1, 1, 2, "إدغام، وما لا يُلفَظ",            "Silent · Idgham" },
        { 8, 1, 3, "قلقلة",                          "Qalqalah" },
    };

    QVariantList list;
    list.reserve(8);
    for (const auto &r : kRules) {
        QVariantMap m;
        m.insert("color", QcfFontManager::tajweedColor(themeMode, r.cpalIdx).name());
        m.insert("row", r.row);
        m.insert("col", r.col);
        m.insert("arabic", QString::fromUtf8(r.arabic));
        m.insert("english", QString::fromUtf8(r.english));
        list.append(m);
    }
    return list;
}

QVariantMap Backend::selectedVerse() const {
    const Verse *verse = verseFor(m_selectedKey);
    return verse ? verseMap(*verse) : QVariantMap();
}

QVariantMap Backend::verseData(const QString &key) const {
    const Verse *verse = verseFor(key);
    return verse ? verseMap(*verse) : QVariantMap();
}

int Backend::surahAyahCount(int surah) const {
    if (surah < 1 || surah > m_surahs.size())
        return 0;
    return m_surahs[surah - 1].ayahs;
}

QString Backend::nextVerseKey(const QString &key) const {
    const int idx = m_verseIndex.value(key, -1);
    if (idx < 0 || idx + 1 >= m_verses.size())
        return {};
    return m_verses[idx + 1].key;
}

QString Backend::previousVerseKey(const QString &key) const {
    const int idx = m_verseIndex.value(key, -1);
    if (idx <= 0)
        return {};
    return m_verses[idx - 1].key;
}

QString Backend::firstVisibleVerseKey() const {
    for (const Verse &v : m_verses) {
        if (inVisibleView(v.page))
            return v.key;
    }
    return m_verses.isEmpty() ? QString() : m_verses.first().key;
}

bool Backend::selectFirstVisibleVerse() {
    if (!m_selectedKey.isEmpty())
        return true;
    const QString first = firstVisibleVerseKey();
    if (first.isEmpty())
        return false;
    setSelection(first);
    return true;
}

QVariantList Backend::bookmarkedPages() const {
    QVariantList list;
    list.reserve(m_bookmarkedPages.size());
    for (const int p : m_bookmarkedPages)
        list.append(p);
    return list;
}

QVariantList Backend::bookmarks() const {
    QVariantList list;
    for (const int p : m_bookmarkedPages) {
        if (p < 1 || p > m_pages.size())
            continue;
        const Page &data = m_pages[p - 1];
        const Surah &surah = surahFor(data.surah);
        QVariantMap map;
        map.insert("kind", "page");
        map.insert("page", p);
        map.insert("juz", data.juz);
        map.insert("surahName", surah.name);
        map.insert("surahArabic", surah.arabic);
        map.insert("reference", tr("Page %1 · %2").arg(p).arg(surah.name));
        map.insert("referenceArabic", tr("Page %1 · %2").arg(p).arg(surah.arabic));
        map.insert("snippet", surah.arabic);
        list.append(map);
    }
    for (const QString &key : m_bookmarkKeys) {
        const Verse *verse = verseFor(key);
        if (!verse)
            continue;
        QVariantMap map = verseMap(*verse);
        map.insert("snippet", snippetFor(*verse, -1));
        list.append(map);
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const int pa = ma.value("page").toInt(), pb = mb.value("page").toInt();
        if (pa != pb)
            return pa < pb;
        return ma.value("kind").toString() == "page" && mb.value("kind").toString() != "page";
    });
    return list;
}

void Backend::recordJumpPoint(int fromPage, int toPage) {
    if (fromPage == toPage)
        return;
    if (m_jumpCursor >= 0 && m_jumpCursor + 1 < m_jumpHistory.size())
        m_jumpHistory.resize(m_jumpCursor + 1);
    if (m_jumpHistory.isEmpty() || m_jumpHistory.last() != fromPage)
        m_jumpHistory.append(fromPage);
    m_jumpHistory.append(toPage);
    if (m_jumpHistory.size() > 64)
        m_jumpHistory.remove(0, m_jumpHistory.size() - 64);
    m_jumpCursor = m_jumpHistory.size() - 1;
    emit historyChanged();
}

bool Backend::navigateTo(int targetPage, bool clearSelection, bool recordJump) {
    if (m_pages.isEmpty())
        return false;
    const int bounded = qBound(1, targetPage, m_pages.size());
    const int oldPage = m_page;
    const bool single = singlePage();
    const int oldView = single ? oldPage : spreadStartFor(oldPage);
    const int newView = single ? bounded : spreadStartFor(bounded);

    if (clearSelection && !m_selectedKey.isEmpty()) {
        m_selectedKey.clear();
        emit selectionChanged();
    }

    if (bounded == oldPage)
        return false;

    if (recordJump)
        recordJumpPoint(oldPage, bounded);

    m_page = bounded;
    emit changed();
    if (newView != oldView)
        emit turned(oldPage, bounded, newView > oldView ? 1 : -1);
    scheduleSave();
    return true;
}

bool Backend::nextTurn() {
    if (m_pages.isEmpty())
        return false;
    const int target = singlePage() ? m_page + 1 : spreadStartFor(m_page) + 2;
    if (target > m_pages.size())
        return false;
    return navigateTo(target, true, false);
}

bool Backend::previousTurn() {
    if (m_pages.isEmpty())
        return false;
    const int target = singlePage() ? m_page - 1 : spreadStartFor(m_page) - 2;
    if (target < 1)
        return false;
    return navigateTo(target, true, false);
}

bool Backend::nextSurah() {
    if (m_pages.isEmpty() || m_surahs.isEmpty())
        return false;
    for (const Surah &surah : m_surahs) {
        if (surah.page > m_page)
            return goToSurah(surah.number);
    }
    return false;
}

bool Backend::previousSurah() {
    if (m_pages.isEmpty() || m_surahs.isEmpty())
        return false;
    for (int i = m_surahs.size() - 1; i >= 0; --i) {
        if (m_surahs[i].page < m_page)
            return goToSurah(m_surahs[i].number);
    }
    return false;
}

bool Backend::nextJuz() {
    if (m_pages.isEmpty())
        return false;
    for (int j = 1; j <= 30; ++j) {
        if (m_juzStartPages[j] > m_page)
            return goToJuz(j);
    }
    return false;
}

bool Backend::previousJuz() {
    if (m_pages.isEmpty())
        return false;
    for (int j = 30; j >= 1; --j) {
        if (m_juzStartPages[j] > 0 && m_juzStartPages[j] < m_page)
            return goToJuz(j);
    }
    return false;
}

bool Backend::goToPage(int page, bool recordJump) {
    return navigateTo(page, true, recordJump);
}

bool Backend::goToSurah(int number) {
    if (number < 1 || number > m_surahs.size())
        return false;
    return navigateTo(m_surahs[number - 1].page, true, true);
}

bool Backend::goToJuz(int juz) {
    const int p = firstPageOfJuz(juz);
    if (p < 1)
        return false;
    return navigateTo(p, true, true);
}

bool Backend::jumpBack() {
    if (!canJumpBack())
        return false;
    --m_jumpCursor;
    const int target = m_jumpHistory[m_jumpCursor];
    emit historyChanged();
    return navigateTo(target, true, false);
}

bool Backend::jumpForward() {
    if (!canJumpForward())
        return false;
    ++m_jumpCursor;
    const int target = m_jumpHistory[m_jumpCursor];
    emit historyChanged();
    return navigateTo(target, true, false);
}

void Backend::setSelection(const QString &key) {
    if (key == m_selectedKey)
        return;
    m_selectedKey = key;
    emit selectionChanged();
}

bool Backend::goToVerse(const QString &key) {
    const Verse *verse = verseFor(key);
    if (!verse)
        return false;
    setSelection(key);
    if (!inVisibleView(verse->page))
        navigateTo(verse->page, false, true);
    return true;
}

bool Backend::selectVerse(const QString &key) {
    return goToVerse(key);
}

void Backend::selectNextVerse() {
    if (m_verses.isEmpty())
        return;
    int index = m_verseIndex.value(m_selectedKey, -1);
    if (index < 0) {
        for (int i = 0; i < m_verses.size(); ++i) {
            if (inVisibleView(m_verses[i].page)) {
                index = i;
                break;
            }
        }
    } else {
        index = qMin(index + 1, m_verses.size() - 1);
    }
    if (index < 0)
        return;
    const Verse &verse = m_verses[index];
    setSelection(verse.key);
    if (!inVisibleView(verse.page))
        navigateTo(verse.page, false, false);
}

void Backend::selectPreviousVerse() {
    if (m_verses.isEmpty())
        return;
    int index = m_verseIndex.value(m_selectedKey, -1);
    if (index < 0) {
        for (int i = m_verses.size() - 1; i >= 0; --i) {
            if (inVisibleView(m_verses[i].page)) {
                index = i;
                break;
            }
        }
    } else {
        index = qMax(index - 1, 0);
    }
    if (index < 0)
        return;
    const Verse &verse = m_verses[index];
    setSelection(verse.key);
    if (!inVisibleView(verse.page))
        navigateTo(verse.page, false, false);
}

void Backend::clearSelection() {
    setSelection({});
}

bool Backend::toggleBookmark(const QString &key) {
    if (!m_verseIndex.contains(key))
        return false;
    const bool adding = !m_bookmarkSet.contains(key);
    if (adding) {
        m_bookmarkSet.insert(key);
        m_bookmarkKeys.append(key);
    } else {
        m_bookmarkSet.remove(key);
        m_bookmarkKeys.removeAll(key);
    }
    std::sort(m_bookmarkKeys.begin(), m_bookmarkKeys.end(), [this](const QString &a, const QString &b) {
        return m_verseIndex.value(a) < m_verseIndex.value(b);
    });
    emit bookmarksChanged();
    scheduleSave();
    return adding;
}

bool Backend::isBookmarked(const QString &key) const {
    return m_bookmarkSet.contains(key);
}

bool Backend::togglePageBookmark(int page) {
    if (page < 1 || page > m_pages.size())
        return false;
    const bool adding = !m_bookmarkedPageSet.contains(page);
    if (adding) {
        m_bookmarkedPageSet.insert(page);
        m_bookmarkedPages.append(page);
        std::sort(m_bookmarkedPages.begin(), m_bookmarkedPages.end());
    } else {
        m_bookmarkedPageSet.remove(page);
        m_bookmarkedPages.removeAll(page);
    }
    emit bookmarksChanged();
    emit changed();
    scheduleSave();
    return adding;
}

bool Backend::isPageBookmarked(int page) const {
    return m_bookmarkedPageSet.contains(page);
}

bool Backend::copyVerse(const QString &key) {
    const Verse *verse = verseFor(key);
    if (!verse)
        return false;
    QGuiApplication::clipboard()->setText(
        verse->text + "\n\n" + referenceForKey(key) + " · " + tr("page %1").arg(verse->page));
    return true;
}

bool Backend::copyPage(int page) {
    if (page < 1 || page > m_pages.size())
        return false;
    QStringList lines;
    for (const Verse &v : m_verses) {
        if (v.page == page)
            lines.append(v.text + " (" + v.key + ")");
    }
    if (lines.isEmpty())
        return false;
    const Page &data = m_pages[page - 1];
    const Surah &surah = surahFor(data.surah);
    QGuiApplication::clipboard()->setText(
        lines.join("\n") + "\n\n" + tr("Page %1 · %2").arg(page).arg(surah.name));
    return true;
}

QString Backend::referenceForKey(const QString &key) const {
    const Verse *verse = verseFor(key);
    if (!verse)
        return {};
    return QString("%1 %2").arg(surahFor(verse->surah).name, verse->key);
}

QString Backend::arabicReferenceForKey(const QString &key) const {
    const Verse *verse = verseFor(key);
    if (!verse)
        return {};
    return QString("%1 %2").arg(surahFor(verse->surah).arabic, verse->key);
}

QVariantMap Backend::surahResult(const Surah &surah) const {
    QVariantMap map;
    map.insert("kind", "surah");
    map.insert("surah", surah.number);
    map.insert("title", QString("%1. %2").arg(surah.number).arg(surah.name));
    map.insert("arabic", surah.arabic);
    map.insert("page", surah.page);
    const QString revelation = surah.revelation == "Meccan" ? tr("Meccan") : tr("Medinan");
    map.insert("subtitle", QString("%1 · %2 · %3")
                              .arg(tr("%n verses", "", surah.ayahs), revelation,
                                   tr("page %1").arg(surah.page)));
    return map;
}

QVariantMap Backend::pageResult(int page) const {
    if (page < 1 || page > m_pages.size())
        return {};
    const Page &data = m_pages[page - 1];
    const Surah &surah = surahFor(data.surah);
    QVariantMap map;
    map.insert("kind", "page");
    map.insert("page", page);
    map.insert("title", tr("Page %1").arg(page));
    map.insert("subtitle", QString("%1 · %2").arg(surah.name, tr("Juz %1").arg(data.juz)));
    map.insert("surah", surah.number);
    map.insert("arabic", surah.arabic);
    return map;
}

QVariantMap Backend::juzResult(int juz) const {
    const int p = firstPageOfJuz(juz);
    if (p < 1)
        return {};
    const Surah &surah = surahFor(m_pages[p - 1].surah);
    QVariantMap map;
    map.insert("kind", "juz");
    map.insert("juz", juz);
    map.insert("page", p);
    map.insert("title", tr("Juz %1").arg(juz));
    map.insert("subtitle", QString("%1 · %2").arg(tr("Page %1").arg(p), surah.name));
    map.insert("arabic", surah.arabic);
    return map;
}

QString Backend::snippetFor(const Verse &verse, int matchOrigPos) const {
    if (matchOrigPos < 0) {
        QString text = verse.text;
        if (text.size() > 190)
            text = text.left(190).trimmed() + " …";
        return text;
    }

    int start = qMax(0, matchOrigPos - 44);
    // Snap backward to a word boundary so Arabic words are never sliced mid-letter!
    if (start > 0) {
        int spacePos = verse.text.lastIndexOf(QLatin1Char(' '), start);
        if (spacePos >= 0 && start - spacePos < 24)
            start = spacePos + 1;
    }
    QString text = verse.text.mid(start, 220).trimmed();
    if (start > 0)
        text.prepend("… ");
    if (start + 220 < verse.text.size())
        text.append(" …");
    return text;
}

QVariantList Backend::search(const QString &query) const {
    QVariantList results;
    const QString original = QuranSearchEngine::normalizeDigits(query).trimmed();
    if (original.isEmpty())
        return results;

    // A bare number jumps straight to a page (and also offers matching surah/juz).
    static const QRegularExpression bareNumber(QStringLiteral("^(\\d{1,3})$"));
    const auto bareMatch = bareNumber.match(original);
    if (bareMatch.hasMatch()) {
        const int n = bareMatch.captured(1).toInt();
        if (n >= 1 && n <= m_pages.size())
            results.append(pageResult(n));
        if (n >= 1 && n <= m_surahs.size())
            results.append(surahResult(m_surahs[n - 1]));
        if (n >= 1 && n <= 30) {
            const QVariantMap juz = juzResult(n);
            if (!juz.isEmpty())
                results.append(juz);
        }
        return results;
    }

    // Natural shorthand like "j3", "juz 3", "p42", "page 42", "s18", "surah 18".
    static const QRegularExpression quickJump(
        QStringLiteral("^(p|page|s|surah|j|juz)\\s*:?\\s*(\\d{1,3})$"),
        QRegularExpression::CaseInsensitiveOption);
    const auto quickMatch = quickJump.match(original);
    if (quickMatch.hasMatch()) {
        const QString kind = quickMatch.captured(1).toLower();
        const int val = quickMatch.captured(2).toInt();
        if (kind == "p" || kind == "page") {
            const QVariantMap r = pageResult(val);
            if (!r.isEmpty())
                results.append(r);
        } else if (kind == "s" || kind == "surah") {
            if (val >= 1 && val <= m_surahs.size())
                results.append(surahResult(m_surahs[val - 1]));
        } else {
            const QVariantMap r = juzResult(val);
            if (!r.isEmpty())
                results.append(r);
        }
        return results;
    }

    int surahFilter = -1, pageFilter = -1, juzFilter = -1;
    const QRegularExpression filterExpression(
        QStringLiteral("(?:^|\\s)(s|surah|p|page|j|juz)\\s*:\\s*(\\d+)"),
        QRegularExpression::CaseInsensitiveOption);
    auto filterMatches = filterExpression.globalMatch(original);
    while (filterMatches.hasNext()) {
        const auto match = filterMatches.next();
        const QString name = match.captured(1).toLower();
        const int value = match.captured(2).toInt();
        if (name == "s" || name == "surah")
            surahFilter = value;
        else if (name == "p" || name == "page")
            pageFilter = value;
        else
            juzFilter = value;
    }

    QString text = original;
    text.remove(filterExpression);
    text = text.simplified();

    if ((surahFilter > 114) || (pageFilter > m_pages.size()) || (juzFilter > 30))
        return results;

    static const QRegularExpression referenceExpression(
        QStringLiteral("^(\\d{1,3})\\s*:\\s*(\\d{1,3})$"));
    const auto referenceMatch = referenceExpression.match(text);
    if (referenceMatch.hasMatch()) {
        const QString key = QString("%1:%2").arg(referenceMatch.captured(1).toInt())
                                .arg(referenceMatch.captured(2).toInt());
        const Verse *verse = verseFor(key);
        if (!verse)
            return results;
        QVariantMap map = verseMap(*verse);
        map.insert("snippet", verse->text);
        results.append(map);
        return results;
    }

    QStringList quotedPhrases;
    static const QRegularExpression phraseExpression(QStringLiteral("\"([^\"]+)\""));
    auto phraseMatches = phraseExpression.globalMatch(text);
    while (phraseMatches.hasNext())
        quotedPhrases.append(phraseMatches.next().captured(1));
    text.remove(phraseExpression);
    text = text.simplified();

    const bool hasFilters = surahFilter > 0 || pageFilter > 0 || juzFilter > 0;
    if (text.isEmpty() && quotedPhrases.isEmpty()) {
        if (pageFilter > 0) {
            const QVariantMap map = pageResult(pageFilter);
            if (!map.isEmpty())
                results.append(map);
        } else if (surahFilter > 0 && surahFilter <= m_surahs.size()) {
            results.append(surahResult(m_surahs[surahFilter - 1]));
        } else if (juzFilter > 0) {
            const QVariantMap map = juzResult(juzFilter);
            if (!map.isEmpty())
                results.append(map);
        }
        return results;
    }

    // Fuzzy-rank matching Surahs first when no filter/quoted phrase is active.
    if (!hasFilters && quotedPhrases.isEmpty() && text.size() >= 2) {
        const QVector<QuranSearchEngine::SurahHit> sHits = m_searchEngine.searchSurahs(text, 6);
        for (const auto &sh : sHits) {
            if (sh.surahIndex >= 0 && sh.surahIndex < m_surahs.size())
                results.append(surahResult(m_surahs[sh.surahIndex]));
        }
    }

    // Fuzzy-rank verses with Kite-style dual-orthography (Uthmani + Imla'i) scoring!
    const int verseLimit = qMax(1, 100 - results.size());
    const QVector<QuranSearchEngine::VerseHit> vHits = m_searchEngine.searchVerses(
        text, quotedPhrases, surahFilter, pageFilter, juzFilter, verseLimit);
    for (const auto &vh : vHits) {
        if (vh.verseIndex < 0 || vh.verseIndex >= m_verses.size())
            continue;
        const Verse &verse = m_verses[vh.verseIndex];
        QVariantMap map = verseMap(verse);
        map.insert("snippet", snippetFor(verse, vh.matchOrigPos));
        results.append(map);
    }

    return results;
}
