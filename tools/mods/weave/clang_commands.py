"""Obtain frontend arguments from CMake's Android database and MSVC Ninja edges."""
import ctypes
import json
import os
from pathlib import Path
import re
import shlex

ROOT = Path(__file__).resolve().parents[3]


def argv(command):
    if os.name != "nt":
        return shlex.split(command)
    count = ctypes.c_int()
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.restype = ctypes.POINTER(ctypes.c_wchar_p)
    args = split(command, ctypes.byref(count))
    if not args:
        raise OSError("invalid command line")
    try:
        return args[:count.value]
    finally:
        ctypes.windll.kernel32.LocalFree(args)


def remap(value, mirror):
    # Do not analyze already instrumented bodies or mirror headers. Build
    # outputs (SPIR-V incs, generated platform headers) stay on the real path.
    value = value.replace("\\", "/")
    return value.replace(mirror.as_posix()+"/", ROOT.as_posix()+"/").replace(
        "-I"+mirror.as_posix(), "-I"+ROOT.as_posix())


def android_commands(build):
    data = json.loads((build/"compile_commands.json").read_bytes())
    commands = {}
    for row in data:
        filename = Path(row["file"])
        if not filename.is_absolute():
            filename = Path(row["directory"])/filename
        key = source_key(filename)
        if not key:
            continue
        raw = row.get("arguments") or argv(row["command"])
        compiler = Path(raw[0])
        mirror = filename.parents[len(Path(key).parts)-1]
        args = []
        skip = False
        for token in raw[1:]:
            if skip:
                skip = False
            elif token in ("-o","-MF","-MT","-MQ"):
                skip = True
            elif token in ("-c","-MD","-MMD","-g","-Werror") or Path(token)==filename:
                continue
            else:
                args.append(remap(token,mirror))
        resources = list((compiler.parent.parent/"lib"/"clang").glob("*/include/stddef.h"))
        if len(resources)!=1:
            raise ValueError(f"expected one NDK Clang resource directory: {compiler}")
        args += ["-resource-dir="+resources[0].parents[1].as_posix(),"-Wno-error",
                 "-working-directory="+row["directory"]]
        commands.setdefault(key, (compiler, args))
    return commands


def source_key(path):
    for i, part in enumerate(path.parts):
        if part=="game" and path.suffix in (".cc",".cpp") and i+1<len(path.parts) and path.parts[i+1] in (
                "app","core","media","render","ui","ports"):
            return Path(*path.parts[i:]).as_posix()
    return None


def windows_commands(build,compiler):
    cache = (build/"CMakeCache.txt").read_text(encoding="utf-8")
    msvc = Path(re.search(r"(?m)^CMAKE_CXX_COMPILER:\w+=(.+)$",cache)[1]).parents[3]
    kits = Path(os.environ.get("WindowsSdkDir",r"C:\Program Files (x86)\Windows Kits\10"))/"Include"
    sdk = kits/os.environ["WindowsSDKVersion"].strip("\\/") if os.environ.get("WindowsSDKVersion") else max(
        (d for d in kits.iterdir() if (d/"um"/"Windows.h").exists()),key=lambda p:tuple(map(int,p.name.split("."))))
    system = [msvc/"include",*(sdk/name for name in ("ucrt","shared","um","winrt","cppwinrt"))]
    if not all(d.is_dir() for d in system):
        raise ValueError("MSVC or SDK headers unavailable")
    resources = list((compiler.parent.parent/"lib"/"clang").glob("*/include/stddef.h"))
    if len(resources)!=1:
        raise ValueError("missing frontend resources")
    commands = {}
    with (build/"build.ninja").open(encoding="utf-8") as f:
        for line in f:
            if not line.startswith("build ") or ".obj: CXX_COMPILER" not in line:
                continue
            filename = Path(line.split(".obj: ",1)[1].split(" ",1)[1].split(" |",1)[0].strip()
                            .replace("$:",":").replace("$ "," "))
            key = source_key(filename)
            if not key:
                continue
            mirror = filename.parents[len(Path(key).parts)-1]
            args = ["--target=x86_64-pc-windows-msvc","-fms-compatibility-version=19.44",
                    "-fms-extensions","-fexceptions","-fcxx-exceptions","-D_MT","-D_DLL",
                    "-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH","-D_CRT_USE_BUILTIN_OFFSETOF","-Wno-c++11-narrowing",
                    "-resource-dir="+resources[0].parents[1].as_posix(),"-working-directory="+build.as_posix()]
            for field in f:
                if not field.startswith("  "):
                    break
                label,_,value = field.strip().partition(" = ")
                if label not in ("DEFINES","INCLUDES","FLAGS"):
                    continue
                for arg in argv("cl "+value)[1:]:
                    if arg.startswith(("-D","/D","-I","/I","-external:I","/external:I")):
                        arg = "-"+arg[1:]
                        args.append(remap(arg.replace("-external:I","-I"),mirror))
                    elif arg.startswith(("-std:c++","/std:c++")):
                        args.append("-std="+arg[5:])
            for d in system:
                args += ["-isystem",d.as_posix()]
            commands.setdefault(key,(compiler,args))
    return commands
