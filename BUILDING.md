# Building OpenNFS from Source

Here you can find how to build OpenNFS from source and run it on supported platforms. It is still work in progress, so not all supported platforms are listed here yet.

## Getting the Code

Open a terminal in the directory where you want to have the code and run the following command to download the it:

```sh
git clone --recurse-submodules --remote-submodules https://github.com/OpenNFS/OpenNFS.git
```

There should be a newly created OpenNFS directory with the code in it.

## Installing dependencies

Most dependencies required are bundled with the code through git submodules, but there are still a few which will need to be downloaded. Below there are instructions specific for each platform.

### Ubuntu

To install the dependencies needed on Ubuntu, run the following commands in a terminal:

```sh
sudo apt-get update
sudo apt-get install build-essential cmake libgl-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev
```

## Building

Building should work the same on each platform. It can be done with the following commands from a terminal opened in the OpenNFS directory created in the `Getting the Code` step above:

```sh
mkdir build && cd build
cmake ..
cmake --build .
```

## Running

To be able to run OpenNFS, you'll need assets from NFS games. The assets of the PC version of NFS3 are required, assets for other games are optional.

Below where assets for each game go, the directory in resources will need to be created by hand:

- **NFS2 PC**: Copy the `gamedata` directory from the CD or an NFS2 installation into `OpenNFS/resources/NFS_2`.
- **NFS2 SE**: Copy the `gamedata` directory from the CD or an NFS2 SE installation into `OpenNFS/resources/NFS_2_SE`.
- **NFS3 PC**: Copy the `gamedata` and `fedata` directories from the CD or an NFS3 installation into `OpenNFS/resources/NFS_3`.
- **NFS4 PC**: Copy the `data` directory from the CD or an NFS4 installation into `OpenNFS/resources/NFS_4`.
- **NFS5 PC**: Copy the `gamedata` directory from the CD or an NFS5 installation into `OpenNFS/resources/NFS_5`.

After the assets have been copied, the executable called `OpenNFS` in `OpenNFS/build` can be launched.

## Developer tools and tests

Normal builds include the native tests. Asset inspection, render captures and
audio diagnostics are optional:

```sh
cmake -S . -B build -DONFS_BUILD_TOOLS=ON -DONFS_BUILD_GRAPHICS_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

`ONFS_BUILD_TOOLS` builds `AudioTool`, `AssetTool` and `RenderTool`, plus the
scene and driving integration probes. Each tool lists its commands with
`--help`; `AudioTool pitch --help`, for example, describes the pitch check.
Each command keeps its own implementation under `tools/audio`, `tools/assets`
or `tools/render`. The scene scenarios live under `tools/scene` and share one
graphics context.

| Tool | Commands |
| --- | --- |
| `AudioTool` | `decode`, `play`, `bank`, `pitch`, `volume`, `rain`, `play-bank`, `engine`, `bank-assets`, `track`, `voices`, `nfs3-engine`, `nfs3-music`, `skid` |
| `AssetTool` | `nfs2-track`, `track-effects`, `nfs4-car` |
| `RenderTool` | `clouds`, `countdown`, `weather`, `menu`, `track-model`, `skids`, `hud` |

Tool binaries are written beneath the build directory's `tools` folder (with a
configuration subfolder for multi-configuration generators). Run rendering and
scene commands from the project's `build` directory, so the engine can find
`../resources`, `../shaders` and its asset cache. For example, from `build` on
Windows with a Release build:

```powershell
./tools/Release/AudioTool.exe pitch ../resources/NFS_4/data/audio/sfx/gencar.bnk
./tools/Release/RaceSceneProbe.exe 2 tr02 ff50 0 day outback 0
```

The Python audio validators accept the path to `AudioTool` and select their own
subcommand. Their report formats are unchanged. Executable-comparison scripts
still require a locally supplied original game executable; enable their bridge
libraries with `-DONFS_BUILD_ORACLE_BRIDGES=ON`. The standalone physics test
projects also retain `NFS3_BUILD_ORACLE_BRIDGE` and `NFS4_BUILD_ORACLE_BRIDGE`.

`ONFS_BUILD_GRAPHICS_TESTS` adds five asset-free GPU tests for lamps, night
lighting, world/sky fog and texture-array mipmaps. They require a working OpenGL
context (4.3 for the texture-array test) and run serially. Their shader fixtures
are copied into the build tree, so they do not require a game installation or a
particular working directory. Run only these tests with `ctest -L graphics`.
Both options and the comparison bridges default to off.
