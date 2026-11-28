![omaread](docs/screenshot.png)

# omaread

A fast, minimal, read-only Markdown viewer built for [Omarchy](https://omarchy.org). Opens a local `.md` file or piped `stdin` into a calm, centered reading column with zero persistent UI chrome, live Omarchy theme tracking (dark and light), and full syntax highlighting across 350+ languages.

## Highlights

- **Zero chrome, centered column:** Plain themed canvas with a ~760px centered reading column, generous breathing room, mouse/wheel forwarding across the margins, and an auto-fading scrollbar.
- **Native speed & low footprint:** Written in C++17 with Qt6 Widgets, `md4c`, and KDE Frameworks `KSyntaxHighlighting` — no QML/JavaScript engine, no Chromium/WebEngine.
- **Live Omarchy integration:** Watches `~/.local/state/omarchy/current/theme/colors.toml`, `~/.local/state/omarchy/current/theme/shell.toml`, `hyprctl` window rounding, and `~/.config/omarchy/language` for live theme, tooltip, corner, and language updates.
- **Live file reload:** Watches both the opened file and its parent directory to catch atomic editor/agent saves while preserving scroll position.
- **Hardened renderer:** Parses Markdown directly via `md4c` callbacks into `QTextDocument` with raw HTML stripped, remote image loading blocked, local image dimensions/paths validated, and link schemes strictly allowlisted.
- **First-class copy & find:** Drag-select cleanly across headings, prose, lists, tables, and code blocks (`Ctrl+C`), copy any code block with its always-visible copy icon (`Click` for code, `Shift+Click` for fenced raw Markdown), copy the full document source (`Ctrl+Shift+C`), or search in-document (`/`).
- **Start screen & multi-file windows:** Launches cleanly to an interactive start screen (also reachable as screen 0 in history), and opens multiple passed or dropped files as separate windows — capped at 5 by default (override CLI launches with `--max-windows <n>` or `--all`, and see skipped filenames in a dismissible overlay on large drops).

## Keyboard Shortcuts

| Key | Action |
|---|---|
| `j` / `Down`, `k` / `Up` | Smooth line scroll |
| `Space` / `PgDn`, `Shift+Space` / `PgUp` | Page down / up |
| `g` / `Home`, `G` / `End` | Jump to top / bottom |
| `/` or `Ctrl+F` | Toggle floating find pill (`Enter` / `Shift+Enter` next/prev) |
| `Ctrl+C` | Copy clean selected text |
| Code block icon / `Shift+Click` | Copy code block / copy fenced raw Markdown |
| `Ctrl+Shift+C` | Copy full raw Markdown source |
| `Ctrl+V` (`Super+V`) | Open Markdown file path or raw Markdown from clipboard |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom font sizes in / out / reset (keeps 760px column width) |
| `Ctrl+O` | Open Markdown file (`xdg-desktop-portal`) |
| `Alt+Left` / `Backspace` / Mouse Back, `Alt+Right` / Mouse Forward | Navigate history (back to start screen and forward) |
| `?` | Toggle keyboard shortcuts overlay |
| `Esc` | Dismiss active overlay (`?`, `/`, or notice), or quit |
| `q` | Quit immediately |

## Languages

Ships live-switching UI translations (`~/.config/omarchy/language`) and `.desktop` metadata for English (`en`), Danish (`da`), German (`de`), Spanish (`es`), Simplified Chinese (`zh-CN`), and Japanese (`ja`).

## Build, Test & Install

Dependencies: `qt6-base`, `qt6-svg`, `qt6-wayland`, `md4c`, `syntax-highlighting`, `xdg-desktop-portal`.

```sh
# Build ./build/omaread
./bin/build

# Run offscreen unit & security tests
./bin/test
./bin/test --asan

# Install system package (/usr/bin/omaread, .desktop, icon)
./bin/install
```

Usage:

```sh
omaread README.md
omaread a.md b.md c.md        # Open up to 5 windows (override with --max-windows <n> or --all)
omaread --max-windows 8 *.md   # Raise the multi-window cap for a single launch
omaread ~/Notes                # Open file picker directly in ~/Notes
omaread ~/Notes --no-open      # Start in ~/Notes without opening picker immediately
omaread --clipboard            # Open file path or Markdown from clipboard (Super+V / Ctrl+V)
omaread --commonmark doc.md    # Collapse single newlines instead of hard breaks (--soft-wraps)
cat notes.md | omaread
omaread -
```

## License

MIT — see [LICENSE](LICENSE).
