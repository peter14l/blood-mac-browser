# 06 — Phased Engineering Roadmap

## M0 — Toolchain, Dual-Platform Shim & CI Gate (Current Milestone)
- **Goal:** Working GitHub Actions CI building both `BloodBrowser.app` (macOS 12+ Universal) and `BloodBrowser.exe` (Windows x64), each `< 100 MB`.
- **Deliverables:** `package.blood`, `src/main.blood`, `shim/mac/`, `shim/win/`, `.github/workflows/build.yml`, unit tests passing via `blood test`.

## M1 — Networking, HTML5 & Static CSS
- **Goal:** Fetch real `https://` pages and render static HTML + CSS (Block/Inline, colors, borders, `CoreText`/`DirectWrite` text).
- **Deliverables:** WHATWG URL parser, Blood HTTP/1.1+2 over `nw_connection` / `Schannel`, HTML5 tokenizer/tree-builder, CSS3 parser/cascade, basic `DisplayList` -> Metal/D3D11 compositor.

## M2 — Modern Layout & Interactive Chrome
- **Goal:** Flexbox, CSS Grid, `ImageIO`/`WIC` image decoding, scrolling, hit-testing, multi-tab UI, bookmarks/history, and Private Tab mode.

## M3 — Pure Blood JS Bytecode VM & DOM Bindings
- **Goal:** Custom `JsHeap` tracing GC, ES202x bytecode VM, `EventTarget`/DOM bindings, `fetch()`, `setTimeout`, `requestAnimationFrame`.

## M4 — Full Modern Web & WebAssembly
- **Goal:** Complete ES202x standard library (Modules, `Proxy`, `Intl` via OS, `async/await`), pure Blood `.wasm` interpreter, CSS animations/transforms, Canvas 2D / WebGL.

## M5 — Phase-2 JIT & Release Hardening
- **Goal:** Baseline `arm64` & `x86_64` JIT for JS/Wasm, WPT (Web Platform Tests) conformance suite, fuzzing of HTML/CSS/HTTP/JS parsers, notarized macOS Universal `.dmg` & signed Windows installer (`< 100 MB`).
