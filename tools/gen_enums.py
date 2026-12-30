#!/usr/bin/env python3
"""Generate the enum modules of `lpf2` from the C++ headers.

Source: the enums in lib/Lpf2 (LWPConst.hpp) and lib/Lpf2-ext (Const.hpp).
Each exported enumerator needs a one-line text behind it: `NAME = 1, ///< Text.`

Written files (never edit them):
    mod_enums.cpp            the binding tables
    stubs/lpf2/**/*.pyi      one stub per module in MODULES below

    gen_enums.py             write the files
    gen_enums.py --check     write nothing, exit 1 if a file is out of date

Lpf2-ext is a private repository. Without it, --check says so and leaves out the
one enum from there; writing needs it.

A new enumerator is exported unless MODULES leaves it out. Only the Python
standard library is needed.
"""

import argparse
import re
import sys
import textwrap
from dataclasses import dataclass, field
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parent.parent
LWP = "Lpf2/LWPConst.hpp"
EXPANDER = "Lpf2/PortExpander/Const.hpp"


@dataclass
class Module:
    """One Python module made from one C++ enum."""

    name: str  # in Python, below lpf2
    enum: str  # in C++, below Lpf2::
    doc: str  # docstring of the module
    header: str = LWP
    leave_out: tuple = ()
    guard: str = ""  # preprocessor condition of the binding table
    c_name: str = ""  # lpf2_<c_name>_module, default: last part of `name`
    notes: dict = field(default_factory=dict)  # Python-only text added to an enumerator

    @property
    def symbol(self):
        return self.c_name or self.name.split(".")[-1]


MODULES = [
    Module("hub_type", "HubType", "Kinds of LEGO hubs, as returned by :meth:`lpf2.hub.getHubType`."),
    Module(
        "device_type",
        "DeviceType",
        """\
Numbers for each kind of LEGO device.

Compare with :meth:`lpf2.port.getDeviceType` to find out what's plugged
in, e.g. ``if hub.ports.A.getDeviceType() == device_type.TECHNIC_LARGE_LINEAR_MOTOR:``.
""",
        notes={
            name: "Use it with :meth:`lpf2.local.port.forceDeviceType` (drives raw PWM)."
            for name in ("EV3_MEDIUM_MOTOR", "EV3_LARGE_MOTOR")
        },
    ),
    Module(
        "alerts",
        "HubAlertType",
        "Warnings a hub can show in a LEGO app, for :meth:`lpf2.hub_emulation.setAlert`.",
        leave_out=("END",),
    ),
    Module("battery_type", "BatteryType", "Kinds of batteries a hub can report."),
    Module(
        "button_state",
        "ButtonState",
        """\
Button states reported by LEGO hubs and remotes.

``PRESSED`` / ``RELEASED`` are for a hub's button; ``UP`` / ``DOWN`` /
``STOP`` are the + / - / red buttons on a Powered Up remote.
""",
    ),
    Module(
        "color",
        "ColorIDX",
        """\
Named colors for lights and color sensors.

Use them like ``hub.led.setColorIdx(color.RED)`` after
``from lpf2 import color``, or compare what a color sensor sees:
``if sensor.getColorIdx() == color.BLUE: ...``
""",
    ),
    Module(
        "hub_property",
        "HubPropertyType",
        """\
Facts you can ask a connected LEGO hub about, with :meth:`lpf2.hub.getHubPropStr`.

Missing on boards without Bluetooth (ESP32-S2, ESP32-P4).
""",
        leave_out=("END",),
        guard="CONFIG_BT_NIMBLE_ENABLED",
        notes={"BATTERY_TYPE": "See :mod:`lpf2.battery_type`."},
    ),
    Module("port_num.controlplus", "ControlPlusHubPort", "Port numbers for the Technic Control+ hub."),
    Module("port_num.duplotrain", "DuploTrainHubPort", "Port numbers for the Duplo Train base hub."),
    Module("port_num.movehub", "MoveHubPort", "Port numbers for the Boost Move Hub."),
    Module("port_num.poweredup", "PoweredUpHubPort", "Port numbers for the Powered-Up 2-port hub."),
    Module(
        "port_num.poweredupremote",
        "PoweredUpRemoteHubPort",
        "Port numbers for the Powered-Up remote control.",
    ),
    Module("port_num.mario", "MarioHubPort", "Port numbers for the LEGO Super Mario hub."),
    Module(
        "port_expander.port_num",
        "PortExpander::PortNum",
        "Port numbers on a port expander, for :meth:`lpf2.devices.port_expander.getPort`.",
        header=EXPANDER,
        guard="LPF2_HAS_PORT_EXPANDER",
        c_name="port_expander_port_num",
    ),
]

# Python packages whose modules are all made here: name -> docstring.
PACKAGES = {
    "port_num": """\
Port numbers for other LEGO hubs, used with :meth:`lpf2.hub.getPort`.

Each kind of hub has its own list, e.g. ``lpf2.port_num.poweredup.A``
or ``lpf2.port_num.controlplus.D``.
""",
}


class GenError(Exception):
    """A mistake in a source file; the message says where."""


@dataclass
class Enumerator:
    name: str
    value: int
    literal: str  # as written in the header, or the value
    text: str


ENUM_RE = r"\benum\b(?:\s+(?:class|struct)\b)?\s*{name}\s*(?::[^{{;]*)?\{{(?P<body>.*?)\n\s*\}}{tail}"
ENTRY_RE = re.compile(r"(?P<name>\w+)\s*(?:=\s*(?P<value>[^,/\s]+))?\s*,?\s*(?:///<\s*(?P<text>.*?)\s*)?$")


def parse_enum(source, name, where, typedef=False):
    """Enumerators of one C++ enum; `typedef`: written as `typedef enum { } name;`."""
    if typedef:
        pattern = r"\btypedef\s+enum\s*\{(?P<body>[^{}]*)\}\s*" + re.escape(name) + r"\s*;"
    else:
        pattern = ENUM_RE.format(name=re.escape(name), tail=r"\s*;")
    found = re.search(pattern, source, re.S)
    if not found:
        raise GenError(f"{where}: no enum {name}")
    body = re.sub(r"/\*.*?\*/", "", found["body"], flags=re.S)
    out = []
    for raw in body.splitlines():
        line = raw.strip()
        if line.startswith("///<") and out:  # the text goes on
            out[-1].text = f"{out[-1].text} {line[4:].strip()}".strip()
            continue
        if not line or line.startswith("//"):
            continue
        if "///<" not in line:
            line = line.split("//")[0].strip()
        entry = ENTRY_RE.fullmatch(line)
        if not entry:
            raise GenError(f"{where}: {name}: one enumerator per line, cannot read '{line}'")
        literal = entry["value"]
        if literal is None:
            value = out[-1].value + 1 if out else 0
            literal = str(value)
        else:
            try:
                value = int(literal, 0)
            except ValueError:
                raise GenError(f"{where}: {name}::{entry['name']}: value '{literal}' is no number") from None
        out.append(Enumerator(entry["name"], value, literal, entry["text"] or ""))
    return out


def require_texts(enumerators, name, where):
    missing = [e.name for e in enumerators if not e.text]
    if missing:
        raise GenError(f"{where}: {name}: no '///< text' behind {', '.join(missing)}")


def docstring(text):
    """`text` as a docstring, wrapped when it is one long line."""
    if "\n" not in text and len(text) > 90:
        text = "\n".join(textwrap.wrap(text, 78, break_long_words=False, break_on_hyphens=False))
    return f'"""{text}"""'


def update_files(files, root, check, command):
    """Write {path: text}, or with `check` only compare. Returns the exit code."""
    changed = [p for p, text in files.items() if not p.exists() or p.read_text(encoding="utf-8") != text]
    for path in changed:
        print(f"{'out of date' if check else 'wrote'}: {path.relative_to(root)}")
        if not check:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(files[path], encoding="utf-8")
    if check and changed:
        print(f"run: {command}")
        return 1
    print(f"{len(files)} files up to date" if not changed else f"{len(files) - len(changed)} other files up to date")
    return 0


def stub_text(module, enumerators):
    source = module.header.rsplit("/", 1)[-1]
    lines = [f"# Generated by tools/gen_enums.py from {source}, do not edit.", docstring(module.doc), ""]
    for e in enumerators:
        text = " ".join(filter(None, (e.text, module.notes.get(e.name))))
        lines += [f"{e.name}: int = {e.literal}", docstring(text)]
    return "\n".join(lines) + "\n"


def package_text(package, doc):
    names = [m.name.split(".")[1] for m in MODULES if m.name.startswith(package + ".")]
    lines = ["# Generated by tools/gen_enums.py, do not edit.", docstring(doc), ""]
    lines += [f"from lpf2.{package} import {n} as {n}" for n in names]
    return "\n".join(lines) + "\n"


def cpp_text(tables):
    out = [
        "// Generated by tools/gen_enums.py from the enums of Lpf2 and Lpf2-ext, do not edit.",
        '#include "mod_types.h"',
        "",
        'extern "C" {',
        "",
    ]
    for module, enumerators in tables:
        if module.guard:
            out.append(f"#if {module.guard}")
        out.append(f"/* --- lpf2.{module.name} --- */")
        out.append(f"LPF2_DEFINE_MOD_WITH_GLOB({module.symbol},")
        out.append(",\n".join(f"    LPF2_REG({e.name}, Lpf2::{module.enum}::{e.name})" for e in enumerators))
        out.append(");")
        if module.guard:
            out.append(f"#endif // {module.guard}")
        out.append("")
    for package in PACKAGES:
        members = [m for m, _ in tables if m.name.startswith(package + ".")]
        out.append(f"/* --- lpf2.{package} --- */")
        out.append(f"LPF2_DEFINE_MOD_WITH_GLOB({package},")
        out.append(",\n".join(f"    LPF2_GET_LPF2_MOD_REG({m.symbol})" for m in members))
        out += [");", ""]
    out.append('} // extern "C"')
    return "\n".join(out) + "\n"


def generate(includes, optional=()):
    """{path: text} of all files. Without a header in `optional`, its stubs are left out."""
    stubs = ROOT / "stubs" / "lpf2"
    sources = {}
    for header in {m.header for m in MODULES}:
        path = next((d / header for d in includes if (d / header).is_file()), None)
        if path is None and header in optional:
            print(f"{header} is not there: its enums are not compared")
            continue
        if path is None:
            raise GenError(f"{header} not found in {', '.join(map(str, includes))}")
        sources[header] = path.read_text(encoding="utf-8")

    tables = []
    for module in MODULES:
        if module.header not in sources:  # the binding table still has to fit the stub
            stub = (stubs / (module.name.replace(".", "/") + ".pyi")).read_text(encoding="utf-8")
            tables.append((module, [SimpleNamespace(name=n) for n in re.findall(r"^(\w+): int", stub, re.M)]))
            continue
        found = parse_enum(sources[module.header], module.enum.split("::")[-1], module.header)
        names = {e.name for e in found}
        for name in (*module.leave_out, *module.notes):
            if name not in names:
                raise GenError(f"MODULES: {module.name}: {module.enum} has no {name}")
        exported = [e for e in found if e.name not in module.leave_out]
        require_texts(exported, module.enum, module.header)
        for e in exported:
            if not 0 <= e.value <= 255:  # LPF2_REG casts to uint8_t
                raise GenError(f"{module.header}: {module.enum}::{e.name} = {e.value} does not fit into 8 bits")
        tables.append((module, exported))

    files = {ROOT / "mod_enums.cpp": cpp_text(tables)}
    for module, enumerators in tables:
        if module.header not in sources:
            continue
        files[stubs / (module.name.replace(".", "/") + ".pyi")] = stub_text(module, enumerators)
    for package, doc in PACKAGES.items():
        files[stubs / package / "__init__.pyi"] = package_text(package, doc)
    return files


def main():
    lib = ROOT.parent.parent / "lib"
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--check", action="store_true", help="write nothing, exit 1 if a file is out of date")
    parser.add_argument("--lpf2", type=Path, default=lib / "Lpf2", help="folder of the Lpf2 library")
    parser.add_argument("--lpf2-ext", type=Path, default=lib / "Lpf2-ext", help="folder of Lpf2-ext")
    args = parser.parse_args()
    try:
        files = generate([args.lpf2 / "include", args.lpf2_ext / "include"],
                         optional=[EXPANDER] if args.check else [])
    except GenError as e:
        print(f"gen_enums.py: {e}", file=sys.stderr)
        return 1
    return update_files(files, ROOT, args.check, "python3 tools/gen_enums.py (in the bindings' folder)")


if __name__ == "__main__":
    sys.exit(main())
