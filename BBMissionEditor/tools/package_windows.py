#!/usr/bin/env python3
"""Create a self-contained MinGW/Qt Windows x64 folder and ZIP without Wine."""

import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path


SYSTEM_LIBRARIES = set("""
advapi32.dll authz.dll avrt.dll bcrypt.dll cfgmgr32.dll comctl32.dll comdlg32.dll
crypt32.dll cryptbase.dll d2d1.dll d3d9.dll d3d11.dll d3d12.dll d3dcompiler_47.dll
dbghelp.dll dnsapi.dll dwrite.dll dwmapi.dll dxgi.dll dxva2.dll gdi32.dll glu32.dll
imm32.dll iphlpapi.dll kernel32.dll mpr.dll msimg32.dll msvcrt.dll ncrypt.dll
netapi32.dll normaliz.dll ntdll.dll ole32.dll oleacc.dll oleaut32.dll opengl32.dll
powrprof.dll propsys.dll psapi.dll rpcrt4.dll secur32.dll setupapi.dll shell32.dll
shcore.dll shlwapi.dll user32.dll userenv.dll usp10.dll uxtheme.dll version.dll
windowscodecs.dll winhttp.dll wininet.dll winmm.dll winspool.drv wintrust.dll
ws2_32.dll wsock32.dll wtsapi32.dll
""".split())


def image_info(path):
    data = path.read_bytes()
    if len(data) < 64 or data[:2] != b"MZ":
        raise ValueError(f"Not a Windows PE image: {path}")
    offset = struct.unpack_from("<I", data, 60)[0]
    if offset + 94 > len(data) or data[offset:offset + 4] != b"PE\0\0":
        raise ValueError(f"Invalid PE header: {path}")
    machine = struct.unpack_from("<H", data, offset + 4)[0]
    magic = struct.unpack_from("<H", data, offset + 24)[0]
    if machine != 0x8664 or magic != 0x20B:
        raise ValueError(f"Expected a Windows x64 image: {path}")
    return {"subsystem": struct.unpack_from("<H", data, offset + 24 + 68)[0]}


def imports(path, objdump):
    image_info(path)
    result = subprocess.run([objdump, "-p", str(path)], check=True,
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    names = re.findall(r"DLL Name:\s*([^\r\n]+)", result.stdout)
    for name in names:
        if "/" in name or "\\" in name or name in (".", ".."):
            raise ValueError(f"Unsupported DLL import in {path.name}: {name}")
    return names


def is_system(name):
    return name.casefold() in SYSTEM_LIBRARIES or name.casefold().startswith(
        ("api-ms-win-", "ext-ms-win-"))


def package(args):
    binary = args.binary.resolve(strict=True)
    sdk = args.sdk.resolve(strict=True)
    output = args.output.resolve()
    archive = output.with_name(output.name + ".zip")
    if output.exists() or archive.exists():
        raise ValueError("Output folder/ZIP already exists; choose a new output name")
    if sdk == output or sdk in output.parents:
        raise ValueError("Place the package outside the dependency SDK")
    if image_info(binary)["subsystem"] != 2:
        raise ValueError("Expected the BBMissionEditor Windows GUI executable")
    plugin_root = next((root for root in (sdk / "plugins", sdk / "share/qt6/plugins")
                        if (root / "platforms/qwindows.dll").is_file()), None)
    if plugin_root is None:
        raise ValueError("The Qt SDK does not contain platforms/qwindows.dll")
    licenses = sdk / "share/licenses"
    if not licenses.is_dir():
        raise ValueError("The MinGW SDK's share/licenses directory is missing")
    libraries = {}
    for directory in (sdk / "bin", *args.runtime_dir):
        for path in sorted(directory.iterdir()):
            if path.is_file() and path.suffix.casefold() == ".dll":
                libraries.setdefault(path.name.casefold(), path)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="bb-windows-package-", dir=output.parent) as temporary:
        stage = Path(temporary) / output.name
        stage.mkdir()
        queue = [(binary, Path(binary.name)),
                 (plugin_root / "platforms/qwindows.dll", Path("plugins/platforms/qwindows.dll"))]
        # Raster image readers are small Qt Base plugins. Do not bundle unused
        # SQL, network, TLS or generic integration plugins from the SDK.
        formats = plugin_root / "imageformats"
        if formats.is_dir():
            queue.extend((path, Path("plugins/imageformats") / path.name)
                         for path in sorted(formats.iterdir()) if path.suffix.casefold() == ".dll")
        copied = set()
        system = set()
        dependency_graph = {}
        while queue:
            source, relative = queue.pop(0)
            key = relative.as_posix().casefold()
            if key in copied:
                continue
            dependencies = imports(source, args.objdump)
            destination = stage / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)
            copied.add(key)
            dependency_graph[relative.as_posix()] = dependencies
            for name in dependencies:
                if is_system(name):
                    system.add(name.casefold())
                elif name.casefold() in libraries:
                    library = libraries[name.casefold()]
                    queue.append((library, Path(library.name)))
                else:
                    raise ValueError(f"Missing runtime dependency: {name} (imported by {source.name})")
        (stage / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=plugins\n", encoding="utf-8")
        shutil.copytree(licenses, stage / "licenses")
        (stage / "README.txt").write_text(
            "BBMissionEditor\n\nRun BBMissionEditor.exe, then choose File > Game folder.\n"
            "Use your own Beasts & Bumpkins installation containing beasts.exe and video.box;\n"
            "campaign loading also needs missions.box. No game assets are included.\n\n"
            "Keep the DLLs, plugins and qt.conf beside the executable.\n"
            "Third-party license texts are in licenses/.\n", encoding="utf-8")
        # Audit the staged tree independently of SDK lookup. A packaged DLL must
        # resolve beside the executable, including every platform-plugin import.
        staged_libraries = {path.name.casefold() for path in stage.glob("*.dll")}
        for name, dependencies in dependency_graph.items():
            missing = [dependency for dependency in dependencies
                       if not is_system(dependency) and dependency.casefold() not in staged_libraries]
            if missing:
                raise ValueError(f"Incomplete package: {name}: {missing}")
        files = {}
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                data = path.read_bytes()
                files[path.relative_to(stage).as_posix()] = {
                    "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
        manifest = {"application": "BBMissionEditor", "version": args.version,
                    "platform": "windows-x64", "imports": dependency_graph,
                    "system_imports": sorted(system), "files": files}
        (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        staged_zip = Path(temporary) / archive.name
        with zipfile.ZipFile(staged_zip, "x", zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
            for path in sorted(stage.rglob("*")):
                if path.is_file():
                    bundle.write(path, Path(output.name) / path.relative_to(stage))
        stage.rename(output)
        staged_zip.rename(archive)
    print(f"Packaged {len(dependency_graph)} Windows x64 images; all non-system DLL imports resolve")
    print(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--sdk", required=True, type=Path, help="Extracted MSYS2 MinGW64 SDK prefix")
    parser.add_argument("--output", required=True, type=Path, help="New portable folder; also creates its .zip")
    parser.add_argument("--runtime-dir", action="append", default=[], type=Path)
    parser.add_argument("--objdump", default="x86_64-w64-mingw32-objdump")
    parser.add_argument("--version", default="development")
    args = parser.parse_args()
    try:
        package(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"Packaging failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
