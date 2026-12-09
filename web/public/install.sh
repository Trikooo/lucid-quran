#!/bin/sh
set -eu

# Lucid Quran — zero-quarantine macOS installer
# Usage: curl -fsSL https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.sh | sh

APP_NAME="Lucid Quran.app"
DMG_URL="https://github.com/Trikooo/lucid-quran/releases/latest/download/LucidQuran-macos-arm64.dmg"
INSTALL_DIR="/Applications"
TARGET_APP="${INSTALL_DIR}/${APP_NAME}"

if [ "$(uname -s)" != "Darwin" ]; then
    printf 'Error: install.sh is for macOS only.\n' >&2
    printf 'For Linux or Windows, visit https://github.com/Trikooo/lucid-quran/releases/latest\n' >&2
    exit 1
fi

ARCH="$(uname -m)"
if [ "$ARCH" != "arm64" ]; then
    printf 'Warning: Lucid Quran currently ships Apple Silicon (arm64) builds (detected %s).\n' "$ARCH" >&2
fi

TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/lucid-quran-install.XXXXXX")"
DMG_PATH="${TMP_DIR}/LucidQuran-macos-arm64.dmg"
MOUNT_DIR="${TMP_DIR}/mnt"

cleanup() {
    if [ -d "$MOUNT_DIR" ]; then
        /usr/bin/hdiutil detach "$MOUNT_DIR" -quiet >/dev/null 2>&1 || true
    fi
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT INT TERM

printf 'Downloading Lucid Quran for macOS...\n'
/usr/bin/curl -fL --progress-bar "$DMG_URL" -o "$DMG_PATH"

printf 'Mounting disk image...\n'
mkdir -p "$MOUNT_DIR"
/usr/bin/hdiutil attach "$DMG_PATH" -nobrowse -readonly -mountpoint "$MOUNT_DIR" >/dev/null

SRC_APP=""
if [ -d "${MOUNT_DIR}/${APP_NAME}" ]; then
    SRC_APP="${MOUNT_DIR}/${APP_NAME}"
else
    for candidate in "${MOUNT_DIR}"/*.app; do
        if [ -d "$candidate" ]; then
            SRC_APP="$candidate"
            break
        fi
    done
fi

if [ -z "$SRC_APP" ]; then
    printf 'Error: Could not find %s inside downloaded DMG.\n' "$APP_NAME" >&2
    exit 1
fi

printf 'Installing to %s...\n' "$TARGET_APP"
if [ -w "$INSTALL_DIR" ]; then
    rm -rf "$TARGET_APP"
    /usr/bin/ditto "$SRC_APP" "$TARGET_APP"
    /usr/bin/xattr -cr "$TARGET_APP" 2>/dev/null || true
else
    sudo rm -rf "$TARGET_APP"
    sudo /usr/bin/ditto "$SRC_APP" "$TARGET_APP"
    sudo /usr/bin/xattr -cr "$TARGET_APP" 2>/dev/null || true
fi

printf '\nLucid Quran installed to %s\n' "$TARGET_APP"
printf 'Opening Lucid Quran...\n'
/usr/bin/open -a "$TARGET_APP"
