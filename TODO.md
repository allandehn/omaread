# Roadmap

Planned improvements and open explorations for `omaread`.

## Desktop & File Manager Integration

- Add an option (CLI flag and/or install helper) to register `omaread` as the default Markdown handler (`xdg-mime default omaread.desktop text/markdown text/x-markdown`).
- Test **"Open with…"** integration across Linux file managers, including evaluating `%f` vs `%F` in `pkgbuild/omaread.desktop` and how the 5-window cap behaves when launched from a GUI file manager without a terminal.

## Help Overlay

- Review the layout, visual hierarchy, and content of the `?` Help / Keyboard Shortcuts overlay.
- Document newer interactions cleanly (mouse Back/Forward navigation, start-screen access as history screen 0, and code-block copy / `Shift+Click` raw Markdown copy).

## Settings & Persistent Configuration

- Explore whether an in-app Settings overlay fits the minimal chrome-free design, or whether a user config file (`config.toml` or JSON under `~/.config/omaread/`) is the better fit for options outside Omarchy themes.
- Support persisting launch and reading defaults between sessions, such as:
  - `max-windows` / `all` (multi-file window limit)
  - `no-open` (directory launch behavior)
  - `soft-wraps` / `commonmark` (line-break mode)
  - Other reading preferences (e.g., default zoom factor or column width)
