# Project Brief: `omaread` — Micro-mal, Chrome-Free Omarchy Markdown Viewer

> **Working name:** `omaread` (short lowercase name in the spirit of `omawrite`, `omacut`, `omakade`; easy to rename before scaffolding).
> **Skill & conventions:** Build this strictly following `~/.gemini/config/skills/omarchy-app/SKILL.md` (and its companion `templates.md`).

---

## 1. The One Job

A fast, beautiful, **read-only** GUI Markdown viewer with **zero persistent UI chrome**:

- Open a `.md` file (or piped Markdown on stdin) and immediately read it in a calm, well-typeset, centered column.
- Scroll effortlessly, drag-select across any text/headings/lists/code blocks, and copy cleanly.
- Follow the active Omarchy theme **live** (both dark and light themes) and Hyprland's window corner rounding.
- Dismiss with a single key (`q` or `Esc`).

---

## 2. Explicit Non-Goals

Do **not** include:
- Any editing mode, cursor, or write-back to the opened file.
- Persistent toolbars, menu bars, tab bars, sidebars, file trees, or status bars.
- Electron, Chromium, or Qt WebEngine (`qt6-webengine`) bloat.
- Project/vault indexing, note databases, or background daemons.

---

## 3. Architecture & Omarchy Packaging (`omarchy-app`)

Follow the standard `omarchy-app` layout in `~/Work/omaread` (with `git init`):

```text
omaread.pro
bin/build                 # qmake6 + make into build/omaread
bin/test                  # builds and runs Qt Test binary offscreen
bin/install               # makepkg -fsi (installs binary, .desktop, SVG icon)
src/main.cpp              # QGuiApplication (not QApplication), app.setDesktopFileName("omaread")
src/backend.{h,cpp}       # file/stdin loading, md4c rendering, live file watcher, link/find state
src/theme.{h,cpp}         # watches ~/.local/state/omarchy/current/theme/colors.toml + hyprctl rounding
src/translator.{h,cpp}    # Omarchy i18n (~/.config/omarchy/language) + src/i18n/*.json
src/filepicker.h          # abstract picker + src/portalfilepicker.{h,cpp} via xdg-desktop-portal
src/Main.qml              # ApplicationWindow, layout, Shortcuts (Qt.ApplicationShortcut)
src/resources.qrc
tests/omaread_tests.{pro,cpp}
pkgbuild/PKGBUILD         # depends on qt6-base qt6-declarative qt6-svg qt6-wayland md4c
pkgbuild/omaread.desktop  # MimeType=text/markdown;text/x-markdown;
pkgbuild/omaread.svg
README.md  LICENSE  .gitignore
```

- **Build system:** `qmake6` + `make` into a single native binary (no CMake).
- **Markdown parser:** Use **`md4c`** (`libmd4c-html` / `md4c`, already installed on Omarchy) in C++ with GitHub Flavored Markdown flags (tables, strikethrough, task lists, permissive autolinks, fenced code blocks).
  - Do **not** shell out to external renderers; keep parsing in-process so startup and live reloads feel instant.

---

## 4. Visual Design & Live Omarchy Theme

- **Zero chrome:** Plain `ApplicationWindow` filled with the theme's background color. Only a subtle thin overlay scrollbar on scroll, and optional transient overlays on explicit shortcut (`/` find, `?` help).
- **Follow `~/.local/state/omarchy/current/theme/colors.toml` live:**
  - Read `background`, `foreground`, `accent`, and palette colors (falling back gracefully when absent).
  - Re-arm the `QFileSystemWatcher` on every change, because Omarchy theme switches swap symlinks and replace files.
  - Derive subtle surface/border/code-block/blockquote tints from `background` and `foreground` (works cleanly for **both dark and light** Omarchy themes — inspect luminance of `background` rather than hardcoding dark-only surface tints).
- **Corners:** Query Hyprland `decoration:rounding` via `hyprctl` (`theme.radius`) for any transient overlays/pills/code-block cards (`Math.min(4, theme.radius)` for small elements).
- **Typography & layout:**
  - Centered reading column with comfortable max width (~72–78ch / ~760–820px) and generous vertical/horizontal padding so text never hugs window edges.
  - Clean sans-serif body (`15–16px` default, `1.55–1.65` line height), clear heading hierarchy (`h1`–`h4`), monospace font for inline code and fenced code blocks, styled blockquotes (`accent` left border), crisp GFM tables, horizontal rules, and task list checkboxes (`☐` / `☑`).
  - Relative local images (`![alt](./path.png)`) resolved relative to the opened Markdown file's directory and constrained to column width.

---

## 5. Core UX & Interaction Details

### A. First-Class Text Selection & Copy (Critical)
The primary reason for this app is being able to read formatted Markdown comfortably and copy parts (or all) of it cleanly without terminal padding artifacts:

- **Cross-block drag selection:** Use a read-only rich text surface inside a `Flickable` — specifically `TextEdit { readOnly: true; selectByMouse: true; textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap }` (with `cursorVisible: false` and `activeFocusOnPress: true`) — so the user can smoothly drag-select across paragraphs, headings, lists, and code blocks and press `Ctrl+C` (or right-click copy).
- **Clean copied output:** Ensure `Ctrl+C` copies clean plain text without strange leading indentation artifacts, and `Ctrl+Shift+C` copies the **raw source Markdown** of the whole document cleanly to the clipboard.
- **Hover-only code-block copy:** When hovering a fenced code block (or via a lightweight interactive block overlay if needed), optionally offer a tiny floating `Copy` pill that copies that code block's raw text — zero visual clutter when not hovered. *(Only implement if it doesn't break seamless cross-block drag selection; cross-block `TextEdit` selection takes priority.)*

### B. Input Modes
1. **CLI file path:** `omaread path/to/file.md` (with `omaread --help` / `omaread --version`).
2. **Stdin:** `cat notes.md | omaread` or `omaread -` (read stdin into memory when `!isatty(STDIN_FILENO)` or arg is `-`, displaying immediately with a clean empty-state hint only if neither file nor stdin was provided).
3. **Drag-and-drop:** Dropping a `.md` file onto the window opens it.
4. **File picker (`Ctrl+O`):** Open via `xdg-desktop-portal` over D-Bus (`org.freedesktop.portal.FileChooser`), never `QFileDialog`, so the backend stays cleanly testable.

### C. Live File Reload
- When viewing a file on disk, watch both the file and its parent directory (`QFileSystemWatcher`) so atomic saves (write-temp + rename, as used by editors and AI agents) are reliably caught and the watcher re-arms.
- Debounce slightly (~50–100 ms) so half-written files aren't parsed mid-save.
- **Preserve scroll position** across reloads (clamped to new `contentHeight`).

### D. Links & Navigation
- Clicking an external link (`http://`, `https://`, `mailto:`) opens it via `QDesktopServices::openUrl`.
- Clicking a relative `.md` link opens that target file in-place and pushes onto an in-memory history stack (`Alt+Left` or `Backspace` goes back; `Alt+Right` goes forward).
- Hovering a link shows a tiny transient URL pill in the bottom corner (disappearing immediately on hover exit).

### E. Minimal Keyboard-First Controls
Keep all shortcuts active via `Shortcut { context: Qt.ApplicationShortcut }`:

| Key | Action |
|---|---|
| `j` / `Down`, `k` / `Up` | Smooth line scroll |
| `Space` / `PgDn`, `Shift+Space` / `PgUp` | Page down / up |
| `g` / `Home`, `G` / `End` | Top / bottom of document |
| `/` or `Ctrl+F` | Toggle floating find pill (`Enter` / `Shift+Enter` next/prev match, `Esc` closes) |
| `Ctrl+C` | Copy selected text |
| `Ctrl+Shift+C` | Copy full raw Markdown source |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom font size in / out / reset |
| `Ctrl+O` | Open Markdown file (via `xdg-desktop-portal`) |
| `Alt+Left` / `Backspace`, `Alt+Right` | Link history back / forward |
| `?` | Toggle minimal shortcuts overlay |
| `Esc` | Dismiss active overlay (`?` or `/`); if none open, quit |
| `q` | Quit immediately |

---

## 6. Testing & Verification

- **`bin/test` (offscreen Qt Test):**
  - `md4c` conversion tests (headings, GFM tables, task lists, fenced code blocks, relative image paths, HTML escaping / safe output).
  - Live reload test with temp directory + atomic rename (`QTemporaryDir` + `QSaveFile`/rename).
  - Theme parser tests against temp `colors.toml` fixtures (dark theme, light theme, missing file fallback).
  - Stdin / CLI loading and navigation history stack tests.
- **Visual verification (headless, without touching the live desktop):**
  - Drive `qrc:/Main.qml` offscreen with `QT_QPA_PLATFORM=offscreen` + `QT_FORCE_STDERR_LOGGING=1` and capture `window->grabWindow()` PNGs (dark theme, light theme, with `?` overlay, with `/` find pill) to verify typography, margins, table borders, and zero QML warnings.
- **Install & launcher check:**
  - Verify `bin/install` (`makepkg -fsi`) cleanly installs `/usr/bin/omaread`, `omaread.desktop` (associated with `text/markdown`), and `omaread.svg` icon.
