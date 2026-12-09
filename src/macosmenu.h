#pragma once

#include <QObject>
#include <QString>

// Integrates with the native macOS top application menu ("Lucid Quran"):
//   - "About Lucid Quran"    -> opens the native AboutWindow
//   - "Check for Updates…"   -> triggers an update check & opens AboutWindow
//   - "Settings…" (⌘,)       -> opens SettingsModal
// No-op stub on Linux and Windows.
class MacOSMenuBridge : public QObject {
    Q_OBJECT

public:
    explicit MacOSMenuBridge(QObject *parent = nullptr);
    ~MacOSMenuBridge() override;

    void install();
    void setUpdateAvailable(bool available, const QString &latestVersion);

signals:
    void aboutRequested();
    void checkForUpdatesRequested();
    void settingsRequested();
};

#ifndef Q_OS_MACOS
inline MacOSMenuBridge::MacOSMenuBridge(QObject *parent) : QObject(parent) {}
inline MacOSMenuBridge::~MacOSMenuBridge() = default;
inline void MacOSMenuBridge::install() {}
inline void MacOSMenuBridge::setUpdateAvailable(bool, const QString &) {}
#endif
