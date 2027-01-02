"""Upload files or folders under the PAL4 directories over P4Dev USB."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import sys
import time

VID = 0x057E
PID = 0x3000
INTERFACE = (0xFF, 0x50, 0x34)
HEADER_SIZE = 128
CHUNK_BYTES = 64 * 1024
LEGACY_GROUPS = {
    "shader": ("vulkan", "shaders"),
    "ui": ("pal4", "ui/rmlui"),
    "data": ("pal4", "gamedata"),
    "mod": ("vulkan", "mods"),
}


def inspect_file(file):
    digest = hashlib.sha256()
    size = 0
    with file.open("rb") as source:
        for chunk in iter(lambda: source.read(CHUNK_BYTES), b""):
            size += len(chunk)
            if size > 0xFFFFFFFF:
                raise ValueError(f"{file} exceeds the SD file limit")
            digest.update(chunk)
    return size, digest.hexdigest()


def prepare_files(sources, destination, prefix):
    files = []
    seen = set()
    for source in sources:
        remote = PurePosixPath(prefix) / (destination or source.name)
        if source.is_dir():
            entries = [(file, remote / file.relative_to(source).as_posix())
                       for file in sorted(source.rglob("*")) if file.is_file()]
        elif source.is_file():
            entries = [(source, remote)]
        else:
            raise ValueError(f"File or folder not found: {source}")
        for file, relative in entries:
            path = relative.as_posix()
            key = path.casefold()
            if key in seen:
                raise ValueError(f"Duplicate destination: {path}")
            if relative.is_absolute() or ".." in relative.parts:
                raise ValueError(f"Expected a path relative to the PAL4 root: {path}")
            encoded = path.encode("utf-8")
            if not 0 < len(encoded) <= 512:
                raise ValueError(f"Resource path exceeds 512 UTF-8 bytes: {path}")
            seen.add(key)
            files.append((file, encoded, *inspect_file(file)))
    if not files:
        raise ValueError("No files to upload")
    return files


def open_upload_interface():
    import libusb_package
    import usb.core
    import usb.util

    backend = libusb_package.get_libusb1_backend()
    if backend is None:
        raise RuntimeError("Could not load libusb from libusb-package")

    def claim(*, redirected=False):
        candidates = {}
        for device in usb.core.find(find_all=True, backend=backend, idVendor=VID, idProduct=PID):
            # Read descriptors before opening a device. Other Switch homebrew
            # can share this VID/PID and must not be redirected by UsbDk.
            for config in device:
                for interface in config:
                    fields = (interface.bInterfaceClass, interface.bInterfaceSubClass,
                              interface.bInterfaceProtocol)
                    if fields == INTERFACE and interface.bAlternateSetting == 0:
                        # UsbDk can enumerate one physical device twice. An
                        # address is unique within its USB bus.
                        location = (device.bus, device.address)
                        if None in location:
                            location = (id(device),)
                        key = (*location, config.bConfigurationValue, interface.bInterfaceNumber)
                        candidates.setdefault(key, (device, config, interface))
        if len(candidates) > 1:
            raise RuntimeError("More than one P4Dev USB interface is present")
        if not candidates:
            return None
        device, config, interface = next(iter(candidates.values()))
        try:
            if redirected:
                # UsbDk reports a zero-based index where PyUSB expects the
                # configuration value. Give PyUSB the matched descriptor.
                device.set_configuration(config)
            usb.util.claim_interface(device, interface.bInterfaceNumber)
        except BaseException:
            usb.util.dispose_resources(device)
            raise
        return device, interface

    detail = []
    try:
        opened = claim()
        if opened:
            return (*opened, "libusb")
    except (usb.core.USBError, NotImplementedError) as error:
        detail.append(f"default backend: {error}")

    if sys.platform == "win32":
        # PyUSB wraps the native context. Make the documented Windows backend
        # selection before opening any device on that context.
        import ctypes

        set_option = getattr(backend.lib, "libusb_set_option", None)
        if set_option:
            set_option.argtypes = [ctypes.c_void_p, ctypes.c_int]
            set_option.restype = ctypes.c_int
            use_usbdk = 1  # LIBUSB_OPTION_USE_USBDK
            status = set_option(backend.ctx, use_usbdk)
            if status == 0:
                try:
                    opened = claim(redirected=True)
                    if opened:
                        return (*opened, "UsbDk")
                except (usb.core.USBError, NotImplementedError) as error:
                    detail.append(f"UsbDk: {error}")
            else:
                detail.append(f"UsbDk unavailable ({status})")

    message = "No accessible P4Dev interface. Select USB upload on P4Dev and connect a data cable."
    if detail:
        message += " " + " | ".join(detail)
    raise RuntimeError(message)


def upload(files, root):
    import usb.util

    device, interface, backend_name = open_upload_interface()
    print(f"Connected to P4Dev via {backend_name}.", flush=True)
    try:
        endpoints = {
            usb.util.endpoint_direction(ep.bEndpointAddress): ep for ep in interface
            if usb.util.endpoint_type(ep.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK
        }
        receiver = endpoints[usb.util.ENDPOINT_OUT]
        sender = endpoints[usb.util.ENDPOINT_IN]

        def send(data):
            if receiver.write(data, timeout=10000) != len(data):
                raise IOError("Short USB write")

        def header(line):
            send(line.encode("ascii").ljust(HEADER_SIZE, b"\0"))

        def reply(key, timeout=10000):
            response = json.loads(bytes(sender.read(4096, timeout=timeout)))
            if response.get(key) is not True:
                raise RuntimeError(response.get("error", "P4Dev 1.7 or later is required"))
            return response

        start = time.monotonic()
        for index, (file, remote, size, digest) in enumerate(files, 1):
            with file.open("rb") as source:
                header(f"PAL4FILE1 {size} {digest} {root} {len(remote)}")
                reply("path")
                send(remote)
                reply("ready")
                remaining = size
                while remaining:
                    chunk = source.read(min(CHUNK_BYTES, remaining))
                    if not chunk:
                        raise IOError("File changed during upload")
                    send(chunk)
                    remaining -= len(chunk)
                if reply("ok", 120000).get("sha256") != digest:
                    raise RuntimeError("Device SHA-256 verification failed")
            print(f"[{index}/{len(files)}] {remote.decode()} ({size:,} bytes)", flush=True)
        header("PAL4END1")
        reply("done")
        print(f"P4Dev verified {len(files)} file(s) in {time.monotonic() - start:.1f}s.")
    finally:
        usb.util.dispose_resources(device)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", type=Path, nargs="*", help="Files or folders to upload")
    parser.add_argument("--probe", action="store_true", help="Find and open P4Dev USB without uploading")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--root", choices=("pal4", "vulkan"))
    selection.add_argument("--kind", choices=("nro", *LEGACY_GROUPS), help="Compatibility alias for a PAL4 subdirectory")
    parser.add_argument("--path", help="Relative destination for one source")
    args = parser.parse_args()
    if not args.sources and not args.probe:
        parser.error("supply a source or use --probe")
    if args.probe and (args.sources or args.root or args.kind or args.path):
        parser.error("--probe does not accept upload arguments")
    if args.path and len(args.sources) != 1:
        parser.error("--path requires exactly one source")
    root, prefix = args.root or "pal4", ""
    destination = args.path
    if args.kind == "nro" or (
        not (args.root or args.kind or args.path) and len(args.sources) == 1
        and args.sources[0].is_file() and args.sources[0].suffix.lower() == ".nro"
    ):
        root, destination = "vulkan", destination or "pal4_vulkan.nro"
    elif args.kind:
        root, prefix = LEGACY_GROUPS[args.kind]
    try:
        if args.probe:
            import usb.util

            device, _interface, backend_name = open_upload_interface()
            usb.util.dispose_resources(device)
            print(f"P4Dev USB is accessible via {backend_name}.")
            return
        upload(prepare_files(args.sources, destination, prefix), root)
    except ImportError:
        parser.exit(1, "Install USB dependencies with: py -3 -m pip install pyusb libusb-package\n")
    except (OSError, ValueError, RuntimeError, KeyError) as error:
        parser.exit(1, f"P4Dev USB: {error}\n")


if __name__ == "__main__":
    main()
