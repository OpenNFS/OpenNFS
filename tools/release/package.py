"""Build and smoke-test a portable release using only tracked project resources."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args, **kwargs):
    return subprocess.check_output(args, text=True, **kwargs).strip()


def write(path, text, executable=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")
    if executable:
        path.chmod(0o755)


def copy(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def mac_libraries(binary):
    """Keep OS frameworks external; relocate Homebrew/other non-system dylibs."""
    pending = [binary]
    copied = {}
    while pending:
        target = pending.pop()
        dependencies = run("otool", "-L", str(target)).splitlines()[1:]
        for line in dependencies:
            name = line.strip().split(" (", 1)[0]
            if name.startswith(("/usr/lib/", "/System/Library/")):
                continue
            source = Path(name)
            if target != binary and name == run("otool", "-D", str(target)).splitlines()[-1]:
                continue
            if not source.is_absolute() or not source.is_file():
                raise RuntimeError(f"Unresolved runtime dependency: {name}")
            destination = binary.parent / source.name
            if source.name in copied and copied[source.name] != source:
                raise RuntimeError(f"Conflicting dylib names: {source.name}")
            if source.name not in copied:
                copied[source.name] = source
                copy(source, destination)
                destination.chmod(0o755)
                run("install_name_tool", "-id", "@loader_path/" + source.name, str(destination))
                pending.append(destination)
            run("install_name_tool", "-change", name, "@loader_path/" + source.name, str(target))
    for library in copied:
        run("codesign", "--force", "--sign", "-", str(binary.parent / library))
    run("codesign", "--force", "--sign", "-", str(binary))


def package(args):
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    windows = args.platform == "windows-x64"
    mac = args.platform.startswith("macos-")
    name = "OpenNFS-" + args.platform
    with tempfile.TemporaryDirectory(prefix="onfs-package-") as temporary:
        stage = Path(temporary) / name
        stage.mkdir()
        content = stage / "OpenNFS.app/Contents/Resources" if mac else stage
        binary = content / "bin" / ("OpenNFS.exe" if windows else "OpenNFS")
        copy(args.binary, binary)
        binary.chmod(0o755)
        tracked = run("git", "ls-files", "-z", "resources", "shaders", cwd=ROOT).split("\0")
        for relative in filter(None, tracked):
            copy(ROOT / relative, content / relative)
        for relative in ("LICENSE", "README.md", "BUILDING.md"):
            copy(ROOT / relative, stage / relative)
        # Include dependency licences without shipping their source/build trees.
        licences = ["lib/LibOpenNFS/LICENSE", "lib/miniaudio/LICENSE", "lib/g3log/LICENSE",
                    "lib/glfw/LICENSE.md", "lib/glew-cmake/LICENSE.txt", "lib/bullet3/LICENSE.txt",
                    "lib/freetype2/LICENSE.TXT", "lib/freetype2/docs/FTL.TXT", "lib/freetype2/docs/GPLv2.TXT",
                    "lib/LibOpenNFS/lib/utk/COPYING", "lib/LibOpenNFS/lib/glm/copying.txt", "include/imgui/LICENSE.txt",
                    "include/implot/LICENSE", "include/tinyobjloader/LICENSE", "include/ImGuiColorTextEdit/LICENSE"]
        for relative in licences:
            copy(ROOT / relative, stage / "licences" / relative)
        if windows:
            if not args.runtime_list:
                raise RuntimeError("Windows packages require the CMake release-runtime.txt manifest")
            runtimes = args.runtime_list.read_text().splitlines()
            if not any("vcruntime" in p.lower() for p in runtimes):
                raise RuntimeError("MSVC runtime redistributables were not found")
            for path in filter(None, runtimes):
                copy(Path(path), binary.parent / Path(path).name)
            launcher = stage / "OpenNFS.cmd"
            write(launcher, '@echo off\ncd /d "%~dp0bin"\nOpenNFS.exe %*\nexit /b %errorlevel%\n')
        elif mac:
            mac_libraries(binary)
            launcher = stage / "OpenNFS.app/Contents/MacOS/OpenNFS"
            write(launcher, '''#!/bin/sh
set -eu
bundle=$(CDPATH= cd -- "$(dirname -- "$0")/../Resources" && pwd)
data="$HOME/Library/Application Support/OpenNFS"
mkdir -p "$data/runtime" "$data/resources"
ln -sfn "$bundle/shaders" "$data/shaders"
for directory in asset misc ui; do
    ln -sfn "$bundle/resources/$directory" "$data/resources/$directory"
done
cd "$data/runtime"
exec "$bundle/bin/OpenNFS" "$@"
''', executable=True)
            plist = launcher.parent.parent / "Info.plist"
            plist.write_bytes(plistlib.dumps({"CFBundleName": "OpenNFS", "CFBundleIdentifier": "org.opennfs.OpenNFS",
                "CFBundleExecutable": "OpenNFS", "CFBundlePackageType": "APPL", "CFBundleVersion": "0.4",
                "CFBundleShortVersionString": "0.4", "LSMinimumSystemVersion": "15.0", "NSHighResolutionCapable": True}))
            run("codesign", "--force", "--deep", "--sign", "-", str(stage / "OpenNFS.app"))
        else:
            dependencies = run("ldd", str(binary))
            if "not found" in dependencies:
                raise RuntimeError(dependencies)
            write(stage / "DEPENDENCIES.txt", dependencies + "\n")
            launcher = stage / "OpenNFS.sh"
            write(launcher, '#!/bin/sh\nset -eu\ncd -- "$(dirname -- "$0")/bin"\nexec ./OpenNFS "$@"\n', executable=True)
        assets = "~/Library/Application Support/OpenNFS/resources" if mac else "the resources folder beside this file"
        write(stage / "START-HERE.txt", f'''OpenNFS — {args.platform}

Extract the complete archive before launching. Game data is not included.
Copy your installed game data into {assets}:
  NFS_3/gamedata and NFS_3/fedata (required)
  NFS_4/data, NFS_2/gamedata or NFS_2_SE/gamedata (optional)
See BUILDING.md for the supported asset layout.

Launch {"OpenNFS.app" if mac else launcher.name}; it sets the working directory automatically.
Linux: Ubuntu 24.04 or newer, OpenGL 3.3 drivers and the X11 runtime libraries are required.
Windows: Windows 10/11 x64 with OpenGL 3.3 drivers; the MSVC runtime is included.
macOS: macOS 15 or newer; ad-hoc signed, not notarized with an Apple developer certificate.
Game caches and logs are writable; keep portable Windows/Linux folders in your user directory.
On macOS, game assets/caches live in Application Support, outside the application bundle.
''')
        write(stage / "BUILD.json", json.dumps({"commit": run("git", "rev-parse", "HEAD", cwd=ROOT),
              "platform": args.platform, "submodules": run("git", "submodule", "status", "--recursive", cwd=ROOT)}, indent=2) + "\n")
        archive = output / (name + (".zip" if windows else ".tar.gz"))
        if windows:
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as target:
                for path in stage.rglob("*"):
                    if path.is_file():
                        target.write(path, path.relative_to(stage.parent))
        else:
            with tarfile.open(archive, "w:gz") as target:
                target.add(stage, arcname=name)
        # Test what users actually extract, from an unrelated working directory.
        extracted = Path(temporary) / "extracted package with spaces"
        if windows:
            with zipfile.ZipFile(archive) as source:
                source.extractall(extracted)
        else:
            with tarfile.open(archive) as source:
                source.extractall(extracted, filter="data")
        test_launcher = extracted / name / launcher.relative_to(stage)
        if mac:
            run("codesign", "--verify", "--deep", "--strict", str(extracted / name / "OpenNFS.app"))
        environment = os.environ.copy()
        environment.update(HOME=str(Path(temporary) / "home"), LOCALAPPDATA=str(Path(temporary) / "settings"),
                           XDG_CONFIG_HOME=str(Path(temporary) / "settings"))
        command = [str(test_launcher), "--help"]
        if windows:
            command = ["cmd", "/d", "/c", str(test_launcher), "--help"]
        result = subprocess.run(command, cwd=temporary, env=environment, capture_output=True, text=True, timeout=30)
        if result.returncode or "--car" not in result.stdout + result.stderr:
            raise RuntimeError(f"Packaged launcher failed: {result.returncode}\n{result.stdout}\n{result.stderr}")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        write(Path(str(archive) + ".sha256"), f"{digest}  {archive.name}\n")
        print(f"Packaged and smoke-tested {archive}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--platform", required=True, choices=("windows-x64", "linux-x64", "macos-arm64", "macos-x64"))
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--runtime-list", type=Path)
    package(parser.parse_args())
