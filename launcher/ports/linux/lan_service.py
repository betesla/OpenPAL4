"""ctypes adapter for the Linux launcher's private LAN service library."""
import ctypes
import json
from pathlib import Path


class LanService:
    def __init__(self, root, save_directory, state_directory, name="OpenPAL4", library_path=None, ui_directory=None):
        path = Path(library_path) if library_path else Path(__file__).resolve().with_name("libopenpal4_lan.so")
        self.library = ctypes.CDLL(str(path))
        self._bind()
        self.handle = self.library.pal4_lan_create(
            self._bytes(root), self._bytes(save_directory), self._bytes(state_directory), self._bytes(name),
            self._bytes(ui_directory or ""))
        if not self.handle:
            error = self.library.pal4_lan_create_error()
            raise RuntimeError(error.decode("utf-8", "replace") if error else "LAN service initialization failed")

    @staticmethod
    def _bytes(value):
        return str(value).encode("utf-8")

    def _bind(self):
        pointer = ctypes.c_void_p
        char = ctypes.c_char_p
        specs = {
            "pal4_lan_create": (pointer, [char, char, char, char, char]),
            "pal4_lan_create_error": (char, []),
            "pal4_lan_destroy": (None, [pointer]),
            "pal4_lan_state_json": (char, [pointer]),
            "pal4_lan_last_error": (char, [pointer]),
            "pal4_lan_configure": (ctypes.c_int, [pointer, ctypes.c_int, ctypes.c_int, ctypes.c_int]),
            "pal4_lan_discover": (ctypes.c_int, [pointer, char]),
            "pal4_lan_pair": (ctypes.c_int, [pointer, char]),
            "pal4_lan_confirm": (ctypes.c_int, [pointer, ctypes.c_int, char]),
            "pal4_lan_forget": (ctypes.c_int, [pointer, char]),
            "pal4_lan_fetch_data": (ctypes.c_int, [pointer, char]),
            "pal4_lan_sync": (ctypes.c_int, [pointer, char]),
            "pal4_lan_cancel": (ctypes.c_int, [pointer]),
            "pal4_lan_pause": (ctypes.c_int, [pointer]),
            "pal4_lan_resume": (ctypes.c_int, [pointer]),
        }
        for name, (result, arguments) in specs.items():
            function = getattr(self.library, name)
            function.restype = result
            function.argtypes = arguments

    def _call(self, name, *arguments):
        result = getattr(self.library, "pal4_lan_" + name)(self.handle, *arguments)
        if result != 0:
            error = self.library.pal4_lan_last_error(self.handle)
            raise RuntimeError(error.decode("utf-8", "replace") if error else "LAN operation failed")

    def state(self):
        payload = self.library.pal4_lan_state_json(self.handle)
        if not payload:
            raise RuntimeError("LAN service returned an empty state")
        return json.loads(payload.decode("utf-8"))

    def configure(self, enabled, share_data, auto_sync):
        self._call("configure", int(enabled), int(share_data), int(auto_sync))

    def discover(self, ipv4=""):
        self._call("discover", self._bytes(ipv4))

    def pair(self, peer_id):
        self._call("pair", self._bytes(peer_id))

    def confirm(self, accept, displayed_code):
        self._call("confirm", int(accept), self._bytes(displayed_code))

    def forget(self, peer_id):
        self._call("forget", self._bytes(peer_id))

    def fetch_data(self, peer_id):
        self._call("fetch_data", self._bytes(peer_id))

    def sync(self, peer_id):
        self._call("sync", self._bytes(peer_id))

    def cancel(self):
        self._call("cancel")

    def pause(self):
        self._call("pause")

    def resume(self):
        self._call("resume")

    def close(self):
        handle, self.handle = self.handle, None
        if handle:
            self.library.pal4_lan_destroy(handle)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
