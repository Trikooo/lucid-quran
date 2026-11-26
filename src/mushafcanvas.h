#pragma once

#include <QColor>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// Renders one clean, undecorated Madinah mushaf leaf using DigitalKhatt New
// Madina with authentic Arabic kashida + variable tatweel justification so all
// 15 lines align flush right-to-left with tight, natural mushaf word spacing.
class MushafCanvas : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QVariantMap page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY appearanceChanged)
    Q_PROPERTY(QString spineSide READ spineSide WRITE setSpineSide NOTIFY appearanceChanged)
    Q_PROPERTY(QString selectedKey READ selectedKey WRITE setSelectedKey NOTIFY selectionChanged)
    Q_PROPERTY(QStringList bookmarkKeys READ bookmarkKeys WRITE setBookmarkKeys NOTIFY appearanceChanged)
    Q_PROPERTY(QColor paperColor READ paperColor WRITE setPaperColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor paperEdgeColor READ paperEdgeColor WRITE setPaperEdgeColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor inkColor READ inkColor WRITE setInkColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor subtleColor READ subtleColor WRITE setSubtleColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY appearanceChanged)
    Q_PROPERTY(bool darkPaper READ darkPaper WRITE setDarkPaper NOTIFY appearanceChanged)

public:
    explicit MushafCanvas(QQuickItem *parent = nullptr);

    QVariantMap page() const { return m_page; }
    void setPage(const QVariantMap &page);

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &family);

    QString spineSide() const { return m_spineSide; }
    void setSpineSide(const QString &side);

    QString selectedKey() const { return m_selectedKey; }
    void setSelectedKey(const QString &key);

    QStringList bookmarkKeys() const { return m_bookmarkKeys; }
    void setBookmarkKeys(const QStringList &keys);

    QColor paperColor() const { return m_paperColor; }
    void setPaperColor(const QColor &c);

    QColor paperEdgeColor() const { return m_paperEdgeColor; }
    void setPaperEdgeColor(const QColor &c);

    QColor inkColor() const { return m_inkColor; }
    void setInkColor(const QColor &c);

    QColor subtleColor() const { return m_subtleColor; }
    void setSubtleColor(const QColor &c);

    QColor accentColor() const { return m_accentColor; }
    void setAccentColor(const QColor &c);

    bool darkPaper() const { return m_darkPaper; }
    void setDarkPaper(bool dark);

    Q_INVOKABLE QString verseAt(qreal x, qreal y) const;

    void paint(QPainter *painter) override;

signals:
    void pageChanged();
    void selectionChanged();
    void appearanceChanged();

private:
    struct HitBox {
        QRectF rect;
        QString key;
    };

    static QString arabicDigits(int value);
    static int findKashidaPos(const QString &word);
    static bool isAllahWord(const QString &word);

    QVariantMap m_page;
    QString m_fontFamily = QStringLiteral("DigitalKhatt New Madina");
    QString m_spineSide = QStringLiteral("none");
    QString m_selectedKey;
    QStringList m_bookmarkKeys;
    QColor m_paperColor = QColor("#f8f3e6");
    QColor m_paperEdgeColor = QColor("#efe7d4");
    QColor m_inkColor = QColor("#1a1712");
    QColor m_subtleColor = QColor("#6d6455");
    QColor m_accentColor = QColor("#d4a853");
    bool m_darkPaper = false;
    mutable QVector<HitBox> m_hitBoxes;
};
