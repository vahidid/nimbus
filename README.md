<div align="center">
  <img src="assets/logo.png" alt="Nimbus Logo" width="140" />

  <h1>Nimbus</h1>

  <p>
    <strong>Native macOS Liquid Glass Cloud File Manager</strong><br />
    Unify Google Drive, Telegram Cloud Storage, and your Local Vault in one fast GPU-accelerated app written in <strong>Blood</strong>.
  </p>

  <p>
    <img src="https://img.shields.io/badge/Blood-0.0.28-6366f1?style=flat-square" alt="Blood 0.0.28" />
    <img src="https://img.shields.io/badge/Platform-macOS%20Apple%20Silicon-0ea5e9?style=flat-square" alt="macOS Apple Silicon" />
    <img src="https://img.shields.io/badge/Renderer-Metal%20GPU-a855f7?style=flat-square" alt="Metal GPU" />
    <img src="https://img.shields.io/badge/License-MIT-22c55e?style=flat-square" alt="MIT License" />
  </p>
</div>

---

## Features

- **macOS Tahoe Liquid Glass UI** — Native Metal GPU interface built with `pkg/ui` (`ui.Glass.Surface`, `ui.GlassRim`, vibrant translucent sidebar, dark & light themes, animated storage donut, and Squircle cards).
- **Google Drive API v3** — Direct HTTPS over **AWS-LC TLS 1.3** (`tls.awslc`), non-blocking loopback OAuth 2.0 sign-in with instant cancellation, folder browsing, automatic token refresh, and **512 KiB chunked resumable uploads** with live progress telemetry (`%`, `MB/s`, `done / total`, `ETA`).
- **Telegram Cloud Storage (Dual Mode)** —
  - **Bot Storage (Instant):** Store files in a private Telegram channel or chat via `@BotFather` with automatic **18 MiB chunking**, progress callbacks, download, and deletion.
  - **Personal Account (MTProto via TDLib):** Native FFI bridge (`native/td_shim.c` + `libtdjson.dylib`) to sync Saved Messages directly from your personal account.
- **Local SQLite VFS & Fuzzy Search** — Fast indexed virtual filesystem (`bsqlite`) combining remote and local items with instant fuzzy search (`fuzzy`), starring, breadcrumbs, and folder hierarchies.
- **Multi-Format Previews** — Inline image thumbnails (`image`), PDF text extraction (`pdf`), syntax-styled text/code preview, and one-click macOS QuickLook.
- **Embedded Local WebDAV Drive** — Built-in non-blocking HTTP/1.1 WebDAV server on `http://127.0.0.1:47890` so you can browse and mount Nimbus directly in Finder.

## Architecture

| Module | Responsibility |
| --- | --- |
| `main.blood` | `ui.app.Runner` event loop, background workers (`backend_worker`, `td_pump_worker`, `oauth_worker`), GPU texture lifecycle, and `--diagnose-gdrive` CLI check |
| `view.blood` | Liquid Glass UI layout, sidebar, Grid/List browser, Inspector preview panel, floating Live Transfer Dock, and Telegram/Google Drive modals |
| `model.blood` | Domain models, state & messages, speed/ETA formatters, transfer dock lifecycle, and `oauth.local.json` / env config loader |
| `vfs.blood` | SQLite (`bsqlite`) schema, folders/files CRUD, settings storage, fuzzy search, and WebDAV path resolution |
| `gdrive.blood` | Google Drive API v3 client, OAuth loopback listener with non-blocking cancellation, and chunked resumable uploads |
| `tg_bot.blood` | Telegram Bot API storage backend with multipart upload and 18 MiB auto-chunking |
| `telegram.blood` | TDLib JSON command builders, update/history parsers, and `TdTransport` FFI wrapper |
| `native/td_shim.c` | Minimal C shim wrapping `td_create_client_id`, `td_send`, `td_receive`, and `td_execute` |
| `preview.blood` | Image decoding/resampling, brand logo loader, PDF excerpt extraction, and QuickLook/Finder helpers |
| `webdav.blood` | Embedded non-blocking HTTP/1.1 WebDAV server (`OPTIONS`, `PROPFIND`, `GET`, `HEAD`, `MKCOL`, `PUT`, `DELETE`) |
| `nimbus_tests.blood` | Unit, stubbed HTTP, OAuth cancellation, logo decode, and headless `ui.lint_layout` tests |

## Prerequisites

- **macOS (Apple Silicon / arm64)**
- **Blood toolchain** `v0.0.28` ([`anomalyco/blood`](https://github.com/anomalyco/blood))
- **TDLib** (for optional Personal Account MTProto support):
  ```bash
  brew install tdlib
  ```

## Quick Start

1. **Clone the repository:**
   ```bash
   git clone https://github.com/vahidid/nimbus.git
   cd nimbus
   ```

2. **Configure Google Drive OAuth (optional):**
   Copy the template and fill in your Google Cloud Desktop OAuth client credentials (never commit `oauth.local.json` — it is already in `.gitignore`):
   ```bash
   cp oauth.example.json oauth.local.json
   ```
   Alternatively, pass credentials via environment variables:
   ```bash
   export NIMBUS_GD_CLIENT_ID="your-client-id.apps.googleusercontent.com"
   export NIMBUS_GD_CLIENT_SECRET="your-client-secret"
   ```

3. **Run checks and tests:**
   ```bash
   blood check
   blood test
   ```

4. **Build and launch:**
   ```bash
   blood build -o ./nimbus
   ./nimbus
   ```

5. **Diagnose Google Drive TLS/OAuth connectivity (optional):**
   ```bash
   ./nimbus --diagnose-gdrive
   ```

## Mounting in Finder (WebDAV)

1. Toggle **WebDAV Drive** on in the Nimbus sidebar.
2. Open **Finder** and press **`Cmd + K`** (*Connect to Server*).
3. Enter `http://127.0.0.1:47890` and click **Connect**.

## Security & Local Data

All local credentials and runtime artifacts are strictly excluded from git via `.gitignore`:

- `oauth.local.json` & `.env` — your Google OAuth client credentials
- `nimbus.db` — local VFS database and session tokens (stored in SQLite to avoid unsigned Keychain ACL hangs during local dev)
- `nimbus_vault/` — locally cached files
- `nimbus_tdlib/` — local TDLib session database & files

## Roadmap

- [ ] Complete Telegram personal app submission (`my.telegram.org`) & end-to-end TDLib Saved Messages walkthrough
- [ ] Optional macOS `.app` bundle packaging with `.icns` icon and code signing
- [ ] Resumable pause/resume queue persistence across restarts
- [ ] Native drag-and-drop uploads directly onto folders

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Vahid Hasani.
