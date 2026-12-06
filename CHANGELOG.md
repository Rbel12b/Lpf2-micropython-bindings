# Changelog

Versions match the [`Lpf2`](https://github.com/Rbel12b/Lpf2) library: bindings
`X.Y.Z` are built and tested against Lpf2 `X.Y.Z`. The version is in
`lpf2_mp_version.h` and readable from Python as `lpf2.__version__`.

## 3.1.0 — 2026-12-06

Requires Lpf2 3.1.0.

- New `port.getActiveModes()` (also on `local.port` and `virtual.port`):
  bitmask of the modes the device sends values for right now
  (`Port::getActiveModes()`).
- Python subclasses of `lpf2.port` may define `activeModes()` to report it
  themselves; without it the modes of their successful `setMode()` /
  `setModeCombo()` calls are used.

## 3.0.1 — 2026-12-04

First versioned release (earlier releases were only git tags matching Lpf2).
Requires Lpf2 3.0.1.

### Versioning

- New `lpf2.__version__` string (`"3.0.1"`), defined by `LPF2_MP_VERSION` in
  `lpf2_mp_version.h`.

### Builds without Bluetooth

- On targets without NimBLE (`CONFIG_BT_NIMBLE_ENABLED` unset, e.g. ESP32-S2,
  ESP32-P4) `lpf2.hub`, `lpf2.hub_emulation` and `lpf2.hub_property` are left
  out, together with Lpf2's `Hub.cpp`, `HubEmulation.cpp` and `Remote/Port.cpp`.

### Shared ownership and typed device handles (Lpf2 3.0.0)

- Port wrappers hold a `std::shared_ptr<Lpf2::Port>`; remote hub ports and
  port expander sub-ports stay valid (inert) after their parent is gone.
- `port.device(cls)` returns a typed device handle that follows the port:
  inert while unplugged, working again after a re-plug of the same kind.
