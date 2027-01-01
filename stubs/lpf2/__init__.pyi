"""Talk to LEGO Powered Up motors, sensors, lights and hubs.

The ports on your hub (``hub.ports.A`` …) are :class:`port` objects:
use them to see what's plugged in and to drive motors. ``lpf2`` also
lets you connect to other LEGO hubs over Bluetooth (:class:`simple_hub`,
:class:`hub`), make your hub pretend to be a LEGO hub
(:class:`hub_emulation`) or control infrared Power Functions motors
(:class:`power_functions`).
Useful lists of numbers live in sub-modules like :mod:`~lpf2.color`
and :mod:`~lpf2.device_type`.
"""

from __future__ import annotations
from typing import NamedTuple, Optional, Sequence, Type, TypeVar, Union, overload
from machine import Pin
from lpf2 import port_num as port_num
from lpf2 import hub_type as hub_type
from lpf2 import hub_property as hub_property
from lpf2 import device_type as device_type
from lpf2 import alerts as alerts
from lpf2 import battery_type as battery_type
from lpf2 import button_state as button_state
from lpf2 import color as color
from lpf2 import local as local
from lpf2 import virtual as virtual
from lpf2 import devices as devices
from lpf2 import remote as remote
from lpf2 import port_expander as port_expander

__version__: str
"""Version of the ``lpf2`` bindings, e.g. ``"3.0.1"``.

Matches the version of the Lpf2 C++ library the firmware was built with.
"""

_D = TypeVar("_D")
from typing import Callable

class battery:
    """Advanced: battery level calculation for custom battery setups.

    For the hub's own battery use ``hub.battery`` instead. Here you can
    set what voltage counts as full (default 9000 mV) and empty (default
    6000 mV); the percentage is worked out between those two.
    Use it as ``lpf2.battery.getPercent()`` — no need to create one.
    """

    @staticmethod
    def setMaxVoltage(mv: int) -> None:
        """Set the full-charge voltage in mV."""
        ...
    @staticmethod
    def setMinVoltage(mv: int) -> None:
        """Set the cut-off (0%) voltage in mV."""
        ...
    @staticmethod
    def getMaxVoltage() -> int:
        """Get the full-charge voltage in mV."""
        ...
    @staticmethod
    def getMinVoltage() -> int:
        """Get the cut-off (0%) voltage in mV."""
        ...
    @staticmethod
    def setCurrentVoltage(mv: int) -> None:
        """Manually update the current battery voltage (mV).

        Use this if you have your own voltage source (not the built-in
        ADC divider).
        """
        ...
    @staticmethod
    def getCurrentVoltage() -> int:
        """Get the last-known current battery voltage in mV."""
        ...
    @staticmethod
    def getPercent() -> int:
        """How full the battery is, 0..100 %, based on the current voltage."""
        ...
    @staticmethod
    def setPercentFunc(fn: Optional[Callable[[int, int, int], int]]) -> None:
        """Use your own function to turn a voltage into a percentage.

        ``fn(mV, vmin, vmax)`` must return 0..100. Pass ``None`` to go back
        to the default (a straight line between empty and full), which also
        happens when your program ends.
        """
        ...
    @staticmethod
    def setupAdcDivider(
        adc_channel: int,
        adc_unit: int,
        r_top_ohms: float,
        r_bottom_ohms: float,
        vref_mv: int = 3300,
        samples: int = 8,
    ) -> bool:
        """Advanced: measure a battery through a voltage divider on an analog pin.

        ``adc_channel`` / ``adc_unit`` pick the ESP32 analog input;
        ``r_top_ohms`` / ``r_bottom_ohms`` are the two resistors (battery
        → middle → ground). Returns ``True`` if it worked.
        """
        ...
    @staticmethod
    def readBatteryVoltage() -> int:
        """Measure the battery now (see :meth:`setupAdcDivider`) and return millivolts, or 0 if not set up."""
        ...

class _motor_settings:
    """Advanced: tuning values that control how smoothly a motor reaches its speed or position.

    Changing a field takes effect immediately. Only touch these if a
    motor overshoots, wobbles or stalls.
    """
    id: int
    """Motor type identifier."""
    rated_max_speed: int
    """Rated max speed in device units."""
    max_voltage_mv: int
    """Voltage cap fed to the H-bridge."""
    speed_ksp: float
    """Speed-loop proportional gain."""
    speed_ksi: float
    """Speed-loop integral gain."""
    speed_int_clamp: float
    """Anti-windup clamp on the speed-loop integrator."""
    speed_deadband_pct: float
    """Deadband (%) below which speed error is treated as zero."""
    pos_kp: float
    """Position-loop proportional gain."""
    pos_ki: float
    """Position-loop integral gain."""
    pos_kd: float
    """Position-loop derivative gain."""
    pos_int_clamp: float
    """Anti-windup clamp on the position-loop integrator."""
    pos_deadband_deg: float
    """Deadband (deg) below which position error is treated as zero."""
    pos_decel_mdps2: float
    """Position-loop deceleration limit in mdeg/s^2."""
    pos_handoff_deg: float
    """How close to the target (deg) the position loop takes over from the speed loop."""
    breakaway_pct: float
    """Extra power (%) added on startup to overcome static friction."""
    kinetic_floor_pct: float
    """Minimum power (%) held while the motor is moving."""

class motor_setting:
    """Advanced: the tuning values used for each kind of LEGO motor."""
    medium_linear: _motor_settings
    """Medium linear motor."""
    technic_large_linear: _motor_settings
    """Technic Large linear motor."""
    technic_xlarge_linear: _motor_settings
    """Technic XL linear motor."""
    technic_medium_angular: _motor_settings
    """Technic Medium Angular motor."""
    technic_large_angular: _motor_settings
    """Technic Large Angular motor."""
    technic_medium_angular_grey: _motor_settings
    """Technic Medium Angular motor (grey Control+ variant)."""
    technic_large_angular_grey: _motor_settings
    """Technic Large Angular motor (grey Control+ variant)."""

class mode:
    """Advanced: describes one "mode" of a device — one kind of value it can report or accept.

    For example a color sensor has a mode for color, one for reflected
    light, and so on. Holds the mode's name and value ranges.
    """
    name: str
    """Mode name (from the device)."""
    min: float
    """Raw value minimum."""
    max: float
    """Raw value maximum."""
    PCTmin: float
    """Percent-scale minimum."""
    PCTmax: float
    """Percent-scale maximum."""
    SImin: float
    """SI-scale minimum."""
    SImax: float
    """SI-scale maximum."""
    inMapping: int
    """Input-mapping bitmask (see LWP spec)."""
    outMapping: int
    """Output-mapping bitmask (see LWP spec)."""
    dataSets: int
    """Number of datasets per sample."""
    format: int
    """Sample element format (0=int8, 1=int16, 2=int32, 3=float)."""
    figures: int
    """Total display figures (integer + decimals)."""
    decimals: int
    """Decimals shown for display."""
    motorBias: int
    """Motor bias, per LWP."""
    flags: int
    """Capability/flags bitmask."""
    rawData: bytes
    """Latest raw payload for this mode."""

class version:
    """A version number made of major.minor.bugfix.build.

    The versions of a :class:`device_descriptor` are copies: fill in a version
    first, then assign it.
    """
    build: int
    """Build number."""
    major: int
    """Major version."""
    minor: int
    """Minor version."""
    bugfix: int
    """Bugfix version."""

class port:
    """A port where a LEGO motor, sensor or light can be plugged in.

    ``hub.ports.A`` and friends are ports. Ask :meth:`isDeviceConnected`
    whether something is plugged in, get it with :meth:`device`, or
    drive a motor directly with :meth:`startPower`, :meth:`startSpeed`
    and friends. The hub keeps every port up to date in the background,
    so you just read the values.

    Speeds and powers go from -100 to 100: the sign picks the direction.

    Advanced: make your own kind of port with a class based on this one, for
    example to let a LEGO app (:class:`hub_emulation`) drive something. Write
    :meth:`startPower`, :meth:`writeData`, :meth:`update` ... to decide what
    happens; what you leave out does nothing. ``update()`` is then called many
    times per second while your program runs. Your class needs this::

        def __init__(self):
            super().__init__()

    It may also have ``deviceConnected()`` (return ``True`` while something is
    plugged in) and ``activeModes()`` (see :meth:`getActiveModes`). To pretend
    that a certain LEGO device is plugged in, use :class:`lpf2.virtual.port`.
    """

    def __init__(self) -> None: ...
    def init(self) -> None:
        """Advanced: one-time setup hook. Does nothing by default."""
        ...
    def update(self) -> None:
        """Advanced: check the port for news right now.

        You don't need this — the hub already does it for every port
        many times per second.
        """
        ...
    def disable(self, disable: bool = True) -> None:
        """Switch the port off (or back on with ``disable(False)``).

        While switched off the hub stops talking to the device and frees
        the port's pins, so you can use them for something else — for
        example an LED strip (see the NeoPixel example).
        """
        ...
    def enable(self) -> None:
        """Switch a port back on after :meth:`disable`."""
        ...
    def isDisabled(self) -> bool:
        """``True`` while the port is switched off with :meth:`disable`."""
        ...
    @overload
    def device(self) -> Union[
        devices.basic_motor,
        devices.encoder_motor,
        devices.color_sensor,
        devices.distance_sensor,
        devices.color_distance_sensor,
        devices.port_expander,
        devices.hub_led,
        devices.accelerometer,
        devices.gyroscope,
        None,
    ]:
        """The motor, sensor or light plugged into this port, or ``None`` if nothing is plugged in.

        What you get depends on the device — for example an
        :class:`~lpf2.devices.encoder_motor` or a
        :class:`~lpf2.devices.color_sensor` — each with its own handy
        functions.

        The object follows the port: while the device is unplugged it
        quietly does nothing (no error: commands are ignored, readings
        return ``0``), and when you plug the same kind of device back in it
        works again — no need to call ``device()`` again. Only if you plug
        in a different kind of device does it stop for good; then call
        ``device()`` to get the new one.

        Pass a class to get a handle that never stops: see the other form.
        """
        ...
    @overload
    def device(self, cls: Type[_D]) -> _D:
        """A handle for a ``cls`` device on this port, whatever is plugged in right now.

        ``cls`` is a class from :mod:`lpf2.devices`, e.g.
        ``port.device(devices.encoder_motor)``. You always get a ``cls``
        object, never ``None``. It works while a device of that kind is
        plugged in and quietly does nothing otherwise (commands are
        ignored, readings return ``0``): nothing plugged in, unplugged, or
        a different kind of device. Plug in the right kind — even after
        something else was there — and the same handle works again.
        """
        ...
    def writeData(self, mode: int, buf: bytes) -> int:
        """Advanced: send raw bytes to the device for ``mode``. Returns 0 if it worked."""
        ...
    def startPower(self, pw: int) -> None:
        """Run a motor at a power from -100 to 100.

        Positive turns one way, negative the other, ``0`` stops. Works
        with every motor, even simple ones without a rotation sensor.
        """
        ...
    def setAccTime(self, time: int, profile: int) -> None:
        """How long (milliseconds) the motor takes to speed up, stored in slot ``profile`` (0..15).

        Use it with the ``useProfile`` option of the speed functions.
        """
        ...
    def setDecTime(self, time: int, profile: int) -> None:
        """How long (milliseconds) the motor takes to slow down, stored in slot ``profile`` (0..15)."""
        ...
    def startSpeed(self, speed: int = 100, maxPower: int = 100, useProfile: int = 0) -> None:
        """Run the motor at a steady ``speed`` from -100 to 100 until told otherwise.

        Unlike :meth:`startPower` the motor works harder uphill to keep
        its speed (needs a motor with a rotation sensor). ``maxPower``
        (0..100) limits how hard it may push. ``useProfile`` picks the
        speed-up/slow-down times set with :meth:`setAccTime` /
        :meth:`setDecTime` (``0x21`` = speed up with slot 1, slow down
        with slot 2).
        """
        ...
    def startSpeedForTime(self, time: int, speed: int = 100, maxPower: int = 100, endState: int = 0, useProfile: int = 0) -> None:
        """Run the motor at ``speed`` for ``time`` milliseconds, then stop.

        ``endState`` says what the motor does afterwards: ``0`` = let it
        spin freely (coast), ``127`` = brake, ``126`` = hold its position.
        """
        ...
    def startSpeedForDegrees(self, degrees: int, speed: int = 100, maxPower: int = 100, endState: int = 0, useProfile: int = 0) -> None:
        """Turn the motor by ``degrees`` (360 = one full turn), then stop.

        Give a positive number of degrees; make ``speed`` negative to turn
        the other way. ``endState`` says what the motor does afterwards: ``0`` = let it
        spin freely (coast), ``127`` = brake, ``126`` = hold its position.
        """
        ...
    def gotoAbsPosition(self, absPos: int, speed: int = 100, maxPower: int = 100, endState: int = 0, useProfile: int = 0) -> None:
        """Turn the motor to position ``absPos`` degrees, then stop.

        Position 0 is where it was at start-up or where you last called
        :meth:`presetEncoder`. ``speed`` is 0..100. ``endState`` says what the motor does afterwards: ``0`` = let it
        spin freely (coast), ``127`` = brake, ``126`` = hold its position.
        """
        ...
    def presetEncoder(self, pos: int) -> None:
        """Stop the motor and say "this position is now ``pos`` degrees" (usually 0)."""
        ...
    def setRgbColorIdx(self, idx: int) -> None:
        """Set a light to one of the colors in :mod:`lpf2.color`, e.g. ``color.RED``."""
        ...
    def setRgbColor(self, r: int, g: int, b: int) -> None:
        """Set a light to any color by mixing red, green and blue, each 0..255."""
        ...
    def setMode(self, mode: int, delta: float = 1.0) -> int:
        """Advanced: choose which kind of value the device should report (its "mode").

        ``delta`` is how much the value must change before an update is
        sent (0 = always). Returns 0 if it worked. The device classes in
        :mod:`lpf2.devices` pick modes for you.
        """
        ...
    def setModeCombo(self, idx: int, deltas: Sequence[float] = ()) -> int:
        """Advanced: have the device report several modes at once.

        ``idx`` picks one of the device's built-in combinations;
        ``deltas`` gives the minimum change for each mode in it. Returns
        0 if it worked.
        """
        ...
    def isDeviceConnected(self) -> bool:
        """``True`` if something is plugged into this port."""
        ...
    def getValue(self, mode: int, dataSet: int) -> float:
        """Read a value from the device: value number ``dataSet`` (starting at 0) of ``mode``.

        Use this for devices that have no special class in
        :mod:`lpf2.devices`; otherwise their own functions are easier.
        """
        ...
    def getValueStr(self, mode: int) -> str:
        """The value(s) of ``mode`` as readable text."""
        ...
    def getDeviceType(self) -> int:
        """A number saying what kind of device is plugged in — compare it with :mod:`lpf2.device_type`."""
        ...
    def getModeCount(self) -> int:
        """Total number of modes exposed by the device."""
        ...
    def getViewCount(self) -> int:
        """Number of modes the device would show in the LEGO app."""
        ...
    def getMode(self, num: int) -> Optional[mode]:
        """:class:`mode` descriptor for mode ``num`` or ``None``."""
        ...
    def getModeComboCount(self) -> int:
        """Number of active mode-combo entries."""
        ...
    def getModeCombo(self, combo: int) -> int:
        """Mode-combo bitmask at index ``combo``. Bit N = mode N."""
        ...
    def getActiveModes(self) -> int:
        """Advanced: which modes the device is sending values for right now,
        as a bitmask (bit N = mode N): the mode chosen with :meth:`setMode`
        (or the device's default mode), or every mode of the combo chosen
        with :meth:`setModeCombo`. ``0`` while nothing is plugged in or the
        mode isn't known yet. Only these modes' :meth:`getValue` is current.
        """
        ...
    def getInputModes(self) -> int:
        """Bitmask of modes that produce values."""
        ...
    def getOutputModes(self) -> int:
        """Bitmask of modes that accept values."""
        ...
    def getCapabilities(self) -> int:
        """Capability bitmask (bit 0x04 = combinable, if the device has combos)."""
        ...
    def getInfoStr(self) -> str:
        """Everything the port knows about its device, as text. Handy to ``print`` while exploring."""
        ...
    def speedToRaw(self, speed: int) -> int:
        """Advanced: convert a -100..100 speed to the byte (0..255) the device uses."""
        ...
    def rawToSpeed(self, raw: int) -> int:
        """Advanced: convert a device byte (0..255) back to a -100..100 speed."""
        ...

class device_descriptor:
    """Advanced: describes a pretend device — its modes and version numbers.

    Used together with :class:`lpf2.virtual.device`.
    """
    type: int
    """What kind of device it pretends to be (see :mod:`lpf2.device_type`)."""
    modes: list[mode]
    """List of mode descriptors, indexed by mode number."""
    combos: list[int]
    """The mode combinations it offers, each a bitmask (bit N = mode N)."""
    inModesMask: int
    """Bitmask of modes that produce values (bit N = mode N)."""
    outModesMask: int
    """Bitmask of modes that accept values (bit N = mode N)."""
    caps: int
    """Capability bitmask, see :meth:`lpf2.port.getCapabilities`."""
    fwVersion: version
    """Firmware version reported by the device."""
    hwVersion: version
    """Hardware version reported by the device."""

class hub:
    """Connect to another LEGO hub (Powered Up, Control+, BOOST…) over Bluetooth.

    Call :meth:`init` to start searching, wait until :meth:`isConnected`
    and :meth:`infoReady` are ``True``, then use :meth:`getPort` to
    control its motors and sensors — just like your own ports.

    Missing on boards without Bluetooth (ESP32-S2, ESP32-P4).
    """

    def __init__(self) -> None: ...
    def init(self, addr_or_scan: Union[str, int, None] = None, scan_duration: int = 10) -> None:
        """Start searching for a LEGO hub to connect to.

        ``addr_or_scan`` can be a hub's Bluetooth address (text like
        ``"aa:bb:cc:dd:ee:ff"``) to connect to that exact hub, a number of
        seconds to search for, or left out to search for ``scan_duration``
        seconds.
        """
        ...
    def update(self) -> None:
        """Advanced: process Bluetooth news right now. Not needed — the hub does this in the background."""
        ...
    def connectHub(self) -> bool:
        """Try to connect to the hub that was found. Returns ``True`` if it worked."""
        ...
    def isConnected(self) -> bool:
        """``True`` while connected to the other hub."""
        ...
    def isConnecting(self) -> bool:
        """``True`` while trying to connect."""
        ...
    def isScanning(self) -> bool:
        """``True`` while searching for hubs."""
        ...
    def shutDownHub(self) -> None:
        """Turn the other hub off."""
        ...
    def infoReady(self) -> bool:
        """``True`` once the other hub has told us all about itself and its ports. Wait for this before using :meth:`getPort`."""
        ...
    def getName(self) -> str:
        """The other hub's name."""
        ...
    def setName(self, name: str) -> None:
        """Rename the other hub. It remembers the new name."""
        ...
    def getBatteryType(self) -> int:
        """What kind of batteries the other hub uses (see :mod:`lpf2.battery_type`)."""
        ...
    def getHubType(self) -> int:
        """What kind of hub it is (see :mod:`lpf2.hub_type`)."""
        ...
    def getHubAddress(self) -> str:
        """The other hub's Bluetooth address."""
        ...
    def getAllInfoStr(self) -> str:
        """Everything known about the other hub and its ports, as text."""
        ...
    def getHubPropStr(self, prop_id: int) -> str:
        """One fact about the other hub as text, e.g. its firmware version (see :mod:`lpf2.hub_property`)."""
        ...
    def getPort(self, port_num: int) -> Optional[remote.port]:
        """One of the other hub's ports, or ``None`` if it doesn't exist.

        Port numbers depend on the hub type — see :mod:`lpf2.port_num`, e.g.
        ``lpf2.port_num.poweredup.A``. The port works like ``hub.ports.A``.

        Keep the port as long as you like. If the Bluetooth link drops, the
        port shows no device and its device objects do nothing; when the
        other hub reconnects with the same devices, the same objects work
        again. After this ``hub`` object is gone the port does nothing.
        """
        ...
    def setPortMode(self, port_num: int, mode: int, delta: int, notify: bool = True) -> int:
        """Advanced: choose which value a port on the other hub reports. Returns 0 if it worked."""
        ...
    def setPortModeCombo(self, port_num: int, combo_idx: int, nibble_pairs: Sequence[int], deltas_per_mode: Sequence[int]) -> int:
        """Advanced: have a port on the other hub report several values at once.

        Each byte in ``nibble_pairs`` is ``mode * 16 + value number``;
        ``deltas_per_mode`` lists the minimum change for each, in the same order.
        """
        ...

class _button:
    """One button on a LEGO remote, from :meth:`simple_hub.remoteButtons`."""

    def onPressed(self, callback: Optional[Callable[[], object]], repeatMs: int = 0) -> None:
        """Call ``callback()`` when the button is pressed.

        With ``repeatMs`` it is also called again every ``repeatMs``
        milliseconds while the button is held. ``None`` removes the callback.
        """
        ...
    def onReleased(self, callback: Optional[Callable[[], object]]) -> None:
        """Call ``callback()`` when the button is let go. ``None`` removes the callback."""
        ...
    def isPressed(self) -> bool:
        """``True`` while the button is held."""
        ...

class _remote_buttons(NamedTuple):
    """The buttons on one side of a LEGO remote, from :meth:`simple_hub.remoteButtons`."""

    up: _button
    """The ``+`` button."""
    stop: _button
    """The red button in the middle."""
    down: _button
    """The ``-`` button."""

class simple_hub:
    """The easy way to use another LEGO hub or a LEGO remote over Bluetooth.

    It finds the hub, connects again after the connection was lost, finds the
    motors, lights and sensors by itself and calls your functions when a
    button or sensor changes. For everything else there is :meth:`hub`.

    All of this happens in the background, from the moment you create it. Your
    functions are called between two steps of your program, also while it
    sleeps, so the program only has to keep running. Keep them short: the
    program and your other functions wait for them. An error in one is printed
    in the console and does not stop the program.

    ``type`` is the kind of hub to connect to (see :mod:`lpf2.hub_type`); left
    out, any hub but no remote. ``address`` is the Bluetooth address of one
    exact hub (text like ``"aa:bb:cc:dd:ee:ff"``).

    Missing on boards without Bluetooth (ESP32-S2, ESP32-P4).
    """

    def __init__(self, type: int = 0, address: str = "") -> None: ...
    def connect(self, timeoutMs: int = 30000) -> bool:
        """Search for the hub and wait until it is connected.

        Returns ``False`` if that took longer than ``timeoutMs`` milliseconds.
        You don't have to call this: the search goes on in the background anyway.
        """
        ...
    def update(self) -> None:
        """Advanced: call your functions for what has just happened. Not needed — the hub does this in the background."""
        ...
    def wait(self, ms: int) -> None:
        """The same as ``time.sleep_ms(ms)``."""
        ...
    def isConnected(self) -> bool:
        """``True`` while connected to the other hub."""
        ...
    def hub(self) -> hub:
        """The :class:`hub` inside, for everything that has no method here.

        Don't call its :meth:`hub.init` or :meth:`hub.connectHub`, and don't
        change the mode of ports this object uses.
        """
        ...
    @overload
    def setMotor(self, power: int) -> None: ...
    @overload
    def setMotor(self, port: int, power: int) -> None:
        """Set the power of a motor, -100 to 100.

        Without ``port`` it is the first motor found on ports A to D. Use one
        or the other way for a motor, not both. Port numbers are in
        :mod:`lpf2.port_num`.

        The power is remembered: you can set it before the hub is connected,
        and a motor **starts again** when it is plugged in again or the hub
        reconnects. Call ``setMotor(0)`` while :meth:`isConnected` is ``False``
        if you don't want that.
        """
        ...
    def setLight(self, brightness: int) -> None:
        """Set the brightness (0..100) of the first light found on ports A to D. Remembered like :meth:`setMotor`."""
        ...
    def setLedColor(self, color: int) -> None:
        """Set the hub's own light to a LEGO color (see :mod:`lpf2.color`). Remembered like :meth:`setMotor`."""
        ...
    def setLedRgb(self, r: int, g: int, b: int) -> None:
        """Set the hub's own light to any color; each part is 0..255. Remembered like :meth:`setMotor`."""
        ...
    def onButtonPressed(self, callback: Optional[Callable[[], object]]) -> None:
        """Call ``callback()`` when the button on the hub is pressed. ``None`` removes the callback."""
        ...
    def onButtonReleased(self, callback: Optional[Callable[[], object]]) -> None:
        """Call ``callback()`` when the button on the hub is let go. ``None`` removes the callback."""
        ...
    @overload
    def onDistanceChanged(self, callback: Callable[[int], object]) -> None: ...
    @overload
    def onDistanceChanged(self, port: int, callback: Callable[[int], object]) -> None:
        """Call ``callback(distance)`` when the distance (0..10) changes.

        Works with the WeDo 2.0 motion sensor and the BOOST color & distance
        sensor: the first one found, or the one on ``port``. Each call adds a
        callback.
        """
        ...
    @overload
    def onTiltChanged(self, callback: Callable[[int, int], object]) -> None: ...
    @overload
    def onTiltChanged(self, port: int, callback: Callable[[int, int], object]) -> None:
        """Call ``callback(x, y)`` when the angles (degrees) change.

        Works with the WeDo 2.0 tilt sensor and the one in the BOOST Move Hub:
        the first one found, or the one on ``port``. Each call adds a callback.
        """
        ...
    def remoteButtons(self, side: int) -> _remote_buttons:
        """The ``up``, ``stop`` and ``down`` buttons on one side of a LEGO remote.

        ``side`` is ``lpf2.port_num.poweredupremote.LEFT`` or ``RIGHT``. The
        ``simple_hub`` must have been created with
        ``lpf2.hub_type.POWERED_UP_REMOTE``.
        """
        ...

class hub_emulation:
    """Make your hub pretend to be a LEGO hub, so LEGO apps can connect to it.

    Set it up first (name, battery…), choose which ports the app may use
    with :meth:`attachPort`, then call :meth:`start`.

    Missing on boards without Bluetooth (ESP32-S2, ESP32-P4).
    """

    def start(self) -> None:
        """Become visible over Bluetooth so apps can connect."""
        ...
    def stop(self) -> None:
        """Stop pretending: disconnect and become invisible."""
        ...
    def setUseBuiltInDevices(self, use: bool) -> None:
        """Also show the hub's built-in light and motion sensor to the app (``True``) or only your attached ports (``False``).

        Call this before :meth:`start`.
        """
        ...
    def setBatteryLevel(self, level: int) -> None:
        """The battery level (0..100 %) shown to the app."""
        ...
    def setBatteryType(self, type: int) -> None:
        """The battery type shown to the app (see :mod:`lpf2.battery_type`)."""
        ...
    def setName(self, name: str) -> None:
        """The hub name shown in the app."""
        ...
    def setFirmwareVersion(self, v: version) -> None:
        """The firmware version shown to the app."""
        ...
    def setHardwareVersion(self, v: version) -> None:
        """The hardware version shown to the app."""
        ...
    def setButtonState(self, state: int) -> None:
        """Tell the app the hub's button was pressed or released (see :mod:`lpf2.button_state`)."""
        ...
    def setAlert(self, alert: int, on: bool) -> None:
        """Turn a warning such as "low battery" on or off in the app (see :mod:`lpf2.alerts`)."""
        ...
    def getName(self) -> str:
        """The hub name shown in the app."""
        ...
    def attachPort(self, port_num: int, p: port) -> None:
        """Let the app use port ``p`` as port number ``port_num`` (0 = A, 1 = B, …).

        The emulation keeps ``p`` alive for as long as it runs; you don't
        need your own reference.
        """
        ...

class power_functions:
    """Control LEGO Power Functions motors (the older, infrared system) with an IR LED.

    ``pin`` is the pin the IR LED is connected to (a pin of the ESP32 itself),
    ``channel`` is 0 to 3: the switch on the IR receiver shows 1 to 4.

    Every command is sent five times and takes about half a second. Other
    threads run meanwhile.
    """

    RED: int
    """The red output of the receiver."""
    BLUE: int
    """The blue output of the receiver."""
    BRAKE: int
    """Speed that brakes the motor; 0 lets it roll."""

    def __init__(self, pin: Union[int, Pin], channel: int = 0) -> None: ...
    def setSpeed(self, output: int, speed: int) -> None:
        """Set the speed of output ``RED`` or ``BLUE``: -100 to 100 (the receiver has 7 steps each way) or ``BRAKE``.

        It stays until the next command.
        """
        ...
    def setSpeeds(self, red: int, blue: int) -> None:
        """Set the speed of both outputs at once.

        The receiver stops both motors when this isn't sent again for about a second.
        """
        ...
    def increment(self, output: int) -> None:
        """Make one output one step faster."""
        ...
    def decrement(self, output: int) -> None:
        """Make one output one step slower (then backwards)."""
        ...
