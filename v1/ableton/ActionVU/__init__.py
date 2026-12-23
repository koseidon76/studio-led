import socket
import struct

from _Framework.ControlSurface import ControlSurface


def create_instance(c_instance):
    return ActionVU(c_instance)


class ActionVU(ControlSurface):
    def __init__(self, c_instance):
        super().__init__(c_instance)
        self._vu = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._vu.setblocking(False)
        self._meter_track = self.song().master_track
        self._meter_hooks = []
        for prop in ("output_meter_left", "output_meter_right"):
            try:
                remove = getattr(self._meter_track, "remove_" + prop + "_listener")
                getattr(self._meter_track, "add_" + prop + "_listener")(
                    self._meter_changed
                )
                self._meter_hooks.append(remove)
            except (AttributeError, RuntimeError, TypeError):
                self.log_message("ActionVU: polling " + prop)

    def _meter_changed(self):
        track = self._meter_track
        try:
            self._vu.sendto(
                struct.pack("<ff", track.output_meter_left, track.output_meter_right),
                ("127.0.0.1", 41364),
            )
        except OSError:
            pass

    def update_display(self):
        super().update_display()
        self._meter_changed()

    def disconnect(self):
        for remove in self._meter_hooks:
            try:
                remove(self._meter_changed)
            except (RuntimeError, ValueError):
                pass
        self._vu.close()
        super().disconnect()
