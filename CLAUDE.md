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
  methods) are copied by hand in `build-appimage.sh`; new runtime-loaded plugins must be added
  there. The AppRun hook pins `QT_PLUGIN_PATH`/`QML_IMPORT_PATH` to the bundle.
- Flatpak: `packaging/flatpak/`, runtime `org.kde.Platform` 6.11 (already ships Kirigami,
  Kirigami Addons, qqc2-desktop-style, Breeze).
- CI (`.github/workflows/build.yml`) builds both on every push and replaces the `continuous`
  pre-release on `main`.
- Dependencies added to CMake must also be added to `install-deps.sh` (neon package names) and,
  if not in the KDE runtime, as a Flatpak module.

## Testing

The development machine runs Plasma on Wayland (Nobara). Test the AppImage there, not only the
dev build.
