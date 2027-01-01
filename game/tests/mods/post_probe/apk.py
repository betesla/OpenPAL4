"""Build or run one private, self-instrumenting Android Vulkan probe."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import uuid
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ABIS = ("arm64-v8a", "x86_64")
PREFIX = "org.pal4.probe.post.t"
RUNNER = "org.pal4.probe.post.Probe"


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def save(path, data):
    path.write_text(json.dumps(data, indent=2), encoding="utf-8")


def stage(root, sets, package):
    assets = root / "assets"
    assets.mkdir()
    identity = json.loads((sets / "identity.json").read_bytes())
    for name in ("bloom", "halation"):
        folder = sets / name
        lock = (folder / "profile.lock").read_bytes()
        require(sha(lock) == identity["plans"][name], "lock differs from PC")
        plan = json.loads(lock)
        ids = {"pal4.base", "demo.bloom"}
        if name == "halation":
            ids.add("demo.halation")
        require(set(plan["packages"]) == ids, "unexpected active packages")
        require(plan["resources"]["render/pass/composite"] == "demo." + name, "wrong provider")
        for file in ("profile.lock", "trust.json"):
            (assets / (name + "-" + file)).write_bytes((folder / file).read_bytes())
        for key in ids:
            data = (folder / "library" / (key + ".p4mod")).read_bytes()
            require(sha(data) == identity["inputs"][key]["sha256"] == plan["packages"][key]["digest"],
                    "wrong signed bytes: " + key)
            (assets / (name + "-" + key + ".p4mod")).write_bytes(data)
    (root / "AndroidManifest.xml").write_text(f"""<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="{package}">
    <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35"/>
    <application android:testOnly="true" android:debuggable="true" android:allowBackup="false" android:extractNativeLibs="true"/>
    <instrumentation android:name="{RUNNER}" android:targetPackage="{package}"/>
</manifest>""", encoding="utf-8")
    return identity


def build(args):
    root = args.out.resolve()
    root.mkdir(parents=True, exist_ok=False)
    package = PREFIX + uuid.uuid4().hex
    identity = stage(root, args.sets, package)
    sdk = args.sdk.resolve()
    cm = sdk / "cmake/3.31.6/bin"
    bt = sdk / "build-tools/35.0.0"
    platform = sdk / "platforms/android-35/android.jar"
    jdk = args.jdk.resolve() / "bin"
    java = jdk / "java.exe"
    native = root / "native"

    def call(*cmd):
        subprocess.run(list(map(str, cmd)), cwd=root, check=True)

    call(cm / "cmake.exe", "-S", HERE, "-B", native, "-G", "Ninja",
         "-DCMAKE_MAKE_PROGRAM=" + (cm / "ninja.exe").as_posix(),
         "-DCMAKE_TOOLCHAIN_FILE=" + (sdk / "ndk/27.2.12479018/build/cmake/android.toolchain.cmake").as_posix(),
         "-DANDROID_ABI=" + args.abi, "-DANDROID_PLATFORM=android-30", "-DANDROID_STL=c++_static",
         "-DCMAKE_BUILD_TYPE=Release", "-DPAL4_POST_APK=ON", "-DPAL4_MOD_DEPS=" + args.deps.resolve().as_posix())
    call(cm / "cmake.exe", "--build", native, "--target", "post_probe", "-j" + str(args.jobs))
    lib = (native / "libpost_probe.so").read_bytes()
    machine = {"arm64-v8a": 183, "x86_64": 62}[args.abi]
    require(lib[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<H", lib, 18)[0] == machine,
            "Unexpected ELF architecture for " + args.abi)
    for folder in ("classes", "dex"):
        (root / folder).mkdir()
    call(jdk / "javac.exe", "-encoding", "UTF-8", "--release", "8", "-classpath", platform,
         "-d", "classes", HERE / "Probe.java")
    call(java, "-cp", bt / "lib/d8.jar", "com.android.tools.r8.D8", "--thread-count", str(args.jobs),
         "--min-api", "30", "--lib", platform, "--output", "dex", "classes/org/pal4/probe/post/Probe.class")
    call(bt / "aapt2.exe", "link", "-I", platform, "--manifest", "AndroidManifest.xml", "-o", "raw.apk")
    with zipfile.ZipFile(root / "raw.apk", "a", compression=zipfile.ZIP_DEFLATED) as apk:
        apk.write(root / "dex/classes.dex", "classes.dex")
        apk.writestr("lib/"+args.abi+"/libpost_probe.so", lib)
        for file in sorted((root / "assets").iterdir()):
            apk.write(file, "assets/" + file.name)
    call(bt / "zipalign.exe", "4", "raw.apk", "aligned.apk")
    # Disposable test identity: do not touch a developer or distribution keystore.
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        store = Path(tmp) / "local.p12"
        call(jdk / "keytool.exe", "-genkeypair", "-alias", "test", "-keyalg", "RSA", "-keysize", "2048",
             "-keystore", store, "-storepass", "local-test", "-keypass", "local-test",
             "-dname", "CN=Private GPU Probe", "-validity", "7", "-noprompt")
        call(java, "-jar", bt / "lib/apksigner.jar", "sign", "--ks", store, "--ks-pass", "pass:local-test",
             "--out", "probe.apk", "aligned.apk")
    call(java, "-jar", bt / "lib/apksigner.jar", "verify", "probe.apk")
    save(root / "fixture.json", dict(package=package, abi=args.abi, plans=identity["plans"], inputs=identity["inputs"],
         apkSha256=sha((root / "probe.apk").read_bytes()), librarySha256=sha(lib)))
    print(package, root / "probe.apk")


def png(data):
    def u32(x):
        return struct.pack(">I", x)

    def chunk(t, b):
        return u32(len(b)) + t + b + u32(zlib.crc32(t+b))
    raster = b"".join(b"\0" + data[i:i+1024] for i in range(0, len(data), 1024))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", u32(256) + u32(128) + bytes((8, 6, 0, 0, 0)))
            + chunk(b"IDAT", zlib.compress(raster)) + chunk(b"IEND", b""))


def verify(proof, fixture, fetch, out):
    require(proof["ok"] and proof["compiledAbi"] == fixture["abi"] and (proof["width"], proof["height"]) == (256, 128),
            "not the expected native probe")
    for name in ("baseline", "bloom", "halation", "restored"):
        if name in ("bloom", "halation"):
            row = proof[name]
            require(row["lockSha256"] == fixture["plans"][name], "not the same PC lock")
            require(row["frames"] == 2 and row["bytes"] > 0 and
                    row["order"] == ["highlights", "horizontal", "vertical", "composite"] and
                    row["origins"][-1] == "demo." + name + "/render/pass/composite", "wrong graph")
            expected = row["hash"]
        else:
            expected = proof[name]
        data = fetch(name + ".rgba")
        require(len(data) == 256*128*4 and sha(data) == expected, "bad readback: " + name)
        (out / (name + ".rgba")).write_bytes(data)
        (out / (name + ".png")).write_bytes(png(data))
    require(proof["restored"] == proof["baseline"] and
            len({proof["baseline"], proof["bloom"]["hash"], proof["halation"]["hash"]}) == 3 and
            proof["bloom"]["fallback"] == proof["bloom"]["hash"] and
            proof["bloom"]["rejected"] == "post input aliases output", "unexpected fallback or rollback")


def run(args):
    root = args.out.resolve()
    fixture = json.loads((root / "fixture.json").read_bytes())
    package = fixture["package"]
    require(re.fullmatch(re.escape(PREFIX) + "[0-9a-f]{32}", package), "unexpected package")
    apk = root / "probe.apk"
    require(sha(apk.read_bytes()) == fixture["apkSha256"], "APK changed")
    info = subprocess.check_output([args.sdk / "build-tools/35.0.0/aapt2.exe", "dump", "badging", apk])
    require(("package: name='" + package + "'").encode() in info, "wrong APK identity")
    out = root / ("run-" + uuid.uuid4().hex)
    out.mkdir()
    print(out, package, flush=True)

    def adb(*cmd, binary=False):
        result = subprocess.run([args.sdk / "platform-tools/adb.exe", "-s", args.serial, *cmd],
                                capture_output=True, timeout=180)
        require(result.returncode == 0, (result.stdout + result.stderr).decode("utf8", "replace")[:2000])
        return result.stdout if binary else result.stdout.decode("utf8", "replace").strip()

    def fetch(file):
        return adb("exec-out", "run-as", package, "cat", "cache/post/" + file, binary=True)

    def present():
        return ("package:" + package) in adb("shell", "pm", "list", "packages", "-u", package).splitlines()

    props = {key: adb("shell", "getprop", key) for key in
             ("ro.product.cpu.abi", "ro.product.cpu.abilist", "ro.dalvik.vm.native.bridge", "ro.build.version.sdk")}
    save(out / "device.json", props)
    abi = fixture["abi"]
    require(abi in ABIS and abi in props["ro.product.cpu.abilist"].split(","), "Missing ABI: " + str(props))
    require(not present(), "test package already present, refusing to update or remove")
    # No -r. Never remove an APK if this invocation did not install it.
    response = adb("install", "--no-incremental", "-t", "--user", "0", "--abi", abi, apk)
    require("Success" in response, response)
    try:
        (out / "package.txt").write_text(adb("shell", "dumpsys", "package", package), encoding="utf8")
        report = adb("shell", "am", "instrument", "--user", "0", "-w", package + "/" + RUNNER)
        (out / "instrument.txt").write_text(report, encoding="utf8")
        require("INSTRUMENTATION_CODE: -1" in report and "INSTRUMENTATION_RESULT: post=PASS" in report, report)
        raw = fetch("proof.json")
        (out / "native.json").write_bytes(raw)
        proof = json.loads(raw)
        verify(proof, fixture, fetch, out)
        proof.update(serial=args.serial, properties=props, fixture=fixture)
        save(out / "proof.json", proof)
        print(json.dumps(proof), flush=True)
    finally:
        result = adb("uninstall", package)
        require("Success" in result and not present(), "could not remove test APK: " + result)
        (out / "cleanup.txt").write_text(package + ": removed\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "run"))
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, default=Path("H:/PAL4/Tools/android/sdk"))
    parser.add_argument("--jdk", type=Path, default=Path("H:/PAL4/Tools/android/jdk-17.0.20.1+1"))
    parser.add_argument("--deps", type=Path, default=Path("I:/PAL4/objs/mod-s1/deps"))
    parser.add_argument("--jobs", type=int, choices=range(1, 11), default=4)
    parser.add_argument("--sets", type=Path)
    parser.add_argument("--serial")
    parser.add_argument("--abi", choices=ABIS, default=ABIS[0], help="build only; run uses the recorded APK ABI")
    args = parser.parse_args()
    if args.action == "build":
        if not args.sets:
            parser.error("build requires --sets")
        build(args)
    else:
        if not args.serial:
            parser.error("run requires --serial")
        run(args)
