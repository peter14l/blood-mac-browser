# BloodBrowser — Lightweight macOS & Windows Browser & Engine Specification

**Target Platforms:** macOS 12+ Universal Binary (`arm64` + `x86_64`) & Windows 10/11 (`x86_64`)  
**Language:** Blood (`anomalyco/blood`, pre-alpha) + thin native OS FFI shims (`shim/mac/`, `shim/win/`)  
**Storage Budget:** `< 100 MB` installed app (target: **12–30 MB** macOS, **5–15 MB** Windows)  
**Web Compatibility Goal:** Full modern web (HTML5, modern CSS, ES202x JavaScript, WebAssembly), delivered via a phased milestone roadmap.

---

## 1. Feasibility Assessment

Building both a browser and its rendering/JS engine in Blood specifically for macOS is **technically feasible**, provided the architecture respects three realities:

1. **Blood's Strengths Fit Engine Work:**
   - Compiles natively via LLVM to `aarch64-apple-darwin` and `x86_64-apple-darwin` (combinable into a macOS Universal Binary using `lipo`).
   - **No runtime garbage collector** and **compile-time memory safety without lifetime annotations**, making it well-suited for deterministic DOM/layout arenas and a custom JS tracing GC.
   - **Typed algebraic effects (`needs` / `provide`)** allow clean capability isolation (filesystem, network, clock, GPU) and deterministic headless testing by swapping real OS services for in-memory mocks.
   - **First-class C FFI** (`ffi` block in `package.blood` + `extern service` declarations) enables direct integration with macOS frameworks.

2. **Why `< 100 MB` Storage Is Achievable:**
   - Chromium/Electron bundles exceed 200–400 MB because they ship V8, Blink, Skia, ICU, BoringSSL, FFmpeg, and ANGLE.
   - By delegating **TLS 1.3**, **windowing**, **font shaping**, **image decoding**, and **GPU compositing** to built-in macOS system frameworks (`Network.framework`, `AppKit`, `CoreText`, `ImageIO`, `Metal`), the `.app` bundle ships only the compiled Blood engine, a thin ObjC/C shim, and minimal UI resources.

3. **The Real Bottleneck — Full Modern Web Scope:**
   - A spec-compliant HTML5 + CSS + ES202x + Wasm + Web APIs engine is a multi-year effort, and Blood itself is currently **pre-alpha** (compiler/stdlib APIs may evolve).
   - This specification therefore defines a **clean modular architecture** and a **phased milestone roadmap** so you can ship a usable, ultra-lightweight browser early (M0–M2) while progressively expanding toward full modern web compatibility (M3–M5).

---

## 2. Settled Design Decisions

| Dimension | Decision |
| :--- | :--- |
| **Web Compatibility** | Full modern web (HTML5, CSS, ES202x JS, Wasm) via phased milestones |
| **Installed Storage** | `< 100 MB` `.app` bundle (aiming for 12–30 MB universal) |
| **Blood vs. macOS Boundary** | Pure Blood for engine + browser state; macOS frameworks for TLS, windowing, fonts, images, GPU |
| **macOS Target** | Universal binary (`arm64` + `x86_64`) targeting macOS 12+ |
| **JS & Wasm Engine** | Pure Blood bytecode VM + custom tracing GC first; `arm64`/`x86_64` JIT later |
| **Rendering & Compositor** | Blood display-list engine + Metal (`CAMetalLayer`) GPU compositor via thin ObjC/C shim |
| **Process Model** | Single-process with per-tab isolated Blood heaps/arenas & effect sandboxing |
| **Browser UI (Chrome)** | Native AppKit (`NSWindow`, tabs, address bar, menus) driven by Blood |
| **Networking** | Hybrid: Blood HTTP/1.1+2 parser & cache over macOS `Network.framework` (`nw_connection`) TLS |
| **Local Storage & Privacy** | Lightweight persistent store (bookmarks, history, cookies, capped disk cache) + Ephemeral/Private tabs |

---

## 3. Specification Index

- [01-ARCHITECTURE.md](./01-ARCHITECTURE.md) — System architecture, per-tab arena isolation, algebraic effect sandboxing, rendering pipeline, and event loop.
- [02-MODULE-CONTRACTS.md](./02-MODULE-CONTRACTS.md) — Pure Blood package/module layout, service traits (`needs`/`provide`), and internal engine interfaces.
- [03-FFI-SHIM-DESIGN.md](./03-FFI-SHIM-DESIGN.md) — Thin C/Objective-C shim contracts for AppKit, Metal, CoreText, ImageIO, and `Network.framework`.
- [04-JS-WASM-ENGINE.md](./04-JS-WASM-ENGINE.md) — Pure Blood ES202x bytecode VM, custom tracing GC, Wasm runtime, and Phase-2 JIT design.
- [05-STORAGE-AND-PACKAGING.md](./05-STORAGE-AND-PACKAGING.md) — `< 100 MB` storage budget, universal `lipo` build pipeline, `.app` bundle layout, and disk cache caps.
- [06-ROADMAP.md](./06-ROADMAP.md) — Milestone-by-milestone implementation plan (M0 through M5) with verification gates.
