# 02 — Pure Blood Module Contracts

## 1. Repository & `package.blood` Structure

```text
blood-browser/
├── package.blood              # Manifest, dependencies, FFI symbol declarations
├── src/
│   ├── main.blood             # Entrypoint, initializes shim & BrowserCoordinator
│   ├── app/
│   │   ├── coordinator.blood  # Tab lifecycle, navigation, history, bookmarks
│   │   ├── settings.blood     # User prefs, cache caps, privacy defaults
│   │   └── storage.blood      # Lightweight binary/WAL store for bookmarks/cookies/cache
│   ├── net/
│   │   ├── url.blood          # WHATWG URL parser & origin security model
│   │   ├── http.blood         # HTTP/1.1 + HTTP/2 state machine & HPACK
│   │   ├── cache.blood        # Size-capped LRU disk/memory HTTP cache
│   │   └── tls_shim.blood     # extern service wrapping nw_connection
│   ├── dom/
│   │   ├── arena.blood        # Per-tab typed arena & handle-based node IDs
│   │   ├── node.blood         # Element, Text, Document, EventTarget
│   │   └── events.blood       # Capture/target/bubble dispatch & microtask hooks
│   ├── html/
│   │   ├── tokenizer.blood    # WHATWG HTML5 state-machine tokenizer
│   │   └── tree_builder.blood # Insertion modes, adoption agency, script hooks
│   ├── css/
│   │   ├── parser.blood       # CSS Syntax Level 3 tokenizer & rule parser
│   │   ├── selector.blood     # Specificity, matching, pseudo-classes
│   │   └── cascade.blood      # Origin/specificity/inheritance & ComputedStyle
│   ├── layout/
│   │   ├── box_tree.blood     # Anonymous boxes, formatting context assignment
│   │   ├── block_inline.blood # Block & inline flow, CoreText line breaking
│   │   ├── flex.blood         # CSS Flexbox Level 1
│   │   ├── grid.blood         # CSS Grid Level 1/2
│   │   └── paint.blood        # Stacking contexts -> DisplayList commands
│   ├── js/                    # Pure Blood ES202x VM & Tracing GC (see 04-JS-WASM-ENGINE.md)
│   ├── wasm/                  # Pure Blood WebAssembly decoder & interpreter
│   └── platform/
│       ├── effects.blood      # Effect service definitions (Net, Font, Image, Gpu, Store)
│       └── mac_ffi.blood      # extern service bindings to blood_mac_shim.h
└── shim/
    ├── blood_mac_shim.h       # C ABI header
    └── blood_mac_shim.m       # Objective-C/C implementation (AppKit/Metal/CoreText/ImageIO/NW)
```

---

## 2. Core Effect Services (`src/platform/effects.blood`)

All engine modules declare their side effects explicitly via Blood's `needs` clause. This enforces strict capability boundaries and enables headless testing.

```text
service ClockService {
    fn now_monotonic_ns() -> u64;
    fn now_wall_ms() -> i64;
}

service NetService {
    fn fetch(req: HttpRequest) -> Result<HttpResponse, NetError>;
    fn open_stream(host: Str, port: u16, use_tls: bool) -> Result<StreamId, NetError>;
    fn stream_write(id: StreamId, bytes: Slice<u8>) -> Result<usize, NetError>;
    fn stream_read(id: StreamId, buf: MutSlice<u8>) -> Result<usize, NetError>;
    fn stream_close(id: StreamId);
}

service FontService {
    fn resolve_font(family: Str, weight: u16, italic: bool, size_px: f32) -> FontHandle;
    fn measure_text(font: FontHandle, utf8: Str, max_width: f32) -> TextMetrics;
    fn shape_run(font: FontHandle, utf8: Str) -> GlyphRun;
}

service ImageService {
    fn decode_image(bytes: Slice<u8>) -> Result<DecodedImage, ImageError>;
    fn release_image(id: ImageHandle);
}

service GpuService {
    fn create_surface(tab_id: u64, width: u32, height: u32, scale: f32) -> SurfaceHandle;
    fn submit_display_list(surface: SurfaceHandle, list: DisplayList);
    fn resize_surface(surface: SurfaceHandle, width: u32, height: u32, scale: f32);
    fn destroy_surface(surface: SurfaceHandle);
}

service StorageService {
    fn kv_get(namespace: Str, key: Slice<u8>) -> Option<Bytes>;
    fn kv_put(namespace: Str, key: Slice<u8>, val: Slice<u8>) -> Result<(), StoreError>;
    fn kv_delete(namespace: Str, key: Slice<u8>) -> Result<(), StoreError>;
}
```

> **Private Browsing Guarantee:** A Private Tab is launched by wrapping its execution in `provide StorageService = EphemeralMemStorage::new()`, making disk persistence unreachable from any code inside that tab.

---

## 3. Arena-Based DOM & Layout Ownership

Because Blood checks memory safety at compile time without lifetime parameters, self-referential parent/child/sibling pointers in a DOM tree are modeled using **typed generational indices** (`NodeId(u32)`) backed by a per-tab `DomArena`:

- `DomArena` stores dense `Vec<NodeData>` slabs (tag, attributes, parent/first_child/next_sibling `NodeId`s, text interning).
- **Zero-cost tree walks:** No reference counting (`Rc`/`Arc`) overhead on every DOM node.
- **Instant tab teardown:** Dropping `TabContext` frees the entire `DomArena`, `StyleArena`, and `LayoutArena` in one pass.

---

## 4. Display List Contract (`src/layout/paint.blood`)

The layout engine outputs a flat, self-contained `DisplayList` that has **zero references** to DOM or Layout memory so it can be safely sent to the Metal compositor thread:

- `PushClip { rect: Rect, border_radius: Radii }` / `PopClip`
- `PushTransform { matrix: Mat4, opacity: f32 }` / `PopTransform`
- `DrawRect { rect: Rect, color: Rgba8, radii: Radii }`
- `DrawBorder { rect: Rect, widths: EdgeSizes, colors: [Rgba8; 4], styles: [BorderStyle; 4] }`
- `DrawGlyphRun { font: FontHandle, origin: Point, color: Rgba8, glyphs: Slice<PositionedGlyph> }`
- `DrawImage { image: ImageHandle, src: Rect, dst: Rect, sampling: FilterMode }`
