# 04 — Pure Blood JS & WebAssembly Engine

## 1. Design Philosophy

Because Blood has **no built-in garbage collector** and enforces **compile-time memory safety without lifetime annotations**, BloodBrowser implements its own **per-tab ES202x bytecode VM + custom tracing GC** in pure Blood (`src/js/`), plus a **pure Blood WebAssembly runtime** (`src/wasm/`).

---

## 2. JavaScript Engine (`src/js/`)

### 2.1 Pipeline
```text
UTF-8 Source -> Lexer -> Pratt/Recursive-Descent Parser -> AST (Tab JsArena)
  -> Bytecode Compiler (Register/Stack IR + Inline Caches) -> Bytecode VM
  -> (Phase 2) Baseline / Optimizing JIT (arm64 & x86_64)
```

### 2.2 NaN-Boxed `JsValue`
- 64-bit NaN-boxed representation (`u64`):
  - `f64` numbers (unboxed)
  - Tagged `i32`, `bool`, `null`, `undefined`, `Symbol`
  - `GcHandle(u32)` index into the tab's `JsHeap` (objects, arrays, strings, closures, `ArrayBuffer`s)

### 2.3 Custom Tracing GC (Per-Tab `JsHeap`)
- **Why handles (`GcHandle`) instead of raw pointers:** Fits Blood's ownership model cleanly without `unsafe` pointer graphs.
- **Collection strategy:**
  - **Generational Nursery + Mark-Sweep Old Gen:** Bump-allocated young nursery for short-lived closures/iterators; tri-color incremental mark-sweep for long-lived DOM-linked objects.
  - **DOM Wrapper Integration:** `JsHeap` traces `DomWrapper` handles and coordinates with `DomArena` ref-bits so detached DOM subtrees referenced by JS closures stay alive while unreachable DOM+JS cycles are collected.

### 2.4 Event Loop & Web APIs
- Microtask queue (`Promise.then`, `queueMicrotask`, `MutationObserver`) drained after every script/callback turn.
- Macrotask queue (`setTimeout`, `requestAnimationFrame` synced to `CADisplayLink`/`DXGI`, `fetch` completions).

---

## 3. WebAssembly Runtime (`src/wasm/`)

- **Phase 1 (M3–M4):** Pure Blood `.wasm` binary decoder, validator, and register-based interpreter with bounds-checked linear memory (`Vec<u8>` guard-paged or masked).
- **Phase 2 (M4–M5):** Compile hot Wasm functions alongside hot JS functions to native `arm64` / `x86_64` machine code.

---

## 4. Phase-2 JIT Strategy (Optional Accelerator)

- Bytecode VM + Inline Caches (ICs) first: ensures full ES202x correctness and fast startup with tiny binary size.
- Later, add a lightweight template/baseline JIT emitter in Blood (`src/js/jit_arm64.blood` and `src/js/jit_x86_64.blood`), using platform-specific W^X (`pthread_jit_write_protect_np` on macOS Apple Silicon, `VirtualProtect` on Windows).
