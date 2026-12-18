# DevTools, Layout Anomalies & AI Live Debugger

HoloUI includes built-in visual debugging widgets, a zero-dependency JSON snapshot/diff exporter, automatic layout anomaly detection, and a local HTTP live-inspection bridge built for both human engineers and AI coding agents.

---

## 1. Enabling `UiDevMode`

In-app DevTools widgets and `LiveDebugBridge` ticking require developer mode to be enabled explicitly by the application:

```cpp
ui.setUiDevMode(true); // or holo::setUiDevMode(true);
```

When `uiDevMode()` is `false`:
- `showInspector()`, `debugMetrics()`, `devThemeEditor()`, and `devDebuggerOverlay()` emit nothing.
- `LiveDebugBridge::tick(...)` and snapshot caching inside `Context::endFrame()` are skipped with zero overhead.

---

## 2. In-App Developer Widgets (`Widgets.h`)

| Function | Purpose |
| --- | --- |
| `holo::devDebuggerOverlay()` | Interactive node tree filter, hover picker, box-model overlay, anomaly badges, resolution/scale tester, and live snapshot controls (`pointerEvents(true)` enabled so it interacts cleanly as an overlay). |
| `holo::showInspector()` | Interactive widget tree + style/box-model inspector panel. |
| `holo::debugMetrics()` | Displays frame time, layout solve time, node count, draw calls, vertex/index counts, and font atlas size. |
| `holo::devThemeEditor()` | Runtime theme switcher (`Dark`, `Light`, `HighContrast`, `Midnight`, `Nord`) and live CSS variable color/radius/gap editor. |

---

## 3. JSON Snapshots, Diffs & Anomaly Detection (`UiDebugJson`)

Programmatic inspection API on `holo::Context` or `holo::UiDebugJson`:

```cpp
holo::UiDebugOptions opts;
opts.includeTree = true;
opts.includeStyles = true;
opts.includeTheme = true;
opts.includeAnomalies = true;
opts.includeDrawSummary = true;
opts.maxTreeDepth = 32;

const std::string snapshotJson = ui.exportDebugSnapshotJson(opts);
const std::string diffJson = ui.exportDebugDiffJson(debugSession);
const std::vector<holo::UiLayoutAnomaly> anomalies = ui.detectDebugAnomalies();
```

Free helper on current context: `holo::debugSnapshotJson(opts)`.

### Detected Layout Anomaly Codes

| Anomaly Code | Meaning |
| --- | --- |
| `SCALE_MISMATCH` | Detected mismatch between logical viewport scale / DPI and expected framebuffer scaling |
| `ZERO_SIZE` | Visible widget resolved to zero width or height (`borderBox.width <= 0` or `height <= 0`) |
| `OUT_OF_VIEWPORT` | Visible element lies completely or critically outside viewport bounds |
| `OVERFLOW_CLIPPED` | Child content exceeds its clipping container unintentionally |
| `SIBLING_OVERLAP` | Non-absolute siblings overlap unexpectedly inside the same Flex/Grid parent |

---

## 4. `LiveDebugBridge` HTTP & File Server

Enable live debugging on a `Context` (default HTTP port `9229`, JSON directory `.holo_debug`):

```cpp
ui.setUiDevMode(true);
ui.enableLiveDebugger(9229, ".holo_debug");
// Optional: allow GET /frame.ppm framebuffer screenshots
ui.liveDebugBridge()->setFrameCaptureCallback(
    [&](std::vector<uint8_t>& outRgba, int& outW, int& outH) {
        return captureBackbuffer(outRgba, outW, outH);
    });
```

### Live JSON Files
Whenever UI state/layout changes (throttled via `minIntervalMs`, default `150` ms), `LiveDebugBridge` writes atomic updates to:
- `<dir>/snapshot.json`
- `<dir>/diff.json`

### Local HTTP Endpoints (`http://127.0.0.1:<port>`)

| Method & Path | Response / Effect |
| --- | --- |
| `GET /health` | `{"ok":true,"schema":"holoui.debug.v1"}` |
| `GET /snapshot.json` | Full UI tree, computed boxes, styles, theme tokens, draw metrics, and anomalies |
| `GET /diff.json` | Delta changes since previous `UiDebugSession` snapshot |
| `GET /anomalies.json` | Filtered list of current `UiLayoutAnomaly` objects |
| `GET /frame.ppm` | Live binary P6 PPM framebuffer screenshot (when `FrameCaptureCallback` is registered; `404` otherwise) |
| `POST /command` | Applies live JSON control commands and returns `{"applied":true}` |

### Supported `POST /command` Payloads

```json
{ "cmd": "inspect", "nodeKey": 123456789 }
{ "cmd": "setScale", "scale": 1.25 }
{ "cmd": "setScaleMode", "mode": "DpiAware" }
{ "cmd": "setResolution", "width": 1280, "height": 720 }
{ "cmd": "setVar", "name": "accent", "value": "#ff6a00" }
{ "cmd": "setVar", "name": "radius", "value": 12 }
{ "cmd": "setTheme", "theme": "Midnight" }
{ "cmd": "showOverlay", "open": true }
{ "cmd": "showIssues", "enabled": true }
{ "cmd": "scroll", "dy": -3.0 }
```
Valid `setScaleMode` values: `FixedLogical`, `DpiAware`, `ReferenceHeight`, `ReferenceFit`.  
Valid `setTheme` values: `Dark`, `Light`, `HighContrast`, `Midnight`, `Nord`.
