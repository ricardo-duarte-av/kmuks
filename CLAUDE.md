# kmuks

Native Linux (KDE Plasma) client for gomuks. C++20, Qt 6, Kirigami. App ID `pt.aguiarvieira.kmuks`.
Licence GPL-3.0-or-later (kept compatible with gomuks' AGPL-3.0 for a future embedded mode).

## Scope and decisions

- **Remote only for now**: talks to a running gomuks over HTTP like xmuks does
  (`GET /_gomuks/sse` JSON-lines stream with resume, `POST /_gomuks/exec/{command}`,
  `/_gomuks/media/...`). Embedding gomuks through `pkg/ffi` comes later: keep the transport
  behind an interface.
- **Feature parity with xmuks** (`../xmuks`, Android/Kotlin) where possible; port its designs
  (connection state machine, resume store, outbox, notification logic), not its code.
- **Calls are the very last thing.**
- gomuks source: `../gomuks` (the user's fork).

## Packaging

- AppImage: `packaging/appimage/` builds in Ubuntu 24.04 + KDE neon archive with linuxdeploy.
  Plugins loaded by name at runtime (Wayland, styles, Kirigami platform, icon engine, input
  methods, TLS, the Qt Multimedia FFmpeg backend) are copied by hand in `build-appimage.sh`; new
  runtime-loaded plugins must be added there. The AppRun hook pins `QT_PLUGIN_PATH`/`QML_IMPORT_PATH` to the bundle.
- Flatpak: `packaging/flatpak/`, runtime `org.kde.Platform` 6.11 (already ships Kirigami,
  Kirigami Addons, qqc2-desktop-style, Breeze).
- CI (`.github/workflows/build.yml`) builds both on every push and replaces the `continuous`
  pre-release on `main`.
- Dependencies added to CMake must also be added to `install-deps.sh` (neon package names) and,
  if not in the KDE runtime, as a Flatpak module.

## Layout

- `src/core/`: `kmukscore` static library, no UI: auth/session (`GomuksHttp`), `ExecClient`
  (`/exec`, txn envelope), `GomuksConnection` (SSE on a worker thread, HTTP/1.1 only as Qt loses
  dead HTTP/2 streams silently: resume, backoff, watchdog, acks), `AccountStore` (applies frames on the GUI thread, emits fine-grained signals),
  wire types in `Protocol.h`. Unit-tested in `autotests/` (incl. a fake gomuks over QTcpServer).
- `src/app/`: QML-facing classes (`AccountManager` singleton, `Account`, models, image provider).
- `src/qml/`: Kirigami pages.

## Testing

The development machine runs Plasma on Wayland (Nobara). No devel packages are installed on the
host: build and test in the container.

- `tools/build-in-container.sh` builds and runs ctest; `... appimage` builds the AppImage.
- `tools/testenv/up.sh` starts a local Synapse (Podman) + gomuks (built from `../gomuks`) on
  127.0.0.1:29325, logged in and verified as @alice:localhost, seeded with rooms. Login
  alice/alicepass. `down.sh [--purge]`.
- Drive the running app with `tools/a11y.py` (AT-SPI; start kmuks with
  `QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1`). Run it with a scratch `XDG_CONFIG_HOME`.
- Screenshots: KWin stops repainting covered windows, so screen captures go stale. Start kmuks
  with `KMUKS_DEV_GRAB=<dir>` and `touch <dir>/request`: it renders itself to `<dir>/window.png`.
  The same hook takes `<dir>/wheel` ("x y steps", scrolls), `<dir>/drag` ("x1 y1 x2 y2", also a click), `<dir>/rightclick` ("x y"),
  `<dir>/type` (types into the focused item; `\n` Return, `\t` Tab, `\e` Escape, `\d` Down, `\z` Ctrl+Z) and
  `<dir>/sendfile` ("<room ID> <path>", sends a file without the file dialog; more paths, one per line,
  send one gallery; `voice:<path>` sends a voice message, `spoiler:<path>` hides the media, one message each), `<dir>/open` ("<account index> <room ID> [event ID]", what opening a
  notification does) and `<dir>/hide` (hides the window, as closing it to the tray does). Dev runs (`KMUKS_DEV_GRAB` set) don't take the single-instance lock.
- `QT_LOGGING_RULES=kmuks.exec.debug=true` logs every gomuks command with its time and answer size:
  the quickest way to see what an action costs.
- The AppImage's process is named `AppRun.wrapped`; kmuks is single-instance (a second launch
  just activates the first and exits).

## Look

The main window has its own style; dialogs, menus and settings pages stay stock Kirigami.

- Rounded `Panel`s float on a tinted backdrop: shade and space instead of separators and toolbar
  strips. Sizes, tints and helpers are in `src/qml/Style.qml`; rows use `RowBackground`.
- Every colour comes from `Kirigami.Theme` (rooms' tints and names' colours aside), every size from
  `Kirigami.Units`. Check light and dark.
- Panels don't clip to their corners: pages in them have no background (`background: null`), and
  content stays `Style.rowInset` away from the edge.
- `MessageDelegate` draws both message styles (`AppSettings.messageStyle`): widths come from
  `contentMaxWidth`, and what's in a bubble must have an implicit width that doesn't depend on it.
- Small text: `Style.smallFont`, not `Kirigami.Theme.smallFont` (wrong in the AppImage, see there).
- The desktop style sets each padding of a `QQC2.Control` by itself: `padding: 0` alone does nothing.
