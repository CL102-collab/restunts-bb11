# SDL3 builds

The SDL3 platform in `src/restunts/platform/sdl3/` builds the game (`restunts`),
physics replay dumper (`repldump`), and renderer dumper (`pixldump`) for Windows,
Linux, FreeBSD, OpenBSD, NetBSD, Haiku, macOS, 32-bit DOS, and [WebAssembly for offline browsers](wasm.md). The existing Open Watcom 16-bit DOS build remains available
through `make -C src/restunts restunts repldump pixldump`; its platform code stays
under `src/restunts/platform/dos/`.

## Dependencies and supported build targets

CMake 3.25+, a C99 GCC-compatible compiler and a C++11 compiler for the desktop launcher, a build
tool, Git, Python 3.9+ to bundle the track editor, and network access are required.
CMake fetches and verifies SDL3 upstream commit
[`015489c672f24feed28c2aa2cdd6176df95329f3`](https://github.com/libsdl-org/SDL/tree/015489c672f24feed28c2aa2cdd6176df95329f3).
That revision includes SDL's DOS backend and the gameport/Sound Blaster timing fix
used by the [reference DOS port](https://github.com/murphy666/stuntsengine/pull/3).
All platforms use the same revision; no separate SDL fork is required.

| Target | Compiler and baseline |
| --- | --- |
| Linux x64 | GCC, Debian 12 build baseline. |
| Linux x86 | GCC multilib or an i386 environment, Debian 12 build baseline; separate SSE2 and no-SSE2 packages. |
| Linux ARM32 and ARM64 | Debian 12 cross-compilers; ARMv7 hard-float (Pi 2+) or AArch64. Debian/Raspbian 12+ baseline. |
| Linux ARM AppImages | ARMv7: Raspbian Wheezy/glibc 2.13; ARM64: Debian Jessie/glibc 2.19. Historical userspace checks run under QEMU; see [release packages](releases.md). |
| Linux RISC-V64 and AppImage | Debian 13 Trixie, glibc 2.41; `rv64gc`/`lp64d`, without required vector extensions. |
| FreeBSD x64 and ARM64 | Clang on FreeBSD 14.4 x64; ARM64 cross-compiles against the AArch64 SDK. |
| FreeBSD x86 and ARMv7 | Clang on FreeBSD 14.5 x64 with the i386 or ARMv7 hard-float SDK; FreeBSD 14.5+ baseline. |
| FreeBSD RISC-V64 | Clang on FreeBSD 15.0 x64 with the RISC-V64 SDK; GTK 2 launcher. |
| OpenBSD x64, ARM64 and RISC-V64 | OpenBSD 7.9 x64; native Clang for x64, packaged LLVM for ARM64/RISC-V64 cross builds. |
| OpenBSD x86 | LLVM on OpenBSD 8.0 x64 with the i386 SDK; OpenBSD 8.0+ baseline, SSE2 enabled. |
| NetBSD x64, x86 and ARM64 | NetBSD 10.2; native GCC for x64/x86, LLVM on x64 for ARM64 cross builds; separate x86 SSE2 variants. |
| NetBSD ARMv7 | Clang 21+ on NetBSD 10.2 x64 with the `earmv7hf` SDK and GCC runtime; NetBSD 10.2+ baseline. |
| NetBSD RISC-V64 | LLVM on NetBSD 11.0 x64 with the RISC-V64 SDK and GCC runtime. |
| Haiku x64 and x86 | Native modern GCC/G++, Haiku R1/beta6; x86 uses the hybrid system’s modern GCC ABI and SSE2. |
| macOS arm64 and x86_64 | Apple Clang and macOS SDK; helper scripts target macOS 11.0+. Universal builds are available. |
| Windows x86 | MinGW-w64 with MSVCRT; Windows XP SP2+ runtime, XP API target; separate SSE2 and no-SSE2 packages. |
| Windows x64 | MinGW-w64; Windows 7 API target. |
| Windows ARM64 | LLVM-MinGW; Windows 10+ API target. |
| WebAssembly | Emscripten; single offline HTML, user-supplied game folder. See [browser build](wasm.md). |
| DOS | DJGPP GCC 12.2.0, 32-bit DPMI executable; VGA and a DPMI host. |

The baseline describes build settings. Successful builds and automated tests do
not establish runtime compatibility with every old OS or CPU. Windows XP/7, older
non-SSE2 processors, and physical DOS hardware need testing on those systems.
SDL's DOS minimum is i386 with 4 MB RAM; the game's actual memory and performance
requirements can be higher. See [SDL's DOS notes](https://github.com/libsdl-org/SDL/blob/015489c672f24feed28c2aa2cdd6176df95329f3/docs/README-dos.md).

Desktop builds include the [native startup window](launcher.md), using pinned
wxWidgets 3.2.12. Ordinary Linux/BSD packages use system GTK 3 development/runtime
libraries; FreeBSD RISC-V64 and AppImages use GTK 2. macOS uses Cocoa. Haiku uses
the patched HaikuPorts wxQt 3.2.4 system package with Qt 5 and Haiku platform/style
plugins. `RESTUNTS_BUILD_LAUNCHER=OFF` provides
a headless game/tools-only build. Web, Android and DOS exclude this dependency.

## Linux

On Debian 12 x64, install the compiler, build tools, and common desktop drivers:

```sh
sudo apt-get update
sudo apt-get install build-essential cmake ninja-build git curl ca-certificates pkg-config \
    libasound2-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
    libxi-dev libxfixes-dev libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev \
    libdecor-0-dev libudev-dev libdrm-dev libgbm-dev libegl1-mesa-dev libgl1-mesa-dev libgtk-3-dev
cmake -S . -B out/sdl3-linux-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/sdl3-linux-x64
ctest --test-dir out/sdl3-linux-x64 --output-on-failure
```

For x86 on an x64 Debian host, enable i386 packages and install `gcc-multilib`
and the corresponding `:i386` development libraries. Use a separate build tree:

```sh
cmake -S . -B out/sdl3-linux-x86 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-x86.cmake
cmake --build out/sdl3-linux-x86
```

For ARM cross-builds, use `cmake/toolchains/linux-arm32.cmake` with
`gcc-arm-linux-gnueabihf` and the `:armhf` driver development packages, or
`cmake/toolchains/linux-arm64.cmake` with `gcc-aarch64-linux-gnu` and `:arm64`
packages. Enable that architecture with `dpkg --add-architecture` before
installing its packages. The ARM32 toolchain selects ARMv7 and VFPv3-D16 with
the hard-float ABI. `tools/scripts/install-package-dependencies.sh` records the
complete package list used by the Debian 12 build jobs.

Linux RISC-V64 uses Debian 13 Trixie, the first official Debian release for this
architecture. In a Debian 13 x64 environment, install the dependencies with
`bash tools/scripts/install-package-dependencies.sh linux-riscv64`, then use
`cmake/toolchains/linux-riscv64.cmake` in a separate build tree. It selects
`riscv64-linux-gnu-gcc`/`g++`, the `rv64gc` instruction set and `lp64d` ABI;
RISC-V vector extensions are not required. CI runs this cross-build in a Debian
13 container. The `linux-appimage-riscv64` package uses the same Debian 13/glibc
2.41 baseline with bundled desktop dependencies; see [release packages](releases.md).

Append `-DRESTUNTS_SSE2=OFF` for a 32-bit x86 build without SSE/SSE2/AVX code in
the game, Nuked OPL2 Lite, or bundled SDL. Use another fresh build tree when changing CPU options.
The same option is available for Windows x86 and NetBSD i386; x64 requires SSE2. A build without
SSE2 still uses the toolchain's x86 instruction-set baseline and system runtime;
it is not an 8086 executable. The DOS toolchain selects i386 and disables SSE2
by default.

`-DRESTUNTS_SYSTEM_SDL=ON` uses an installed SDL 3.4+ CMake package instead of the
pinned source. This option is incompatible with `RESTUNTS_SSE2=OFF`, because
CMake cannot control the instruction set of a prebuilt SDL library.

Linux launchers open **Track editor...** with the configured web browser,
independently of the application associated with local HTML files. AppImages
restore the caller's original library and desktop settings for browser launches. This keeps bundled GTK libraries
out of external browsers, including browsers installed through Flatpak.
The launcher keeps a persistent, self-contained editor at
`Downloads/Chocolate Stunts/Track Editor/tracked.html`, using your configured
Downloads folder (or the home-folder fallback). It refreshes the copy when the
packaged editor changes, and the file remains available after the AppImage exits.
For Flatpak browser entries, the launcher explicitly exports this file through
the document portal and grants that browser read access. Modern
desktops launch the browser's desktop entry through host GIO; older desktops
use its `Exec` command without requiring newer system libraries.
The real-button browser regression is
`python3 tools/scripts/test-appimage-browser.py path/to/restunts.AppImage`.
It uses Xvfb, XTest, a host C compiler, and GLib 2.32+ to check absent, empty,
and custom library paths with an isolated desktop-opener fixture.

The Linux AppImage SDKs bundle a PulseAudio client for desktop audio,
including PipeWire's PulseAudio service, with ALSA as a fallback. AppImages find
the per-user socket through `XDG_RUNTIME_DIR` while preserving explicit
`PULSE_SERVER`, `PULSE_RUNTIME_PATH` and PulseAudio client configuration. The
package build requires SDL's PulseAudio backend and checks the complete shared
library dependency closure, so missing SDK headers or optional host libraries
cannot silently remove desktop audio support.

## BSD

FreeBSD, OpenBSD, and NetBSD use the same SDL3 backend as the other desktop
builds. Each target has its own binary archive and system dependencies.
FreeBSD x64/ARM64 use 14.4, x86/ARMv7 use 14.5, and RISC-V64 uses 15.0.
OpenBSD x64/ARM64/RISC-V64 use 7.9 and x86 uses 8.0. NetBSD
x64/x86/ARMv7/ARM64 use 10.2 and RISC-V64 uses 11.0. The x86 cross-build and
ARMv7 versions are minimum runtime baselines. ARMv7, ARM64, RISC-V64, FreeBSD x86,
and OpenBSD x86 CI jobs cross-compile on matching-release x64 BSD VMs using
checksum-verified target SDKs and target dependency packages. CI checks
archive contents and executable architecture; ARM64 and RISC-V64 target
VMs also verify the exact archives and startup after relocation.
The FreeBSD RISC-V64 SDK and startup VM use the signed
[anyvm-org package repository](https://github.com/anyvm-org/freebsd-pkg-repo).
The target builds its launcher with GTK 2 because that repository does not
provide GTK 3.

For native builds, install dependencies on the matching BSD and CPU using
`tools/scripts/install-bsd-package-dependencies.sh` as root, with the desired
release target: `freebsd-{x64,arm64,riscv64}`, `openbsd-{x64,arm64,riscv64}`,
`netbsd-{x64,arm64,riscv64}`, `netbsd-x86`, or `netbsd-x86-no-sse2`. Choose one
concrete target, for example `freebsd-arm64`; the braces above are shorthand.
Run this helper with `sh`; it installs Bash as well. OpenBSD needs its X11
base/development sets. On NetBSD the helper installs missing X11 sets from
checksum-verified release archives. A running graphical desktop and its audio
drivers are needed to play.

For a local native x64 build, for example on FreeBSD:

```sh
cmake -S . -B out/sdl3-freebsd-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/sdl3-freebsd-x64 --parallel 2
cmake --install out/sdl3-freebsd-x64 --prefix "$PWD/out/package-freebsd-x64" \
    --component Runtime
out/package-freebsd-x64/bin/restunts --data-dir "$PWD/stunts"
```

Use a corresponding output directory on OpenBSD. A native ARM64 or RISC-V64
build uses the compiler and libraries of that BSD userspace. For FreeBSD
RISC-V64, add `-DRESTUNTS_WX_TOOLKIT=gtk2` to the configure command; its package
helper selects this automatically. On NetBSD, include the pkgsrc and X11
prefixes and disable precompiled headers, which conflict with the native
compiler's address layout:

```sh
PKG_CONFIG_PATH=/usr/pkg/lib/pkgconfig:/usr/X11R7/lib/pkgconfig \
    cmake -S . -B out/sdl3-netbsd-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    '-DCMAKE_PREFIX_PATH=/usr/pkg;/usr/X11R7' -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON
```

Use that directory for the build and install commands above. To build
NetBSD x86, run in an **i386 userspace** with its native compiler and libraries
and use a separate output directory such as `out/sdl3-netbsd-x86`. SSE2 is
enabled by default. For a build without SSE2, add `-DRESTUNTS_SSE2=OFF` at
configure time and use another fresh build tree. This option disables
SSE/SSE2/AVX in the game, bundled SDL and Nuked; system libraries retain their
own CPU requirements. It cannot be combined with a prebuilt system SDL.
The CI jobs create the i386 userspace from checksum-verified NetBSD release
sets inside an amd64 VM, then build with the 32-bit compiler there.

Local regression tests are available after supplying original game data in
`stunts/`:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    ctest --test-dir out/sdl3-freebsd-x64 --output-on-failure
```

To produce a release archive from a clean committed checkout on the matching
BSD, set the source commit and run the package helper:

```sh
export GITHUB_SHA="$(git rev-parse HEAD)"
bash tools/scripts/build-package.sh freebsd-x64
```

For an ARMv7, ARM64, RISC-V64, FreeBSD x86, or OpenBSD x86 cross build, run
the SDK preparation helper as root on a native x64 host running the target's
matching BSD release. Choose an empty SDK directory. For example, in a root
shell on FreeBSD 14.5:

```sh
export RESTUNTS_BSD_SYSROOT=/tmp/restunts-freebsd-armv7
sh tools/scripts/prepare-freebsd-cross.sh freebsd-armv7 "$RESTUNTS_BSD_SYSROOT"
export GITHUB_SHA="$(git rev-parse HEAD)"
bash tools/scripts/build-package.sh freebsd-armv7
```

On OpenBSD or NetBSD, use `prepare-openbsd-cross.sh` or
`prepare-netbsd-cross.sh` from `tools/scripts/` with the corresponding target
and OS release listed above. FreeBSD supports `x86`, `armv7`, `arm64`, and
`riscv64`; OpenBSD supports `x86`, `arm64`, and `riscv64`; NetBSD supports
`armv7`, `arm64`, and `riscv64`. The helpers install native build tools and
prepare target libraries without executing target programs. The x86 cross
packages enable SSE2; the ARMv7 packages use the hard-float ABI. Unset
`RESTUNTS_BSD_SYSROOT` before returning to native builds.

NetBSD ARMv7 requires Clang 21 or newer. Earlier versions select an exception
unwinding ABI that does not match the NetBSD C++ runtime; the SDK compiler
check rejects those versions.

Replace the target for the other BSD packages. Archives and checksums appear
under `dist/packages/`. The release workflow also supplies build-run provenance
and attestations. Keep `bin/`, `lib/`, and `share/` together when moving an
extracted package. The executables find Nuked relative to their location;
artwork discovery works without requiring NetBSD's optional `/proc` mount.
BSD CI checks executable architecture and package contents. ARM64 and
RISC-V64 target VMs also verify the exact cross-built archive and check
startup after relocation. Interactive graphics/audio and older hardware
require native testing.

## Haiku

The native `haiku-x64` and `haiku-x86` targets use Haiku R1/beta6 and SDL3's Haiku
video and audio drivers. The [Haiku guide](haiku.md) covers build dependencies,
CMake commands, runtime packaging, and reproducible QEMU tests. Release CI
builds both targets in Haiku VMs and checks the installed packages after relocation.

## macOS

Install the Xcode Command Line Tools (`xcode-select --install`), then CMake
3.25+, Ninja, Git, and Python 3 (for example, `brew install cmake ninja git python`).
From the repository root, build the native architecture and install its runtime:

```sh
bash tools/scripts/build-macos.sh
```

Use `--arch arm64`, `--arch x86_64`, or `--arch universal` to select the target.
Output directories are `out/sdl3-macos-<arch>` and `out/package-macos-<arch>`;
`native` resolves to the shell's `arm64` or `x86_64` architecture. After adding
original game data to `stunts/`, `--test` also runs native CTest regressions.
SDL is linked statically, and `libnuked-opl2.dylib` stays replaceable under the
runtime package's `lib/` directory. Keep `bin/`, `lib/`, and `share/` together.

To run an extracted runtime package without installing build tools:

```sh
bash /path/to/package/run-restunts.sh --data-dir /path/to/Stunts -- --nointro
```

See the developer guide for the complete
[macOS build instructions](devs.md#macos-host-macos-backend) and
[precompiled-package instructions](devs.md#macos-running-an-already-compiled-package),
including architecture selection, archive extraction, and direct executable use.

## Windows with MinGW-w64

Cross-compile from Linux after installing `mingw-w64`. SDL is built statically,
so the bundled-SDL build does not require a separate `SDL3.dll`:

```sh
cmake -S . -B out/sdl3-windows-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-x64.cmake
cmake --build out/sdl3-windows-x64
cmake -S . -B out/sdl3-windows-x86 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-x86.cmake
cmake --build out/sdl3-windows-x86
```

The outputs are `restunts.exe`, `repldump.exe`, and `pixldump.exe` in their build
directory, together with the required `nuked-opl2.dll`. Native Windows builds can use a MinGW-w64 environment with CMake and
Ninja; select its GCC compiler directly instead of a Linux cross toolchain file.
MSVC is not a supported compiler for this port.

The x86 release builds use Debian 12's MSVCRT-based MinGW toolchain for Windows
XP compatibility. The pinned SDL imports `IsWow64Process`, which requires
[Windows XP SP2 or newer](https://learn.microsoft.com/en-us/windows/win32/api/wow64apiset/nf-wow64apiset-iswow64process).
The x64 release builds select Windows 7 APIs. A local UCRT
compiler may require additional runtime support on older Windows versions;
use the CI toolchain when reproducing those release baselines.

For Windows ARM64, put the LLVM-MinGW toolchain's `bin/` on `PATH`, then select
`-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-arm64.cmake`. It uses
`aarch64-w64-mingw32-clang` and targets Windows 10 or newer. The exact downloaded
LLVM-MinGW version and checksum are in `tools/scripts/package-toolchains.conf`.

## DOS with DJGPP

The pinned Linux x64 cross-toolchain is
[build-djgpp v3.4 / GCC 12.2.0](https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2).
On Linux, install `libfl2` as well (DJGPP binutils uses `libfl.so.2`).
Download and verify it before extracting:

```sh
mkdir -p out/toolchains/djgpp
curl -fL https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2 \
    -o out/toolchains/djgpp-linux64-gcc1220.tar.bz2
printf '%s  %s\n' 8464f17017d6ab1b2bb2df4ed82357b5bf692e6e2b7fee37e315638f3d505f00 \
    out/toolchains/djgpp-linux64-gcc1220.tar.bz2 | sha256sum -c -
tar -xjf out/toolchains/djgpp-linux64-gcc1220.tar.bz2 -C out/toolchains/djgpp --strip-components=1
export PATH="$PWD/out/toolchains/djgpp/bin:$PATH"
cmake -S . -B out/sdl3-dos -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/djgpp.cmake -DRESTUNTS_BUILD_TESTS=OFF
cmake --build out/sdl3-dos
```

This creates 32-bit DOS `.exe` files. Place a compatible DPMI host such as
[`CWSDPMI.EXE`](https://sandmann.dotster.com/cwsdpmi/) alongside them when the
DOS environment does not supply one. CI and release DOS32 packages include
CWSDPMI in `bin/` and its accompanying redistribution notice under `share/`.
Original game data is supplied separately by the player.

The DOS video path uses indexed VGA 320x200 with HyperVision off. Enabling
HyperVision with F12 renders the 3D scene at 1280x800 and selects a VESA mode
that can display it with the original 4:3 aspect ratio (normally 1280x1024,
with a 1280x960 image and black borders). Indexed modes are preferred; true-colour
VESA modes are supported too. If no sufficiently large mode is available, SDL
scales the 1280x800 rendering to the largest available viewport and logs a warning.
With `--widescreen:on`, HyperVision races and replays select the widest supported
aspect fitting an available VESA mode (16:9, 16:10 or 3:2). Menus, intro and
classic rendering remain 4:3. See the [resolution table](users.md#hypervision-and-fps-display).
Disabling HyperVision restores Mode 13h. High-resolution rendering requires more
RAM and processing power than the original mode.

DOS32 defaults to Ad Lib music/effects, writing the real OPL2 chip at port
`388h`, which DOSBox also emulates. Select `--soundmode:pc-speaker` to drive the
real PC speaker instead; this does not require an Ad Lib or Sound Blaster card.
The PC Speaker path uses the original PC instrument resources and needs no ROMs
or extra dependencies. `--soundmode:adlib` selects the default hardware FM path.
Optional Ogg Vorbis music is independent: it uses SDL's PCM output and requires
a supported digital-audio device, such as a compatible Sound Blaster.
If hardware Ad Lib initialization fails, DOS32 reports a warning and continues
silently. Desktop builds synthesize the same FM registers through
[Nuked OPL2 Lite](https://github.com/nukeykt/Nuked-OPL2-Lite), licensed under
LGPL-2.1-or-later, and send PCM to SDL. The library is dynamically linked and
replaceable. The driver retains AD15's octave-crossing pitch-bend table and
signed rounding. Sustained engine
voices with a half-rate carrier use equivalent integer operator multipliers
and a halved base pitch. This preserves the carrier frequency while preventing
low-RPM rounding from permanently changing the oscillators' relative phase.
The adjustment applies only to compatible continuous FM instruments; musical
notes and instruments with pitch-dependent envelopes, vibrato, key scaling or
multiplier controllers retain their original setup. Nuked runtime writes are
buffered to preserve same-tick key-off/key-on transitions.

Extended track and replay filenames support up to 14 characters before
`.cstrk` or `.csrpl` (20 characters including the extension), including in the
native file picker. Original `.trk` and `.rpl` names retain their eight-character
limit. Extended high score files use the same full track name with `.cshig`.

The bundled Glacier, Keukenhof, and Ninh Binh tracks in `bin/tracks/` use
`.cstrk` filenames. Keep the `tracks/` folder beside the game executable.
In DOSBox-X enable `lfn=true` and use DOS version 7.1 or newer for these long
filenames. Use `core=dynamic`, `cycles=max`, and `aspect=true`. Aspect
correction displays 320x200 VGA pixels at their intended 4:3 shape. Mount a
directory containing the executable, data, and DPMI host, then run `RESTUNTS.EXE`. Stop an
automated DOSBox process with SIGKILL; graceful termination can open a modal
confirmation dialog. Real gameport joystick behavior requires hardware or a
configured DOSBox joystick; the reference port did not establish that coverage.

## Running and controls

Run `restunts --help` (or `restunts -h`) to list the command-line options for
that build. Run `restunts --version` (or `restunts -v`) to print the Git revision
and compilation date, using the version format from the Options screen. Both
commands print to standard output and exit before initializing SDL, graphics,
audio, or game resources, so no original game files are needed. They also work
in the Open Watcom 16-bit DOS game executable.

Help and version switches are case-sensitive and can appear alongside game
options; the first help or version switch wins. A directory argument following
an initial `--data-dir` is treated as a path, even if its name matches a switch.
The legacy `/h` spelling retains its Hercules meaning; use `-h` for help.

The source checkout contains only a placeholder under `stunts/`; building does
not fetch game data. Copy Broderbund Stunts 1.1 resources into `stunts/`, or extract
the [BB11 archive used by the existing DOS CI](https://github.com/CommonLoon102/restunts4d-oracles/releases/download/v1.0.1/BB11.zip)
there before running the game or the audio regression. The archive must place
files such as `ADSKIDMS.VCE` and `DEFAULT.RPL` directly in that folder.

Resources are read from the current directory, or from `--data-dir` when it is
the first argument. Existing game and dump parameters follow it unchanged:

```sh
out/sdl3-linux-x64/restunts --data-dir stunts --nointro
out/sdl3-linux-x64/repldump --data-dir stunts DEFAULT.RPL
out/sdl3-linux-x64/repldump --data-dir stunts DEFAULT.RPL --time --owoot
out/sdl3-linux-x64/pixldump --data-dir stunts DEFAULT.RPL 2 0 5
```

Windows uses the corresponding `.exe` names. Dump outputs and saved game data
are written in the selected data directory, so it must be writable. Keep the
original game resources and replay/car additions together there.

SDL3 desktop, Android and browser **Video mode** choices are **VGA** (the
default), **EGA**, **CGA**, and **Tandy**. Use `--videomode:tandy` to select the
original game's Tandy graphics option for classic rendering. The choice is
saved independently of HyperVision, and existing preferences keep their
meaning. HyperVision always uses VGA graphics; disabling it restores the
selected classic mode. DOS32 retains VGA/EGA/CGA and does not include Tandy
video; DOS16, Amiga and TempleOS keep their existing video paths.

The bundled **Antarctica** horizon adds snowy mountains and lower ice fields to
extended tracks. It is included in `bin/horizons/Antarctica.png`; the game finds
it beside the executable even when `--data-dir` points to a separate game folder.
The offline editor includes Antarctica in its Horizon selector. A same-named
image in the game folder's `horizons/` directory takes priority. Missing local
artwork uses the packaged image; invalid or ambiguous local artwork uses the
track's saved built-in fallback. DOS32 stores the packaged image as `antarct.png`
while tracks retain the canonical `Antarctica.png` reference.

The player and opponent showrooms list up to 2,048 distinct car IDs across loose
files and ZIP archives, including the stock cars.
Custom cars are discovered automatically in `cars/` inside the game-data
folder, beside the executable, and in the bundled car resource directory.
Native packages include Tesla (`TERR`) and McMurtry (`MCMU`) in `bin/cars/`.
Keep each car's physics resource, 3D models and dashboard resources together.
Loose car files in the game-data folder or beside the executable retain priority
over files in `cars/`. Source builds also search `assets/cars/`. Browser and
Android builds bundle these same car resources automatically.

### ZIP car resources

SDL3 builds load custom cars directly from ZIP archives named after the four-character
car ID, for example `CDOR.ZIP`. Store `CARCDOR.RES` (or `.PRE`), `STCDOR.3SH`
(or `.P3S`), and `STDACDOR`/`STDBCDOR` dashboard resources at the archive root.
An optional `STCDOR.H3D` HyperVision model can be included. Filenames are matched
without case. Adding or removing the ZIP is sufficient; the game does not extract files.
Browser folder import and the Android ghost generator also recognize these archives.
Release packages bundle the Tesla and McMurtry resources as `TERR.zip` and
`MCMU.zip` in this format, including McMurtry's optional HyperVision model.
The same archives are installed natively and embedded in browser and Android builds.

Location priority stays the same. Within each location, loose resources precede ZIP
members, giving this search order:

1. Game-data folder: loose files, then the matching ZIP.
2. Executable folder: loose files, then the matching ZIP.
3. Game-data `cars/`: loose files, then the matching ZIP.
4. Executable `cars/`: loose files, then the matching ZIP.
5. Bundled car directory (`assets/cars/` in source builds): loose files, then the ZIP.

A complete duplicate car uses the first source above. Resource families are resolved
independently, preserving partial overrides: physics, classic model and dashboard
resources can come from different sources when a higher-priority source is incomplete.
Packed and unpacked alternatives are selected within each source before looking further;
a loose `.PRE` therefore overrides a `.RES` in a ZIP beside it. A replacement classic
model blocks a lower-priority `.H3D` companion unless that source supplies its own.
Duplicate car IDs appear only once in the menu. Timestamps and ZIP entry order do not
choose between copies.

Archives support ordinary single-disk ZIP with stored or deflated entries. Members must
be flat resource filenames; subdirectories, encrypted entries, ZIP64 and other
compression methods are unsupported. Each compressed or expanded resource is limited
to 16 MiB, and corrupt resources fail validation. These archives are for SDL3 builds;
the separate 16-bit DOS, Amiga and TempleOS ports still require loose resources.

### Track resources

Custom tracks are discovered in `tracks/` inside the game-data folder and beside
the executable. Place `.TRK` files there, or `.CSTRK` files for Chocolate Stunts
tracks. Optional `.HIG` and `.CSHIG` high score tables can accompany them.
Search priority is loose game-data files, loose executable files, game-data
`tracks/`, executable `tracks/`, and then the bundled resource directory where
available. The track selector lists each filename once, ignoring case. Saved
tracks and updated high scores go into the selected game-data folder.

`repldump --time` also writes a `.tim` file with the replay's basename, such as
`DEFAULT.tim`. Its first line contains the player's driving time to the finish,
excluding penalties and the recording tail after finishing, formatted like the
replay viewer as `m:ss.hh` (for example, `3:03.00`). The second line contains the
penalty counted at the finish as `m:ss`, such as `0:30` or `4:00`, with `0:00`
for no penalty. The line separator is CRLF, with no surrounding spaces or
trailing newline. The file
starts empty; a replay that crashes before finishing
or never finishes leaves it empty. Loading or writing errors return a nonzero
exit code. The flag is case-insensitive and combines with physics switches and
`--owoot`; the latter still writes its separate `.owo` result. Omitting `--time`
leaves any existing `.tim` file untouched.

Physics dumps use the recording's stored 10 or 20 Hz rate, matching the
replay viewer. Adding `--time` does not change the `.BNI` or `.owo` output.

SDL3 builds except DOS32 support `--multi-core:on` and `--multi-core:off`.
The default is on. The desktop, Android, and supported browser startup windows
expose **Multi-core rendering** under **Graphics settings** and remember the
selection; saved choices take precedence over the default.
Enabled rendering uses available CPU cores; `RESTUNTS_RENDER_WORKERS` overrides
the background worker count for measurements only while the option is enabled.
See [render-worker settings](users.md#hypervision-and-fps-display) and
[browser threading requirements](wasm.md).

Desktop rendering uses two owned ARGB presentation pages. Composition writes the
hidden page and flips it to the front only after the complete frame is ready.
Exposure and resize events repaint the frozen front page, preserving its pixels,
palette colors, and dimensions while a new frame is drawn or HyperVision changes
resolution. Driving, replay playback, animated intro frames, and car-preview
refreshes use explicit frame boundaries; menu fades and the initial car-menu
dissolve retain their incremental updates. Pages are released on video shutdown.
This internal buffering does not force SDL's swapchain buffer count or replace
monitor synchronization. The DOS indexed/VESA presentation path is unchanged.

Windows, Linux, BSD, Haiku, and macOS enable VSync by default in windowed and fullscreen mode,
including classic rendering and HyperVision. SDL may use timed pacing when a
renderer cannot synchronize to the display. Set `RESTUNTS_VSYNC=0` before
launching the game to disable it; `1`, an empty value, or an unset variable
selects the default. Invalid values log a warning and enable VSync. If SDL cannot
apply the setting, the game logs a warning and continues. The existing classic
and HyperVision frame-rate targets and physics schedule remain in place; waiting
for a display refresh does not count as CPU load for automatic quality changes.
DOS and batch dump tools are unaffected. See the
[VSync examples](users.md#hypervision-and-fps-display) for Linux and PowerShell.

Desktop windows apply the VGA vertical 6:5 pixel-aspect correction: the original
320x200 framebuffer fills a 4:3 image. Nearest-neighbour scaling preserves sharp
pixel edges, and resizing adds black borders to retain that aspect. Renderer dump
images use the classic renderer's original 320x200 pixel data for parity checks.
With HyperVision on, the 3D scene and both car-selection previews start at 1280x800;
its lower quality presets also support 640x400 and 320x200. Only the 3D raster
changes resolution; the completed HyperVision frame remains full size. OSD text,
dashboard art, restored menu backgrounds and other 2D content retain their
quality, including in the intro, showroom and track preview. Their geometry
is projected and rasterized at the higher resolution; menu artwork, dashboard,
and replay controls keep their original pixel detail. F12 works in both car
selection screens and the track preview as well as driving and replay views.
Driving, replay, and track selector previews use
[AI-refined skybox PNGs](skyboxes/README.md) at 640x400 and 1280x800, with artwork
at four times the original width and height. The 320x200 mode uses the original
horizon strips. Banked and inverted views work at every HyperVision resolution.
Runtime installs include the required
`bin/skyboxes/` directory; retain it beside the executable when packaging.
Missing or invalid textures fall back to the original artwork. Menus accept
keyboard, mouse, joystick, and controller input interchangeably, regardless of
the driving input method selected in Options. SDL3 builds detect controllers
automatically using SDL's standard gamepad mappings for Xbox, PlayStation, and
other recognized controllers. Connecting or disconnecting a controller during
play updates the available devices automatically.

A connected controller with rumble support gives a short 40 ms pulse for the
player's suspension bump, wall scrape, and crash sounds during racing and replay
playback, when the controller was the last input used. Using the keyboard, mouse,
touch, or tilt steering stops controller feedback until the controller is used
again. Silent contacts, soft landings, opponent-only impacts, disabled sound
effects, paused replays, and timeline seeking do not rumble. Controllers without
rumble support skip the effect, and rumble stops when the game loses focus.
Controller vibration starts on in non-Android SDL3 builds. Use
`--controller-vibration:off` to disable it, or `--controller-vibration:on` to
select the default explicitly. Supply the option once; its name and value are
case-insensitive. Android uses the launcher's existing **Vibration** option
instead.

During a race, horizontal movement of the left stick selects controller
steering. Pressing a keyboard steering key selects keyboard steering. Only the
most recently used steering source affects the wheel. Returning the stick to
center keeps the current steering source. Controller pedals and gear changes
remain available independently of steering ownership.

The triggers operate the accelerator and brake as on/off pedals. Left-stick
steering is graded and can be combined with either pedal. Move the left stick
horizontally or press either trigger to start driving during truck unloading.
The right stick adjusts the F3 custom camera during driving and replay playback.
In menus and dialogs, holding a left-stick direction repeats navigation,
including track and replay file selection.

| Xbox / PlayStation control | Driving | Menus, dialogs, and replay controls |
| --- | --- | --- |
| Left stick | Steer left and right | Navigate |
| Left stick click / L3 | | Enter |
| Right stick | Adjust the F3 custom camera | |
| Right stick click / R3 | F3, select or cycle the custom and chase views, also in replay | |
| LT / L2 | Brake | Escape |
| RT / R2 | Accelerate | Space |
| A / Cross | Shift down | Enter |
| B / Circle | Shift up | Escape |
| LB / L1 | Escape | Escape |
| RB / R1 | Escape | Enter |
| D-pad up | F11, toggle FPS and render time | |
| D-pad down | Shift+F11, toggle MPH | |
| D-pad left | Hold Q to rewind | |
| D-pad right | R, toggle the replay bar | |
| X / Square | D, toggle the dashboard | |
| Y / Triangle | T, switch player or opponent view | |
| Xbox View / Back on other pads | C, cycle the camera | |
| Menu / Options | Open the race menu | Escape in menus and dialogs |

During replay playback the D-pad keeps its driving shortcuts. Menu / Options
opens the replay menu. On supported gamepads, Xbox Share, Nintendo Capture,
PlayStation 4 Share, and PlayStation 5 Create save a screenshot anywhere
Shift+F9 works.

When no mapped gamepad is connected, select **Joystick** in the driving options
to drive with a raw joystick. Its horizontal axis steers, its vertical axis
accelerates when pushed up and brakes when pushed down, and A and B shift down
and up. Moving either axis starts driving during truck unloading. In menus,
either axis navigates. A confirms and B cancels or exits.

Escape or B / Circle returns from opponent selection or either car-selection
screen to its previous menu without activating the highlighted button.
Choosing Re-start driving from the replay menu asks "Re-start driving?" using
the same No / Yes choices as Exit to Dos. Escape, B / Circle, LB / L1, or LT / L2
cancels without restarting the race.

Controller steering uses the same incremental steering commands as the existing
joystick implementation, so replay files keep their original format. Replays
record gas and brake as on/off flags rather than pedal percentages.

Existing keyboard driving and replay controls remain available:

- **Up/Down** accelerate and brake; **Left/Right** steer.
- **F1–F4** select cockpit, follow, custom, and trackside cameras.
- **D** toggles the dashboard during a drive or replay. The **Show Dashboard**
  startup setting chooses the initial visibility when beginning or restarting
  a drive. Use `--dashboard:on` (the default) or `--dashboard:off`.
- **Alt+Enter** toggles desktop fullscreen, preserving the 4:3 image and restoring
  the previous window size when leaving fullscreen. Keypad Enter also works.
- **Shift+F10** switches between original synthesized and replacement Ogg music on
  music screens, keeping the current song position. It is inactive during races;
  plain **F10** retains its track-editor function.
- **Shift+F11** toggles the session's MPH display. Speed appears at the bottom
  right during races and replay playback. Use `--mph:on` to enable it from
  startup or `--mph:off` to select the default. The startup checkbox
  **Show MPH (Shift+F11)** follows **Show FPS** and keeps its saved value.
- **F11** toggles the FPS and render-time display on or off,
  including in both car-selection screens. Render time excludes physics and
  presentation waits.
- **F12** toggles HyperVision Auto on or off; **Shift+F12** cycles the fixed
  **Full → High → Medium → Low** presets.
- **Shift+F9** saves the last completed frame as a PNG in the game data directory
  (`--data-dir`, or the current directory by default). Files are named
  `SHOT0001.PNG` through `SHOT9999.PNG`, skipping names that already exist.
  Desktop, Android and browser captures preserve the game's display proportions.
  Classic 4:3 frames are saved at 320×240 and 4:3 HyperVision frames at 1280×960.
  Widescreen frames keep their render dimensions. SDL3 DOS captures its display
  surface and saves 320×200 VGA frames at 320×240. Holding the shortcut saves only once.
  Browsers save to the selected game folder when possible, otherwise download
  the PNG.
- Hold **Q** to rewind a live race; release it to resume from that point.
- **T** switches between the player and opponent or selected ghost view.
- **Escape** leaves driving or replay playback; closing the desktop window exits
  the game and removes its temporary ghost cache.

See the [gameplay notes](users.md#hypervision-and-fps-display) for HyperVision,
ghost selection, and rewind behavior.

## Sound modes

Desktop, Android and browser launchers list **No sound**, **PC Speaker**,
**Tandy**, **Ad Lib**, **MT-32**, in that order. Ad Lib remains the default and saved
preferences are preserved. Select `--soundmode:pc-speaker` for original PC Speaker
music/effects, `--soundmode:adlib` for Ad Lib, or `--soundmode:mt-32` for emulated
Roland audio. PC Speaker requires the original `PCSKIDMS.VCE` and `PCENG1.VCE`
instruments, with no ROMs or additional dependencies. On desktop, Android and
web it generates PCM for the platform audio output; DOS32 drives the
physical speaker with the same instrument sequencing.

Select `--soundmode:tandy` for the original `TDSKIDMS.VCE` and `TDENG1.VCE`
instruments. The SDL3 adapter follows TD15's three PSG tone contexts, noise,
PC speaker bass, and sampled-audio destination. Its PSSJ-3 profile uses MAME's
NCR noise behavior and the integrated chip's output polarity. No ROMs are
required. The chip core also supports NCR8496 polarity; game playback selects
PSSJ-3. DOS32, DOS16, Amiga and TempleOS do not build this emulator.

MT-32 requires a separately supplied compatible control/PCM ROM set and the
original MT instrument resources; see [MT-32 setup](mt32.md).
`--nosound` and `/ns` disable all sound and override the mode in either argument
order.

Desktop and Android run music sequencing, engine interpolation, effects and the
selected emulator on a dedicated audio worker. It follows audio-device
consumption and keeps about 30 ms of PCM queued. Game rendering and loading do
not advance this clock. Gameplay sends acknowledged commands and copies song,
instrument and effect banks into the audio worker's private arena. Stop and
release commands finish before gameplay reuses its source allocation; channel
completion callbacks return to the game thread.

The browser uses a separate serial audio WebAssembly runtime in a Web Worker.
Its PCM buffers travel directly to an AudioWorklet, independently of the page's
rendering thread, with about 40 ms queued. Both runtimes and worker scripts are
embedded in the single HTML package. Audio requires AudioWorklet support; this
path does not require shared memory or cross-origin isolation. The optional
multicore renderer retains its own hosting requirements.

Set `RESTUNTS_AUDIO_DIAGNOSTICS=1` on desktop to print worker tick/command counts,
queue-empty observations, late wakeups and the maximum queue depth on shutdown.
A queue-empty observation also counts deliberate clears, so it does not by itself
prove an audible underrun. Browser diagnostics are available through
`Module.restuntsBrowserAudio.state` (played frames, underrun frames and queued
frames). Native audio regressions deliberately stall the game thread while
checking independent song/PCM progress, pause behavior and resource reuse.

DOS32 supports PC Speaker and hardware Ad Lib/OPL; Tandy and MT-32 emulation
remain desktop/Android/web features. Original DOS16 retains its existing driver
selection. The native PC Speaker, Tandy and Ad Lib implementations do not execute DOS driver
binaries. Sound mode is separate from the Ogg replacement-music choice.

## Optional Ogg Vorbis music

All SDL3 builds, including 32-bit DOS and WebAssembly, can replace the game's
four songs with files from `assets/music/`:

| Filename | Song |
| --- | --- |
| `titl.ogg` | Title / intro |
| `slct.ogg` | Selection / main menu |
| `over.ogg` | Race end |
| `vict.ogg` | Victory |

Original synthesized music is selected at startup (Ad Lib by default, or
PC Speaker/Tandy/MT-32 when requested). Use `--ogg:on` to start with Ogg replacements
enabled, or `--ogg:off` to hear the selected synthesizer explicitly. These
options are case-insensitive; specify at most one. Press **Shift+F10** during the
intro, menus (including the track editor), or race-end/victory screens to enable
replacement music; press it again to return to the selected synthesizer. This selection lasts for
the current game session and cannot be changed during a race. Switching takes
effect at the current song position, including after loops, without restarting
the song. For matching musical positions, replacements should use the original
song timing and loop length.

Use lowercase filenames and Ogg Vorbis audio with one or two channels at
8,000–192,000 Hz. Ogg Opus and other codecs are unsupported. Every replacement
loops from its beginning while its song is active. The existing Options menu
music toggle, music volume/fades, and audio suspension apply; effects retain
their original sound. Each missing, unreadable, unsupported, or broken song
falls back independently to its original music at the current position. Original game resources remain
required. The repository includes replacements for all four songs, preserving
their original loop lengths without added ending tails or fade-outs. The
race-end track retains its original pause before repeating.

Native builds search `assets/music/` in the working directory, then beside the
executable; next they search `music/` in those same two locations, followed by
the source checkout's `assets/music/` path recorded at build time. `--data-dir`
sets the working directory to that game-data folder; without it, the startup
working directory is retained. Installed packages put available replacements in
`bin/music/`. Files can also be added to
these native runtime locations after building.

CMake packages whichever named files are present in the source `assets/music/`
directory. Reconfigure before rebuilding/installing after changing that set.
Browser builds embed them at `/assets/music/` in the offline HTML and relink kit;
reconfigure and rebuild after any music-file change. The game-folder picker does
not import subfolders. See [the asset instructions](../assets/music/README.md).

The bundled stb_vorbis decoder is compiled into the game on every SDL3 target;
no separate Vorbis library installation is required. Its license is included at
`share/licenses/restunts/stb-LICENSE`. The 16-bit Open Watcom DOS build keeps its
original music behavior.

## Validation and CI

The shared **Build release packages** workflow builds all distribution targets for
**PR validation** and **Release**, using Debian 12 for existing Linux targets
and Debian 13 for RISC-V64. The matrix includes Linux ARMv7, ARM64, RISC-V64,
both x86 SSE2 variants, Windows ARM64, and a Universal macOS 11+ package. BSD
VM jobs add FreeBSD, OpenBSD, and NetBSD x64, ARM64 and RISC-V64; FreeBSD and
NetBSD ARMv7; FreeBSD and OpenBSD x86 with SSE2; and NetBSD x86 with and
without SSE2. ARMv7, ARM64, RISC-V64, FreeBSD x86, and OpenBSD x86 compile
on matching-release x64 VMs with verified target SDKs. All BSD packages have
archive and architecture checks; ARM64 and RISC-V64 target VMs also check
the finished archives and relocated startup without game data. Native x64
and NetBSD i386 builds compile and check startup in their own userspaces. Haiku
R1/beta6 VM jobs build and check the x64 and x86 packages. Ordinary cross-built archives do not run
the full game regression suites. ARM and RISC-V64 AppImages additionally run pinned-userspace
compatibility checks under QEMU, including replay rendering and ALSA output;
see [release packages](releases.md). Linux/BSD/Haiku/macOS archives use `.tar.gz` to preserve
executable permissions; DOS, Windows, and browser archives use `.zip`.

Native Linux SDL3 tests cover the platform layer, AdLib synthesis, worker
lifecycle, and replacement of the packaged Nuked library. Audio tests check
audible PCM, pitch, engine frequency, volume, modulation, key-off, native
engine-definition pointers, unavailable-device fallback, and batch-mode cleanup.
The shared **PR validation** and **Release** workflows run the complete physics
corpus and configurable renderer coverage for the selected platforms. Their
`platforms` input is a nonempty JSON array of unique names from `dos` and
`sdl3`, defaulting to `["dos","sdl3"]`. Use `platforms: '["sdl3"]'` for Linux
x64 SDL3 only, `platforms: '["dos"]'` for DOS only, or
`platforms: '["dos","sdl3"]'` for both. Like `cameras`, this input is available
in the manual workflows and the reusable **Build and validate** workflow.
Game tests and replay reports run only for selected platforms. Both workflows
build all distribution packages regardless of the replay-test selection.

Both platforms use identical shard plans and archived Borland references. The
`cameras`, `target`, and `renderer-test-percentage` inputs apply to both; setting
the percentage to 100 tests every eligible renderer replay. SDL3 shard results
and reports have an `sdl3-` artifact prefix and fail on mismatches, execution
errors, or incomplete coverage. These dump comparisons exercise physics and
framebuffer rendering; interactive display, input, and audio have separate
platform regressions.

For an isolated local comparison against freshly generated DOS physics and
renderer oracles, run:

```sh
python3 tools/scripts/validate-native.py --build-directory out/sdl3-linux-x64 \
    --output out/native-validation --count 3
```

This requires DOSBox and a fresh output directory. It checks preserved oracle
checksums, uses `core=dynamic` and `cycles=max`, and kills DOSBox after each
capture. Full replay-corpus validation and physical hardware checks are separate
from the build matrix; a successful sample is not evidence that all replays,
controllers, or sound hardware have been exercised.

CI archives contain an installed package: executables in `bin/`, Nuked and Munt
shared libraries in `lib/` on Linux/BSD/Haiku/macOS or `bin/` on Windows, dependency
notices, and both libraries' exact sources/rebuild instructions. Roland ROMs are
never packaged. DOS packages omit both emulation libraries and
DOS32 includes CWSDPMI. Every SDL3 package also includes the single offline
`tracked.html` track editor: native packages, including DOS32 and Android ZIPs,
put it at `share/restunts/editor/tracked.html`; browser packages put it beside
`restunts.html`. Open the editor in a browser. Its styles and scripts are embedded.
The browser archive retains its audio-library relinking kit and Munt source tree.
The manual **Release** workflow publishes the exact build archives after
validation and provenance checks. See [release verification](releases.md).

## Packaging and audio-library licenses

Create a redistributable directory from a completed build:

```sh
cmake --install out/sdl3-linux-x64 --prefix out/package-linux-x64 --component Runtime
out/package-linux-x64/bin/restunts --data-dir "$PWD/stunts" --nointro
```

Distribute the complete directory, including `THIRD-PARTY-NOTICES.txt` and
`share/`. Linux, BSD, Haiku, and macOS executables find the library relative to their installed location,
so the package can be moved; Windows loads the DLL beside the executable.
Do not distribute a desktop executable alone. `--component Tests` installs a
separate test package with the same license and source material.

Nuked's full LGPL-2.1 license is in
`share/licenses/restunts/Nuked-OPL2-LICENSE`; its grant allows later versions too.
The exact library sources, local modification notices, standalone build script,
build settings, and parent build-control snapshots are in
`share/restunts/nuked-opl2-lite/`. The `README.md` there explains how to rebuild
and substitute the shared library without relinking the application.
`THIRD-PARTY-NOTICES.txt` in the package root includes the required permission
for own-use modification and reverse engineering to debug library modifications.
These terms do not relicense unrelated code or game assets.

Munt's full license texts are in
`share/licenses/restunts/MT32EMU-COPYING.LESSER.txt` and `MT32EMU-COPYING.txt`.
Its exact upstream core, standalone rebuild wrapper and compiler settings are in
`share/restunts/mt32emu/`; see `README-restunts.md` there. Native packages use a
replaceable shared library, while browser packages include its source alongside
the application-object relink kit. These licenses cover emulator code, not the
separately supplied Roland ROM data.

The Tandy PSG adaptation is BSD-3-Clause, with the complete copyright notice,
conditions and disclaimer in `share/licenses/restunts/MAME-PSG-LICENSE`.
`share/restunts/mame-psg/README.md` records its pinned MAME revision and local
changes; the adjoining C sources preserve its attribution. Android APKs also
carry `licenses/MAME-PSG-LICENSE.txt` in their assets.

The desktop game's second intro screen acknowledges its LGPL audio libraries, and
`restunts --licenses` prints the notice and package locations without needing
game resources or a display. The package regression verifies relocation and
replacement with a modified library built solely from the shipped source:

```sh
python3 tools/scripts/test-nuked-package.py --build-directory out/sdl3-linux-x64
```

## Capturing a live audio problem

Desktop builds can record the complete OPL register stream independently of
race replays. This captures synthesis history that an `.rpl` file does not
contain, including engine starts, RPM changes and the restart on replay seeking.
Tracing is off unless `RESTUNTS_AUDIO_TRACE` names an output file. Each game
launch overwrites that file; choose a new name to preserve an earlier recording.

From the repository root on Linux:

```sh
RESTUNTS_AUDIO_TRACE="$PWD/engine.trace" \
  ./out/sdl3-linux-x64/restunts --data-dir ./stunts --nointro
```

In PowerShell, set `$env:RESTUNTS_AUDIO_TRACE = "$PWD\engine.trace"` before
launching the game. Reproduce the changed engine tone, then use replay seeking
to restore it and let the restored sound play briefly. Note the approximate
race times of both events, quit normally, and retain the `.trace` file.
Unset the variable afterward to disable recording. Recording flushes once per
second; normal shutdown writes the final sample position. A disk error disables
tracing while the game keeps running.

Render the recorded synthesizer output without the game or SDL:

```sh
python3 tools/scripts/render-opl-trace.py engine.trace engine.wav
```

The renderer needs Python 3.9+ and a C compiler (`cc` by default, or `--cc`). It
builds a temporary helper from the vendored Nuked sources and replays the
recorded write timing. The WAV contains all generated PCM; SDL queue clears are
recorded as markers but are not cut from the WAV. Device latency, resampling by
the audio device and hardware playback faults are outside the trace. Keep the
original trace so it can be re-rendered after changes to the audio driver.
