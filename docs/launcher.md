# Native desktop startup window

Desktop builds include `restunts-launcher` (`restunts-launcher.exe` on Windows).
Run it to select your writable original Stunts 1.1 game folder and startup
options, then choose **Start game**. The launcher validates the game's version before
starting the sibling `restunts` executable. Keep the complete runtime package
together. The original game data is supplied separately.

The launcher uses native Windows and Cocoa controls, GTK on Linux and the BSDs,
and wxQt with the Haiku Qt platform/style plugins on Haiku. The same C++ source
implements all seven desktop platforms. Web and Android keep their existing
startup interfaces; DOS builds do not depend on wxWidgets.

The separate [ghost generator window](genghost.md), `genghost-gui`, uses the same
toolkit and desktop platform support. It starts the existing sibling `genghost`
command-line executable. Both windows are included in the Runtime package, with
separate application-menu entries on Linux and BSD and `Genghost.app` on macOS.

**Track editor...**, beside **Ghost generator...**, opens the packaged
`tracked.html` in your default browser. The startup window stays open. Select
your game folder in the editor; you can open it before choosing a folder in
the startup window.
In standalone Linux play, this opens a persistent copy under your Downloads folder at
`Chocolate Stunts/Track Editor/tracked.html`, with a home-folder fallback when
Downloads is not configured. The launcher refreshes that copy from the package
when it changes. The game's **New/Edit Tracks** entry for an extended track uses
the same browser-opening path. The copy remains usable after the game or
launcher exits or the AppImage is unmounted. Flatpak browser entries are granted
explicit read access through the document portal.

Choose **Multi-replay...** beside **Track editor...** to watch several replays
on one track. Choose a folder containing replay files. The track list shows
the number of matching replays in parentheses. Tracks with the same name but
different track content appear as separate entries. Select a track, check the
`.rpl` and `.csrpl` files you want to watch or use **Select all**, then choose
**Start replay**. If a replay uses a custom car, install its car-ID ZIP or
extract its resource files into `cars/` in the game-data folder selected in
the launcher. The game lists any missing car IDs before playback.

Playback starts directly in the replay viewer. Each car follows its original
recording, including AI opponents. The replay toolbar seeks through all the
recordings together. Cars from shorter recordings stay at their final positions.
Press **T** for the next car or **Shift+T** for the previous car. The top-right
label shows the replay filename for the current car. The dashboard and car
sounds follow the selected car. Press **D** to toggle the dashboard. Choose
**Main menu** from the replay menu to leave playback.

The left column contains **Startup options**, **Input settings**, and
**Driving rules**. The right column contains **Sound settings** and
**Graphics settings**.

In **Input settings**, **Input method** selects the initial driving device in
the game. Choose **Keyboard** (the default), **Joystick**, or **Mouse**. The
launcher remembers your selection for the next launch.
**Controller vibration** starts enabled and controls rumble for connected
controllers that support it.

Choose **Controller bindings...** in **Input settings** to assign actions to
gamepad buttons, triggers, and sticks. The **Racing**, **Replay**, and **Menus**
tabs let the same control have different actions in each part of the game.
**Save** remembers the bindings immediately for future launches. Use
**Restore defaults** to show the original bindings, then **Save** to apply
them. **Cancel** closes the window without saving your edits.

The **Sound settings** group contains the sound mode, **OGG music replacement**
(formerly **New MIDI**), and the MT-32 ROM-folder/model controls. The mode list
is ordered **No sound**, **PC Speaker**, **Tandy**, **Ad Lib**, **MT-32**. Ad Lib remains the default;
Ogg replacements start disabled unless a saved preference enables them. Existing saved choices
are preserved. PC Speaker uses the original PC instrument resources and plays
PCM through the normal audio device, with no ROM folder or extra dependencies.
Tandy plays the original TD instruments through the normal audio device too;
it needs the TD instrument resources in the game folder and no ROM files.

Choose MT-32, browse to your own read-only control/PCM ROM folder, and select a
model when several complete sets are detected. The ROM path and model are saved
separately from the game folder. Invalid or incomplete selections are reported
before starting; they do not silently select AdLib. See [MT-32 setup](mt32.md).

**Video mode** in **Graphics settings** selects **VGA**, **EGA**, **CGA**, or
**Tandy** for the classic renderer, with VGA as the default. EGA, CGA and Tandy
use the original DOS graphics and dithering. HyperVision always uses VGA graphics;
turning it off restores the selected classic mode. This selection is saved per
user, preserving existing saved choices, and passes `--videomode:vga`,
`--videomode:ega`, `--videomode:cga`, or `--videomode:tandy` to the game.

**HyperVision** starts at **Auto**. **Fullscreen**
controls the game's initial window state. Selections, including the game folder,
are saved per user on Start. Cancel leaves saved preferences unchanged. The game
runs as a separate process and remains running after the launcher closes. The
AppImage hides the startup window and waits for the game to exit so its mounted
assets remain available.

**Widescreen**, between **Fullscreen** and **Show FPS**, starts off. It passes
`--widescreen:on` or `--widescreen:off` to the game and is saved with the other
settings. With HyperVision enabled, racing and replay views expand to the
widest supported aspect up to 20:9. Wider displays center the 20:9 image with
black side borders. Menus and the intro keep their 4:3 presentation.
**HyperVision** has its own row, with its label beside the selector.

In **Graphics settings**, **Show MPH (Shift+F11)** follows **Show FPS**. It starts
off and selects `--mph:on` or `--mph:off` for the game. The display shows
MPH at the bottom right during races and replay playback. Shift+F11 toggles it
for the current game session and preserves the saved checkbox.

**Show Dashboard** starts on and controls the initial dashboard visibility.
The launcher saves the choice with the other graphics settings and passes
`--dashboard:on` or `--dashboard:off` to the game.

In **Driving rules**, check a fix to apply it. Leave it unchecked to preserve
original game behavior.

| Checkbox | Effect when checked | Game argument |
| --- | --- | --- |
| **Fix Power Gear Bug** | Corrects power gear and anti-power gear and restores aerodynamic slowdown. | `--pg:off` |
| **Fix Original Collision Bugs** | Corrects obstacle collisions and steering after opponent contact. | `--lc:off` |
| **Fix Left Corner Bias** | Makes steering and skid-angle rounding symmetrical. | `--lcb:off` |
| **Fix Dual-Way Switching Bug** | Corrects penalties for shortcuts between split-track branches. | `--dws:off` |
| **Fix Chicane Fast-Grass Bug** | Gives green chicane areas ordinary grass grip and drag. | `--cfg:off` |

All five fixes start unchecked. Upgrades keep your saved driving choices.
Check **Amiga Grass** or **OWOOT** to enable those rules.

Use the launcher from your desktop application menu where installed. macOS
packages include `Restunts.app`; keep it beside the package's `bin`, `lib` and
`share` directories. `run-restunts.sh` also opens the window with no arguments.
The AppImage opens the startup window with no arguments. Use
`bin/restunts.AppImage --genghost` to open the ghost generator window. Put this
selector first; any remaining arguments, such as `--data-dir "/path/to/Stunts"`,
go to that window. The selector is available in newly built images; existing
released AppImages are unchanged. Passing game arguments to the AppImage or
calling `bin/restunts` directly retains command-line use:

```sh
bin/restunts --data-dir /path/to/Stunts --fullscreen:on
```

`restunts-launcher --data-dir FOLDER` overrides the initial folder. `--game PATH`
selects another compatible game executable instead of the sibling executable.
`--wait-for-game` hides the window after Start and keeps the launcher process
alive until the game exits; the AppImage uses this mode automatically.
`restunts-launcher --track-editor` opens only the track editor, without showing
the startup window or changing saved settings.

## RecompLauncher

For Easy Setup, choose your extracted Brøderbund Stunts 1.1 game folder
(February 12, 1991). RecompLauncher imports the game files into the install
folder and starts the game directly. To add an extracted desktop package,
open **Bring Your Recomps** in the **Library** and select the folder
containing `recomplauncher.json`.

Use the game page to change startup settings or choose **Open game data**.
The imported files are under `recompdata/game` in the install folder. The
import leaves your original folder alone. Tracks, replays, and high scores in
`recompdata/game` and its `tracks` subfolder are included in RecompLauncher
backups. Running Easy Setup again keeps the managed copy and any progress in
it. You can add custom cars and tracks to the managed game folder.

On Linux, RecompLauncher starts the unpacked AppImage. When the in-game
track editor opens in a browser, its HTML is staged under
`recompdata/cache/Track Editor/`.

## Per-user settings

Preferences are stored in `launcher.ini` at these locations:

| Platform | Directory |
| --- | --- |
| Windows | `%APPDATA%\Restunts` |
| macOS | `~/Library/Application Support/Restunts` |
| Linux, FreeBSD, OpenBSD, NetBSD | `$XDG_CONFIG_HOME/restunts`, or `~/.config/restunts` |
| Haiku | The user's native settings directory, normally `/boot/home/config/settings/Restunts` |

The other startup choices and the selected folder are saved on Start. Deleting this
file restores the initial defaults. The desktop launcher does not store preferences
in the game directory or change another user's choices. The game continues to
read and write tracks, replays and other game files in the selected game folder.

## Building

CMake enables `RESTUNTS_BUILD_LAUNCHER` by default for Windows, Linux, macOS,
FreeBSD, OpenBSD, NetBSD and Haiku game builds. This option builds both
`restunts-launcher` and `genghost-gui`. A C++11 compiler is required.
Except on Haiku, CMake downloads the official wxWidgets 3.2.12 release archive
and verifies its SHA-256 hash. Only the static core/base libraries are linked
into both windows, with web, media, networking, OpenGL and optional image codecs
disabled.
Haiku defaults to the HaikuPorts wxQt 3.2.4 system package, which carries
platform fixes absent from the upstream archive. Its core/base libraries remain
system runtime dependencies. The package includes the matching upstream license
texts downloaded from the official 3.2.4 tag with verified SHA-256 hashes.

Linux and BSD builds additionally need GTK 3 development packages, and users
need the matching GTK runtime. For example, install `libgtk-3-dev` on Debian,
`gtk3` on FreeBSD, `gtk3+` on NetBSD, or `gtk+3` on OpenBSD. Haiku builds need
`wxqt_devel`, `qt5_devel`, `libsdl_devel` and `qthaikuplugins`, including matching
Qt platform and style plugins at runtime. On the hybrid system use
`wxqt_x86_devel`, `qt5_x86_devel`, `libsdl_x86_devel` and `qthaikuplugins_x86`.
The dependency installer selects these packages automatically. macOS uses the Xcode SDK and does not
need an external GUI toolkit. The AppImage SDK selects GTK 2 to retain its
historical distribution baseline and bundles its GUI runtime dependencies.

Windows x86 release builds use Debian 12's GCC/G++ 12 MinGW-w64 win32-threading
MSVCRT toolchain. GCC 13's win32 C++ runtime imports Vista-only condition-variable
APIs even when XP macros are set. CMake audits both x86 GUI executables after
linking for XP-incompatible imports; no-SSE2 builds additionally reject SIMD
instructions.
A failing audit fails the build. Windows x64 and ARM64 retain their existing
Windows 7 and Windows 10 baselines.

For an installed toolkit during local development, configure with
`-DRESTUNTS_SYSTEM_WX=ON`. This requires wxWidgets 3.2 or newer, and uses its
installed version and configuration. This is already the default on Haiku;
other release builds use the pinned source. `RESTUNTS_WX_TOOLKIT` can select a
specific bundled backend, for example `gtk2` for the historical AppImage SDK.
The optional `RESTUNTS_SYSTEM_WX=OFF` wxQt source build on Haiku has not been
validated and omits the HaikuPorts patches.

For a game/tools-only or headless development build, use
`-DRESTUNTS_BUILD_LAUNCHER=OFF`. This excludes both desktop windows and removes
the C++ GUI dependency. Web, Android, DOS, Amiga and standalone generator builds
exclude both windows automatically.

With native regressions enabled, CTest includes `launcher-options`,
`launcher-game-data` and `genghost-gui-options`. They test settings, arguments,
ghost input validation and game-resource validation without opening a display.
A successful build still needs target-system GUI verification for folder selection,
DPI scaling, process startup and persistence.
The production launcher has been exercised on Linux and Windows XP SP3 with
QEMU's Pentium III CPU model (no SSE2), including native folder selection, process
arguments, saved preferences and Cancel. macOS packages additionally have a hosted CI smoke test; native BSD and Haiku
GUI verification remains outstanding.

## macOS package smoke test

After the Universal package is built, CI downloads and verifies that archive in
an isolated macOS 15 job. It opens its actual startup window, verifies sound is
on and the intro is enabled, and activates **Start game**. ScreenCaptureKit
records only that game's system audio during an uninterrupted intro interval.
The test checks decoded PNG content, recognizes the main-menu labels, clicks
**Let's Drive**, and verifies a new cockpit view responds to acceleration.
Recorded PCM must contain sustained, varying sound across multiple seconds;
empty, silent, constant and truncated captures fail.

The `macos-smoke-evidence` artifact retains window screenshots, intro WAV audio,
OCR and signal measurements, device information and logs for 14 days, including
on failure. Game data and the extracted runtime stay in a temporary directory.
The package archive is not rebuilt or modified by this check.

To run the same check on a logged-in macOS 14+ desktop with Xcode Command Line
Tools and original game data, install the pinned image validator and supply a
verified package and its source commit:

```sh
python3 -m pip install -r tools/scripts/requirements-macos-smoke.txt
python3 tools/scripts/test-macos-smoke.py \
    dist/packages/restunts-macos-universal.zip /path/to/Stunts \
    out/macos-smoke --commit "$(git rev-parse HEAD)"
```

The output directory must be new. The desktop session needs Screen Recording,
Accessibility and event-posting access; GitHub's hosted macOS images preconfigure
these permissions for their runner. The check fails with diagnostics when
capture or a CoreAudio output device is unavailable. It uses app-filtered system
loopback audio, not a microphone or an audio-synthesis trace. Existing launcher
preferences are restored when the test ends.
