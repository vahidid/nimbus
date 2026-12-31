<div align="center">
  <img src="assets/logo.png" alt="Nimbus Logo" width="128" />

  <h1>Nimbus 2000</h1>

  <p>
    <strong>Wizarding Cloud Vault — Native Cross-Platform File Manager</strong><br />
    Unify <em>Owl Post</em> (Telegram), <em>Gringotts</em> (Google Drive), and the <em>Room of Requirement</em> (Local SQLite Vault) in one fast GPU-accelerated app written in <strong>Blood</strong>.
  </p>

  <img src="assets/art/hogwarts_banner.png" alt="Hogwarts Midnight Banner" width="760" />

  <p>
    <img src="https://img.shields.io/badge/Blood-0.0.28-6366f1?style=flat-square" alt="Blood 0.0.28" />
    <img src="https://img.shields.io/badge/Platforms-macOS%20%7C%20Linux%20%7C%20Windows%20%7C%20Android-0ea5e9?style=flat-square" alt="Cross-Platform" />
    <img src="https://img.shields.io/badge/Renderer-Metal%20%7C%20Vulkan%20%7C%20D3D12-a855f7?style=flat-square" alt="GPU Renderer" />
    <img src="https://img.shields.io/badge/License-MIT-22c55e?style=flat-square" alt="MIT License" />
  </p>
</div>

---

## Downloads & Installers

Prebuilt installers are generated automatically via **GitHub Actions** on every version tag (`v*`) — check the **[Releases](https://github.com/vahidid/nimbus/releases)** page:

| Platform | Package | Notes |
| --- | --- | --- |
| **macOS (Apple Silicon)** | `Nimbus-<ver>-macos-arm64.dmg` / `.zip` | Drag `Nimbus.app` into `/Applications` |
| **Linux (x86_64)** | `Nimbus-<ver>-linux-x86_64.deb` / `.tar.gz` | `sudo dpkg -i Nimbus-*.deb` or run `./install.sh` |
| **Windows (x86_64)** | `Nimbus-<ver>-windows-x86_64-setup.exe` / `.zip` | Inno Setup installer (no admin required) |
| **Android (arm64-v8a)** | `Nimbus-<ver>-android-arm64.apk` | Full **Nimbus 2000** NativeActivity Vulkan app (Owl Post, Gringotts, Local Vault, Previews, Device Upload) |

> **macOS note:** Release builds are ad-hoc signed. If Gatekeeper blocks first launch, run:
> `xattr -dr com.apple.quarantine /Applications/Nimbus.app`

---

## Features

- **Harry Potter ("Nimbus 2000") Dual Theme** — Switch instantly between **Hogwarts Midnight** (obsidian-plum, burnished antique gold, Deathly Hallows Vault Ledger donut, Hogwarts House accents) and **Marauder's Parchment** (`Lumos` warm aged scroll light mode).
- **Bespoke Transparent Illustrations** — Custom generated artwork bundled across all platforms:
  - <img src="assets/logo.png" width="22" align="absmiddle" /> **Nimbus 2000 & Golden Snitch** transparent brand emblem (`assets/logo.png` + `.icns` / `.ico` / Linux PNGs / Android mipmaps)
  - <img src="assets/art/owl_post.png" width="22" align="absmiddle" /> **Owl Post** Snowy Owl with crimson-sealed scroll (empty vault illustration)
  - <img src="assets/art/gringotts_vault.png" width="22" align="absmiddle" /> **Gringotts Vault Door** with winged golden key (Pensieve Inspector illustration)
  - **Hogwarts Great Hall Midnight Banner** (atmospheric workspace header)
- **Liquid Glass GPU UI** — Native GPU interface built with `pkg/ui` (Metal on macOS, Wayland/X11 + Vulkan/wgpu on Linux, Win32 + D3D12 on Windows, Vulkan `NativeActivity` on Android).
- **Google Drive API v3** — Direct HTTPS over **AWS-LC TLS 1.3** (`tls.awslc`), non-blocking loopback OAuth 2.0 sign-in with instant cancellation, folder browsing, automatic token refresh, and **512 KiB chunked resumable uploads** with live progress telemetry (`%`, `MB/s`, `done / total`, `ETA`).
- **Telegram Cloud Storage (Dual Mode)** —
  - **Bot Storage (Instant):** Store files in a private Telegram channel or chat via `@BotFather` with automatic **18 MiB chunking**, progress callbacks, download, and deletion.
  - **Personal Account (MTProto via TDLib):** Runtime dynamic loader (`native/td_shim.c` via `dlopen`/`LoadLibraryA`) — builds cleanly on macOS, Linux, and Windows even when TDLib isn't installed! Install `libtdjson` anytime to enable Saved Messages sync.
- **Local SQLite VFS & Fuzzy Search** — Fast indexed virtual filesystem (`bsqlite`) combining remote and local items with instant fuzzy search (`fuzzy`), starring, breadcrumbs, and folder hierarchies.
- **Multi-Format Previews** — Inline image thumbnails (`image`), PDF text extraction (`pdf`), syntax-styled text/code preview, and native open/QuickLook (`open` / `xdg-open` / `cmd start`).
- **Embedded Local WebDAV Drive** — Built-in non-blocking HTTP/1.1 WebDAV server on `http://127.0.0.1:47890` so you can browse and mount Nimbus directly in Finder / Explorer / Nautilus.

## Architecture

| Path | Responsibility |
| --- | --- |
| `main.blood` | `ui.app.Runner` event loop, background workers, GPU texture lifecycle, OS fallbacks, and `--diagnose-gdrive` |
| `view.blood` | Liquid Glass UI layout, sidebar, Grid/List browser, Inspector preview panel, Live Transfer Dock, and modals |
| `model.blood` | Domain models, OS-standard data/asset directory resolution, speed/ETA formatters, and OAuth config loader |
| `vfs.blood` | SQLite (`bsqlite`) schema, folders/files CRUD, settings storage, fuzzy search, and WebDAV path resolution |
| `gdrive.blood` | Google Drive API v3 client, OAuth loopback listener with non-blocking cancellation, and chunked resumable uploads |
| `tg_bot.blood` | Telegram Bot API storage backend with multipart upload and 18 MiB auto-chunking |
| `telegram.blood` | TDLib JSON command builders, update/history parsers, and `TdTransport` FFI wrapper |
| `native/td_shim.c` | Cross-platform runtime loader (`dlopen`/`LoadLibraryA`) for `libtdjson` / `tdjson.dll` |
| `preview.blood` | Image decoding/resampling, brand logo loader, PDF excerpt extraction, Linux `zenity`/`kdialog` pickers, and `open_external` |
| `webdav.blood` | Embedded non-blocking HTTP/1.1 WebDAV server |
| `android/` | NativeActivity Vulkan Android sub-package (`package.blood`, `main.blood`, `AndroidManifest.xml`) |
| `packaging/` | Icon generator (`make_icons.py`) and installer builders for macOS, Linux, Windows, and Android |
| `.github/workflows/` | Automated `ci.yml` and multi-platform `release.yml` workflows |

## Prerequisites

- **Blood toolchain** `v0.0.28` ([`anomalyco/blood`](https://github.com/anomalyco/blood))
- **macOS:** Xcode Command Line Tools 16.3+ (optional: `brew install tdlib` for Personal Telegram sync)
- **Linux:** Clang 19+, `lld`, development packages for Wayland, XCB, xkbcommon, FreeType, HarfBuzz, Fontconfig, DBus, plus `wgpu-native` v29 (and optional `zenity`/`kdialog` for native file dialogs)
- **Windows:** Clang 16+, MSVC C++ Build Tools, Windows SDK (optional: Inno Setup 6 for `setup.exe`)
- **Android:** Android NDK + Android SDK build-tools (`aapt2`, `zipalign`, `apksigner`)

## Quick Start (Build from Source)

1. **Clone the repository:**
   ```bash
   git clone https://github.com/vahidid/nimbus.git
   cd nimbus
   ```

2. **Configure Google Drive OAuth (optional):**
   Copy the template and fill in your Google Cloud Desktop OAuth client credentials (never commit `oauth.local.json` — it is in `.gitignore`):
   ```bash
   cp oauth.example.json oauth.local.json
   ```
   When running an installed app bundle, Nimbus also searches OS app data directories (`~/Library/Application Support/Nimbus`, `~/.local/share/nimbus`, `%APPDATA%\Nimbus`) and environment variables (`NIMBUS_GD_CLIENT_ID`, `NIMBUS_GD_CLIENT_SECRET`).

3. **Run checks, tests & build:**
   ```bash
   blood check
   blood test
   blood build -o ./nimbus
   ./nimbus
   ```

4. **Build Installers Locally:**
   ```bash
   # macOS (.app, .dmg, .zip)
   bash packaging/package_macos.sh 0.2.0 ./nimbus

   # Linux (.deb, .tar.gz)
   bash packaging/package_linux.sh 0.2.0 ./nimbus

   # Windows (setup.exe, .zip)
   pwsh packaging/package_windows.ps1 -Version 0.2.0 -Binary .\nimbus.exe

   # Android (arm64 .apk)
   bash packaging/build_android.sh 0.2.0
   ```

5. **Regenerate Platform Icons:**
   ```bash
   python3 packaging/make_icons.py --from-transparent assets/logo.png
   ```

## Mounting via WebDAV

1. Toggle **WebDAV Drive** on in the Nimbus sidebar.
2. Connect to `http://127.0.0.1:47890`:
   - **macOS Finder:** `Cmd + K`
   - **Linux Files/Dolphin:** `dav://127.0.0.1:47890`
   - **Windows Explorer:** *Map network drive* → `http://127.0.0.1:47890`

## Security & Local Data

All local credentials and runtime artifacts are strictly excluded from git via `.gitignore`:

- `oauth.local.json` & `.env` — your Google OAuth client credentials
- `nimbus.db` — local VFS database and session tokens
- `nimbus_vault/` & `nimbus_tdlib/` — locally cached files and TDLib session data
- `dist/` & `build/` — packaged installers and intermediate artifacts

## Roadmap

- [ ] Complete Telegram personal app submission (`my.telegram.org`) & end-to-end TDLib Saved Messages walkthrough
- [x] Full Google Drive / Telegram Bot sync, previews & device uploads inside the Android Vulkan mobile app
- [ ] Signed/notarized macOS `.dmg` and Windows Authenticode installer
- [ ] Resumable pause/resume queue persistence across restarts

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Vahid Hasani.
