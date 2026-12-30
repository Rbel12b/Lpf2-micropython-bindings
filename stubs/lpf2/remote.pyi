"""The ports of other LEGO hubs, see :meth:`lpf2.hub.getPort`.

Missing on boards without Bluetooth (ESP32-S2, ESP32-P4).
"""

from lpf2 import port as _port

class port(_port):
    """A port of another hub. You don't create these: :meth:`lpf2.hub.getPort` returns them.

    Everything from :class:`lpf2.port` works here too.
    """
