# 01 — System Architecture

## 1. High-Level Topology

BloodBrowser uses a **single-process, multi-arena architecture** written primarily in Blood, paired with a thin Objective-C/C FFI shim (`libblood_mac_shim.a`) that bridges to macOS 12+ system frameworks.

```text
+-----------------------------------------------------------------------+
|                         macOS AppKit Shell                            |
|   NSWindow / Toolbar / Tabs / Address Bar / Menus / CAMetalLayer      |
+-----------------------------------+-----------------------------------+
                                    | C ABI (blood_mac_shim.h)
+-----------------------------------v-----------------------------------+
|                      Blood Browser Coordinator                        |
|  Tab Manager | Navigation | History/Bookmarks | Cookie Jar | DiskCache|
+-----------------------------------+-----------------------------------+
                                    | Per-Tab Isolated Arena + Effects
        +---------------------------+---------------------------+
        |                                                       |
+-------v-----------------------+       +-----------------------v-------+
|         Tab Context A         |       |    Tab Context B (Private)    |
|  - Dedicated Arena Allocator  |       |  - Dedicated Arena Allocator  |
|  - HTML5 Parser & DOM Tree    |       |  - Ephemeral MemStorage/Cache |
|  - CSS Cascade & Layout Tree  |       |  - HTML5 / CSS / Layout       |
|  - Display List Builder       |       |  - Display List Builder       |
|  - JS Bytecode VM + TracingGC |       |  - JS Bytecode VM + TracingGC |
+-------+-----------------------+       +-------+-----------------------+
        |                                       |
        +-------------------+-------------------+
                            | Effect Services (needs { ... })
+---------------------------v-------------------------------------------+
|                     Engine Platform & Shim Layer                      |
|  NetService (Blood HTTP/1.1+2 -> nw_connection TLS 1.3)               |
|  FontService (CoreText) | ImageService (ImageIO) | GpuService (Metal) |
+-----------------------------------------------------------------------+
```

---

## 2. Isolation Without Multi-Process Overhead

Because Blood is single-process by design in this architecture, isolation is enforced at three boundaries:

1. **Per-Tab Memory Arenas:**
   - Every tab owns an independent `TabArena` (DOM nodes, CSS computed styles, layout boxes, display lists) and an independent `JsHeap` (tracing GC heap).
   - Closing a tab drops its `TabArena` and `JsHeap` in $O(1)$ bulk deallocation—preventing cross-tab memory leaks and fragmentation.
2. **Typed Algebraic Effects (`needs` / `provide`):**
   - Engine subsystems never call global OS APIs directly. Instead, they declare capabilities:
     - `needs { NetService, ClockService, FontService, ImageService }`
     - Private/Ephemeral tabs `provide` an in-memory `EphemeralCookieStore` and `NullDiskCache` instead of persistent disk services, guaranteeing zero disk writes for private browsing at the type/effect level.
   - Unit and integration tests `provide` deterministic mock services (`MemNet`, `MockClock`, `FixedFontMetrics`) so the entire layout and JS engine can be tested headlessly without a macOS window.
3. **Blood Compile-Time Memory Safety:**
   - All parser, DOM, layout, and bytecode VM code lives in safe Blood. Raw pointer/ABI marshaling is strictly confined to the `ffi` adapter modules.

---

## 3. Core Data Flow (Navigation to Pixels)

1. **Input & Navigation:**
   - User types a URL in the native `NSTextField` address bar. AppKit invokes the C callback -> Blood `BrowserCoordinator.navigate(tab_id, url)`.
2. **Network Fetch (Hybrid Blood + `Network.framework`):**
   - Blood `NetService` checks `DiskCache` (or `MemCache` in private mode) and `CookieJar`.
   - On cache miss, Blood opens a TLS 1.3 TCP/QUIC connection via `nw_connection` (`Network.framework`), then runs Blood's **HTTP/1.1 + HTTP/2** framing, header parsing, chunked/HPACK decoding, and gzip/deflate decompression.
3. **Tokenization & DOM Construction:**
   - Streaming bytes feed Blood's UTF-8 decoder and HTML5 tokenizer/tree-builder, allocating `DomNode`s in the tab's `TabArena`.
   - `<script>` tags pause or defer parsing per HTML5 spec and dispatch to the tab's `JsRuntime`.
4. **Style & Layout:**
   - External/inline `<style>` sheets are parsed into CSSOM rules.
   - Selector matching + cascade produce `ComputedStyle` per element.
   - Layout engine runs Block, Inline, Flexbox, Grid, and Positioned passes to produce a `LayoutTree` with resolved geometry (`Rect`, `EdgeSizes`).
   - Text measurement queries `FontService` (`CoreText` `CTLine` / glyph advances, cached in a per-tab glyph-run cache).
5. **Display List & Metal Compositing:**
   - Paint phase walks `LayoutTree` in stacking-context order and emits a flat `DisplayList` (solid rects, borders, shadows, text glyph runs, decoded image textures, clip/transform layers).
   - `GpuService` diffs/uploads dirty tiles and textures to `Metal` (`CAMetalLayer`) and presents on vsync (`CVDisplayLink` / `CADisplayLink` on macOS).

---

## 4. Threading & Event Loop Model

| Thread | Responsibility |
| :--- | :--- |
| **Main Thread (AppKit UI)** | `NSApplication` run loop, native chrome events, `CAMetalLayer` presentation, forwarding input events to active tab. |
| **Tab Worker Thread(s)** | Per-tab (or pooled) Blood event loop: HTML/CSS parsing, JS/Wasm execution, layout, and `DisplayList` generation. Never blocks the Main Thread. |
| **Network I/O Queue** | `Network.framework` dispatch queue + Blood HTTP/2 stream multiplexer feeding async responses back to Tab Worker queues. |
| **Decode / Raster Pool** | Background `ImageIO` decoding and `CoreText` glyph atlas rasterization so main/tab threads stay responsive. |

> **Synchronization Rule:** Only immutable `DisplayList` snapshots (or double-buffered tile command buffers) cross from a Tab Worker to the Main/Metal compositor thread. DOM and JS state are never shared across threads.
