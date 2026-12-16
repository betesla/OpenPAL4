"""Choose a private 800x600 client area without activating a window or moving the pointer."""
import json


def placement(displays, cursor):
    # Bounds can be DPI virtualized; only the current display mode identifies 4K.
    for name, primary, mode, bounds in displays:
        if primary or mode != (3840, 2160):
            continue
        left, top, right, bottom = bounds
        for x in (left + 92, left + 1152):
            y = top + 153
            if x + 864 > right or y + 664 > bottom:
                continue
            if x - 64 <= cursor[0] <= x + 864 and y - 64 <= cursor[1] <= y + 664:
                continue
            return dict(device=name, x=x, y=y, bounds=bounds)
    raise RuntimeError("No available 3840x2160 secondary display; not launching a visible test")


def current_placement():
    import ctypes
    import win32api
    import win32con

    dpi = ctypes.windll.user32.SetThreadDpiAwarenessContext
    dpi.argtypes = [ctypes.c_void_p]
    dpi.restype = ctypes.c_void_p
    previous = dpi(-4)  # PER_MONITOR_AWARE_V2, limited to this enumeration.
    if not previous:
        raise ctypes.WinError()
    try:
        displays = []
        for handle, _, _ in win32api.EnumDisplayMonitors():
            info = win32api.GetMonitorInfo(handle)
            name = info["Device"]
            mode = win32api.EnumDisplaySettings(name, win32con.ENUM_CURRENT_SETTINGS)
            displays.append((name, info["Flags"] & 1, (mode.PelsWidth, mode.PelsHeight),
                             info["Monitor"]))
        return placement(displays, win32api.GetCursorPos())
    finally:
        dpi(previous)


if __name__ == "__main__":
    print(json.dumps(current_placement()))
