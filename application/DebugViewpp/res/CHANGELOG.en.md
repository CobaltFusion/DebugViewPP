# DebugView++ — Release Notes

## v1.23.1.0 — 2026-10-09

### Dark theme — toolbar

- **Fix**: main toolbar buttons (Open, Save, Pause, Stop Capture...) showed Windows' native light-blue background on hover under the dark theme; persistent toggle buttons (e.g. Clock Time) kept that same native blue when checked. Both now use rounded, dark-theme-appropriate colors (neutral gray on hover, a lighter blue-gray when checked).

### Single instance

- Launching DebugView++ while an instance is already running no longer opens a second window: the existing instance is restored (if minimized) and brought to the foreground.
