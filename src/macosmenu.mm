#include "macosmenu.h"

#ifdef Q_OS_MACOS
#import <AppKit/AppKit.h>

@interface LQMenuTarget : NSObject {
    MacOSMenuBridge *_bridge;
}
- (instancetype)initWithBridge:(MacOSMenuBridge *)bridge;
- (void)clearBridge;
- (void)onAbout:(id)sender;
- (void)onCheckForUpdates:(id)sender;
- (void)onSettings:(id)sender;
@end

@implementation LQMenuTarget
- (instancetype)initWithBridge:(MacOSMenuBridge *)bridge {
    self = [super init];
    if (self) {
        _bridge = bridge;
    }
    return self;
}

- (void)clearBridge {
    _bridge = nullptr;
}

- (void)onAbout:(id)sender {
    (void)sender;
    if (_bridge)
        emit _bridge->aboutRequested();
}

- (void)onCheckForUpdates:(id)sender {
    (void)sender;
    if (_bridge)
        emit _bridge->checkForUpdatesRequested();
}

- (void)onSettings:(id)sender {
    (void)sender;
    if (_bridge)
        emit _bridge->settingsRequested();
}
@end

namespace {
LQMenuTarget *g_menuTarget = nil;
NSMenuItem *g_updateMenuItem = nil;
} // namespace

MacOSMenuBridge::MacOSMenuBridge(QObject *parent)
    : QObject(parent)
{
}

MacOSMenuBridge::~MacOSMenuBridge()
{
    if (g_menuTarget) {
        [g_menuTarget clearBridge];
#if !__has_feature(objc_arc)
        [g_menuTarget release];
#endif
        g_menuTarget = nil;
    }
    g_updateMenuItem = nil;
}

void MacOSMenuBridge::install()
{
    if (!NSApp)
        return;

    if (!g_menuTarget)
        g_menuTarget = [[LQMenuTarget alloc] initWithBridge:this];

    NSMenu *mainMenu = [NSApp mainMenu];
    if (!mainMenu) {
        mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
        [NSApp setMainMenu:mainMenu];
#if !__has_feature(objc_arc)
        [mainMenu release];
#endif
    }

    NSMenu *appMenu = nil;
    if ([mainMenu numberOfItems] > 0) {
        appMenu = [[mainMenu itemAtIndex:0] submenu];
    }
    if (!appMenu) {
        NSMenuItem *appMenuItem = [[NSMenuItem alloc] initWithTitle:@"Lucid Quran" action:nil keyEquivalent:@""];
        appMenu = [[NSMenu alloc] initWithTitle:@"Lucid Quran"];
        [appMenuItem setSubmenu:appMenu];
        [mainMenu insertItem:appMenuItem atIndex:0];
#if !__has_feature(objc_arc)
        [appMenuItem release];
        [appMenu release];
#endif
    }

    // 1) Wire or insert "About Lucid Quran"
    NSInteger aboutIdx = -1;
    for (NSInteger i = 0; i < [appMenu numberOfItems]; ++i) {
        NSMenuItem *item = [appMenu itemAtIndex:i];
        if ([item action] == @selector(orderFrontStandardAboutPanel:)
            || [[item title] hasPrefix:@"About"]) {
            [item setTitle:@"About Lucid Quran"];
            [item setTarget:g_menuTarget];
            [item setAction:@selector(onAbout:)];
            [item setEnabled:YES];
            aboutIdx = i;
            break;
        }
    }
    if (aboutIdx < 0) {
        NSMenuItem *aboutItem = [[NSMenuItem alloc] initWithTitle:@"About Lucid Quran"
                                                           action:@selector(onAbout:)
                                                    keyEquivalent:@""];
        [aboutItem setTarget:g_menuTarget];
        [appMenu insertItem:aboutItem atIndex:0];
#if !__has_feature(objc_arc)
        [aboutItem release];
#endif
        aboutIdx = 0;
    }

    // 2) Insert "Check for Updates…" directly below "About Lucid Quran"
    if (!g_updateMenuItem) {
        NSMenuItem *updateItem = [[NSMenuItem alloc] initWithTitle:@"Check for Updates…"
                                                            action:@selector(onCheckForUpdates:)
                                                     keyEquivalent:@""];
        [updateItem setTarget:g_menuTarget];
        [appMenu insertItem:updateItem atIndex:aboutIdx + 1];
        g_updateMenuItem = updateItem;
#if !__has_feature(objc_arc)
        [updateItem release];
#endif
    }

    // 3) Wire or insert "Settings…" (⌘,)
    BOOL foundSettings = NO;
    for (NSInteger i = 0; i < [appMenu numberOfItems]; ++i) {
        NSMenuItem *item = [appMenu itemAtIndex:i];
        if ([[item keyEquivalent] isEqualToString:@","]
            || [[item title] hasPrefix:@"Settings"]
            || [[item title] hasPrefix:@"Preferences"]) {
            [item setTitle:@"Settings…"];
            [item setTarget:g_menuTarget];
            [item setAction:@selector(onSettings:)];
            [item setKeyEquivalent:@","];
            [item setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
            [item setEnabled:YES];
            foundSettings = YES;
            break;
        }
    }
    if (!foundSettings) {
        NSInteger insertAt = aboutIdx + 2;
        if (insertAt < [appMenu numberOfItems] && ![[appMenu itemAtIndex:insertAt] isSeparatorItem]) {
            [appMenu insertItem:[NSMenuItem separatorItem] atIndex:insertAt];
            ++insertAt;
        } else if (insertAt < [appMenu numberOfItems]) {
            ++insertAt;
        }
        NSMenuItem *settingsItem = [[NSMenuItem alloc] initWithTitle:@"Settings…"
                                                              action:@selector(onSettings:)
                                                       keyEquivalent:@","];
        [settingsItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
        [settingsItem setTarget:g_menuTarget];
        [appMenu insertItem:settingsItem atIndex:insertAt];
#if !__has_feature(objc_arc)
        [settingsItem release];
#endif
    }
}

void MacOSMenuBridge::setUpdateAvailable(bool available, const QString &latestVersion)
{
    if (!g_updateMenuItem)
        return;
    if (available && !latestVersion.isEmpty()) {
        NSString *title = [NSString stringWithFormat:@"Update Available (v%@)…",
                           latestVersion.toNSString()];
        [g_updateMenuItem setTitle:title];
    } else {
        [g_updateMenuItem setTitle:@"Check for Updates…"];
    }
}
#endif
