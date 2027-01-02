# Changelog

Versions match the [`Lpf2`](https://github.com/Rbel12b/Lpf2) library: bindings
`X.Y.Z` are built and tested against Lpf2 `X.Y.Z`. The version is in
`lpf2_mp_version.h` and readable from Python as `lpf2.__version__`.

## 3.3.2 — 2027-01-02

Requires Lpf2 3.3.2.

- `simple_hub`: new C function `lpf2_simple_hub_close_all()` for the firmware to
  call at the end of a program. It disconnects all objects at once; before, they
  stayed connected until the next program replaced them. Commands given before,
  such as `setMotor(0)`, are still sent. Most methods of an object closed this way
  raise `RuntimeError`.
- `hub`: the same with `lpf2_hub_close_all()`. Closed objects are like new ones
  afterwards: not connected, `init()` starts a new search.

## 3.3.1 — 2027-01-02

Requires Lpf2 3.3.1.

- `hub` and `simple_hub`: fixed the errors `Request timed out` and `Hub error:
  errorType: 6, msgType: 65` after connecting to a hub. Motors with fewer than
  5 modes now start in mode 0.

## 3.3.0.1 — 2027-01-01

- `simple_hub` is updated in the background, by a task of its own: programs no
  longer have to call `update()`. Connecting no longer stops the program. The
  Python functions are called on MicroPython's main task, as scheduled callbacks;
  an exception in one is printed and no longer comes out of `update()`. They may
  use all methods. `update()` and `wait()` still exist, but only run callbacks
  that wait, and `wait()` is the same as `time.sleep_ms()`.

## 3.3.0 — 2027-01-01

Requires Lpf2 3.3.0.

- New class `simple_hub` (Lpf2's `SimpleHub`, not on chips without Bluetooth):
  connects to a LEGO hub or remote and reconnects, finds motors, lights and
  sensors by itself and calls Python functions when a button or sensor changes.
  Unlike the other classes it is not updated in the background: `update()` makes
  the calls, in the thread of the program, and passes on their exceptions.
- New class `power_functions` (Lpf2's `PowerFunctions`): controls LEGO Power
  Functions IR receivers with an IR LED. Based on
  [Arduino-PowerFunctions](https://github.com/jurriaan/Arduino-PowerFunctions) by
  Jurriaan Pruis and its version in
  [Legoino](https://github.com/corneliusmunz/legoino) by Cornelius Munz.
- Ports of remote hubs: the end state of `startSpeedForTime()`,
  `startSpeedForDegrees()` and `gotoAbsPosition()` now reaches the hub (fixed in
  Lpf2).
- Also fixed in Lpf2: color sensor getters no longer select the mode on every
  call; mode deltas above 1 and large `presetEncoder()` positions are sent
  correctly to remote hubs.

## 3.2.0.2 — 2026-12-30

Only texts of the stubs changed.

- `devices`: which modes only take values, the ranges of light and HSV values,
  and `color_distance_sensor.MODE_RGB` had the text of `getRgb()`.
- `:meth:` and `:class:` references that led nowhere.

## 3.2.0.1 — 2026-12-30

- New `lpf2.remote` module with the class `port` (not on chips without
  Bluetooth). It was in the sources, but never registered. `hub.getPort()` now
  returns objects of this class instead of `lpf2.port`; it is a subclass, so
  `isinstance(p, lpf2.port)` is still true.
- `tools/gen_enums.py --check` works without the private Lpf2-ext: it leaves out
  the enum from there.
- Stubs, now compared with the bindings by the firmware's `tools/check_stubs.py`:
  - New: `pos_handoff_deg`, the masks, combos and capabilities of
    `device_descriptor`, `devices.color_sensor.getAmbientLight()`.
  - `getRGB()` returns three values, not four.
  - `attachDevice()` also takes a `virtual_port_expander_device`, which is no
    subclass of `virtual.device`.

## 3.2.0 — 2026-12-30

Requires Lpf2 3.2.0.

- Renamed `alerts.OVER_POWER_CONITION` to `OVER_POWER_CONDITION`. The old spelling
  is gone.
- New `hub_type.INVENTOR_HUB` (8), which `hub.getHubType()` could already return.
- `mod_enums.cpp` and the stubs of the enum modules are generated from the C++
  headers by `tools/gen_enums.py`. No other name or value changed.
- Stubs: `TECHNIC_MEDIUM_ANGULAR_MOTOR` and `TECHNIC_LARGE_ANGULAR_MOTOR` are the
  SPIKE Prime motors, not Control+ ones; `SIMPLE_MEDIUM_LINEAR_MOTOR` is the
  WeDo 2.0 motor; ports A and B of the Move Hub are its built-in motors.

## 3.1.0.1 - 2026-12-11

- Fixed: a Python subclass of `virtual.device` could not be attached to a port
  (`RuntimeError: device not available`, or a crash): its instance was taken
  for the native object inside of it. The same for every argument that accepts
  subclasses.
- Fixed: the methods such a subclass overrides were never called.
- Fixed: a Python subclass of `lpf2.port` restarted the hub, and so did a plain
  `lpf2.port()`. Its overrides are called now; what it does not override does
  nothing. It has to call `super().__init__()` in an `__init__()` of its own, or
  be given to `attachPort()`.
- Overrides now run on MicroPython's main task, also when the call comes from
  another one (port polling, `hub_emulation`, `emulated_port`): those ran Python
  code without the GIL. They are called only while Python code runs, an exception
  is printed at most once a second, and one that stops the program stops the
  overrides of that object too.
- Fixed: `battery.setPercentFunc()` with a Python function restarted the hub, for
  the same reason. The function is in use until the program ends.
- `writeData()`, `setMode()` and `setModeCombo()` overrides and the function of
  `setWriteDataCallback()` may return nothing, which means 0 (worked).
- Stubs: the fields of `lpf2.version` are `major`, `minor`, `bugfix` and
  `build`, in lower case, as they have always been in the module.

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
