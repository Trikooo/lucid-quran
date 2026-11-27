#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonValue>
#include <QLocale>
#include <QTimer>
#include <QTranslator>

// Follows Omarchy's Setup > Language live. Catalogs are flat JSON files from
// English text to translation, keyed by language code (ar.json, da.json).
class Translator : public QTranslator {
    Q_OBJECT
    Q_PROPERTY(QString language READ language NOTIFY changed)
    Q_PROPERTY(bool arabic READ isArabic NOTIFY changed)
    Q_PROPERTY(bool isRtl READ isRtl NOTIFY changed)

public:
    explicit Translator(const QString &languageFile = {}, const QString &catalogDirectory = ":/i18n",
                        QObject *parent = nullptr);

    QString language() const { return m_language; }
    bool isArabic() const { return m_language == QLatin1String("ar") || m_language.startsWith(QLatin1String("ar-")); }
    bool isRtl() const { return m_isRtl; }
    QString languageOverride() const { return m_overrideLanguage; }

    Q_INVOKABLE void setLanguageOverride(const QString &code);
    Q_INVOKABLE void setArabic(bool enabled);
    Q_INVOKABLE void toggleArabic();

    bool isEmpty() const override { return m_strings.isEmpty(); }
    QString translate(const char *context, const char *sourceText, const char *disambiguation = nullptr,
                      int n = -1) const override;

    static QString readLanguage(const QString &path);
    static QString pluralCategory(const QString &language, long long count);
    static QLocale formatLocale(const QString &language);

signals:
    void changed();

private:
    void reload();

    QString m_languageFile;
    QString m_catalogDirectory;
    QString m_overrideLanguage;
    QString m_language;
    bool m_isRtl = false;
    QHash<QString, QJsonValue> m_strings;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
