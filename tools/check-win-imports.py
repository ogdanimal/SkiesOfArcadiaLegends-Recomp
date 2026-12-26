#!/usr/bin/env python3
"""check-win-imports.py FOLDER: every DLL that a program or DLL of a Windows package needs is in the package or part of Windows.

A PC without the Visual C++ runtime starts nothing that lacks one of its files (0xC0000135), and a build PC has them all,
so a missing one never shows there. Reads the import tables (the delayed ones too); exit 1 and the names if one is missing.
"""
import pathlib
import struct
import sys

# Windows' own (a new name here: make sure that Windows 10 has it before adding it)
WINDOWS = set("""advapi32 avrt bcrypt bcryptprimitives cfgmgr32 combase comctl32 comdlg32 crypt32 d3d11 d3d12 d3dcompiler_47 dbghelp dinput8
dnsapi dwmapi dxgi dxva2 gdi32 hid imm32 iphlpapi kernel32 mf mfplat mfreadwrite msvcrt normaliz ntdll ole32 oleaut32 opengl32
powrprof psapi rpcrt4 secur32 setupapi shcore shell32 shlwapi user32 userenv uxtheme version winhttp wininet winmm winusb
wintrust wldap32 ws2_32 xinput1_4 xinput9_1_0""".split())


def imports(path):
    data = path.read_bytes()
    pe = struct.unpack_from("<I", data, 60)[0]
    assert data[:2] == b"MZ" and data[pe : pe + 4] == b"PE\0\0", f"{path.name}: not a Windows program"
    count, optional = struct.unpack_from("<H", data, pe + 6)[0], pe + 24
    assert struct.unpack_from("<H", data, optional)[0] == 0x20B, f"{path.name}: not 64-bit"
    table = optional + struct.unpack_from("<H", data, pe + 20)[0]
    sections = [struct.unpack_from("<IIII", data, table + 40 * i + 8) for i in range(count)]

    def offset(rva):
        return next(rva - start + raw for size, start, rawsize, raw in sections if start <= rva < start + max(size, rawsize))

    names = set()
    # directory 1: imports (20 bytes an entry, the name at 12); 13: delayed imports (32 bytes, the name at 4)
    for directory, step, name in ((1, 20, 12), (13, 32, 4)):
        rva = struct.unpack_from("<I", data, optional + 112 + 8 * directory)[0]
        if not rva:
            continue
        at = offset(rva)
        while (where := struct.unpack_from("<I", data, at + name)[0]):
            start = offset(where)
            names.add(data[start : data.index(b"\0", start)].decode("ascii").lower())
            at += step
    return names


def main():
    folder = pathlib.Path(sys.argv[1])
    files = sorted(p for p in folder.iterdir() if p.suffix.lower() in (".exe", ".dll"))
    if not any(p.suffix.lower() == ".exe" for p in files):
        sys.exit(f"{folder}: no program in it")
    present, missing = {p.name.lower() for p in files}, 0
    for path in files:
        for name in sorted(imports(path)):
            if name in present or name.startswith(("api-ms-win-", "ext-ms-win-")) or name.removesuffix(".dll") in WINDOWS:
                continue
            print(f"MISSING: {path.name} needs {name}, which is neither in the package nor part of Windows")
            missing += 1
    print(f"{len(files)} programs and DLLs checked, {missing} missing")
    sys.exit(1 if missing else 0)


main()
