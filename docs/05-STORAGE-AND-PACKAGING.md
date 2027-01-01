# 05 — Storage Budget & Cross-Platform Packaging

## 1. Installed Storage Budget (`< 100 MB` Hard Gate)

Both the macOS `.app` bundle (Universal `arm64` + `x86_64`) and the Windows x64 package must stay **strictly under 100 MB** (target: **12–30 MB**).

| Component | macOS Universal (`.app`) | Windows x64 (`.exe` + dir) |
| :--- | :--- | :--- |
| **Blood Engine (`arm64` + `x86_64` / `x64`)** | ~8–18 MB (two stripped slices via `lipo`) | ~4–9 MB (single stripped PE binary) |
| **Platform Shim (`libblood_mac_shim` / `win`)** | ~150 KB | ~150 KB |
| **App Icon & Manifest (`Info.plist` / `.rc`)** | ~300 KB | ~200 KB |
| **Bundled ICU / Skia / OpenSSL / Fonts** | **0 KB** (uses macOS frameworks) | **0 KB** (uses Windows OS APIs) |
| **Total Installed Footprint** | **~9–19 MB** (gate: `< 100 MB`) | **~5–10 MB** (gate: `< 100 MB`) |

---

## 2. Build & Packaging Pipelines

### 2.1 macOS 12+ Universal Binary (`arm64` + `x86_64`)
1. Compile `shim/mac/blood_mac_shim.m` for `arm64` and `x86_64` with `-mmacosx-version-min=12.0 -fobjc-arc -Os`.
2. Compile Blood engine for `aarch64-apple-darwin` and `x86_64-apple-darwin` in `--release` mode.
3. Merge slices with `lipo -create` and verify `lipo -info` reports `x86_64 arm64`.
4. Strip non-essential symbols (`strip -x`), assemble `BloodBrowser.app/Contents/{MacOS,Resources,Info.plist}`, and assert `du -sm BloodBrowser.app < 100`.

### 2.2 Windows x64 (`x86_64-pc-windows-msvc`)
1. Compile `shim/win/blood_win_shim.c` with `clang` / MSVC targeting `x86_64-pc-windows-msvc` (`-Os`).
2. Compile Blood engine for `x86_64-pc-windows-msvc` in `--release` mode.
3. Link against `user32.lib`, `gdi32.lib`, `d3d11.lib`, `dxgi.lib`, `dwrite.lib`, `windowscodecs.lib`, `ws2_32.lib`, `secur32.lib`.
4. Assert output binary size `< 100 MB`.

---

## 3. Runtime Disk Storage Caps

- **HTTP Disk Cache:** Hard-capped (default **64 MB** LRU, user-configurable down to 0 MB).
- **Bookmarks / History / Cookies:** Compact binary/WAL store (`< 5 MB` typical).
- **Private / Ephemeral Tabs:** Zero disk writes enforced by `provide StorageService = EphemeralMemStorage`.
