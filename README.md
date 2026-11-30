# Quran

![Page-turn animation in two-page spread](docs/screenshot-page-turn.jpg)

![Keyboard shortcuts overlay](docs/screenshot-shortcuts.jpg)

A keyboard-driven native C++17 and Qt 6 Quick reader for the **604-page, 15-line Madinah mushaf** in **DigitalKhatt New Madina** (Uthman Taha calligraphy) with authentic Arabic kashida justification, a 3D physical page-turn animation, zero chrome, and zero page decorations.

## Highlights

- **Edge-to-edge mushaf:** The mushaf fills the entire window with zero toolbars or decorative clutter — just the surah name, the juz', the 15 flush-justified calligraphic lines, and the page number. Toggle fullscreen anytime with `F` / `F11` (or `--fullscreen`).
- **Authentic Madinah typesetting:** DigitalKhatt New Madina calligraphy rendered with calligraphic kashida and variable tatweel justification so all 15 lines form a crisp printed-mushaf rectangle with natural word spacing.
- **3D page-turn animation:** Physical leaf flip hinged at the center spine with directional paper lighting and cast shadows in both two-page spread and single-page modes.
- **Vim-inspired keyboard UX:** Numeric page jumps (`42g`), `gg`/`G`, jump history (`Ctrl+O`/`Ctrl+I`), instant omni-search (`/`), slide-in 114-surah drawer (`s`), page/verse ribbons (`m`), Khatmah progress (`b`), and three paper palettes (`t`: Mushaf Paper, Night Ink, Warm Sepia).
- **Omarchy native:** Follows your Omarchy accent, Hyprland corner rounding, and system language (English, Arabic RTL, Danish) live.

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Space`, `→`, `L`, `PgDn` | Next page / spread (Apple Books page curl) |
| `Shift+Space`, `←`, `H`, `PgUp` | Previous page / spread (reverse page curl) |
| Mouse drag (left / right side) | Grab and curl any corner or edge interactively |
| `]` / `[` | Next or previous surah |
| `}` / `{` | Next or previous juz' |
| `gg` / `G` | First or last page |
| `<N>g` (e.g. `42g`) | Jump directly to page `N` |
| `Ctrl+O` / `Ctrl+I` | Jump back / forward in reading history |
| `/` or `Ctrl+K` | Omni-search (page, `2:255`, surah, `j3`, Arabic text) |
| `S` | Slide-in 114-surah index |
| `B` | Bookmarks & Khatmah progress |
| `J` / `K` or `↓` / `↑` | Focus next or previous verse |
| `M` | Toggle bookmark ribbon on focused verse or current page |
| `Y` | Copy focused verse or current page (clean Unicode) |
| `T` | Cycle paper palette (Mushaf Paper / Night Ink / Warm Sepia) |
| `V` | Toggle two-page spread / single fullscreen page |
| `I` | Briefly show reading status pill |
| `F` / `F11` | Toggle fullscreen |
| `?` | Keyboard shortcuts reference |
| `Esc` | Close overlay or clear verse focus |
| `Q` | Quit |

## Build, Test & Install

```sh
./bin/build    # builds build/quran via qmake6 + make
./bin/test     # runs the Qt Test suite offscreen
./bin/install  # builds and installs the Arch package via makepkg -fsi
```

## License

MIT — see [LICENSE](LICENSE).
