# Browser / WebAssembly build

The SDL3 platform also builds with Emscripten. The output is one self-contained
`restunts.html`: JavaScript, WebAssembly, enhanced artwork, and any supplied
optional Ogg Vorbis music replacements are embedded. The Tesla Roadster and
McMurtry custom cars are bundled under `/assets/cars/` and three custom
tracks are bundled under `/assets/tracks/`. The Antarctica custom horizon
is bundled under `/assets/horizons/` and copied into the game
filesystem automatically when loading a folder. **No original game data is
included**, including stock cars, tracks, replays, sounds, fonts, or menus.
The build does not require a `stunts/` directory. The redistributable package and relink kit also exclude that data.

## Build

Install the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html),
CMake 3.25+, and Ninja. Emscripten 6.0.10 is the tested SDK version. Activate its
environment, then run from the repository root:

```sh
. /path/to/emsdk/emsdk_env.sh
emcmake cmake -S . -B out/sdl3-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/sdl3-wasm
```

Use `emsdk_env.bat` in a Windows command prompt. This build uses the same pinned
SDL3 source as native builds. Native dump tools and native regressions are not
built for the browser. The default `RESTUNTS_WASM_THREADS=OFF` build supports
offline `file://` play and renders serially. For multi-core rendering, configure
a separate build with `-DRESTUNTS_WASM_THREADS=ON`. This threaded build requires
shared memory and cross-origin isolation. Serve it over HTTPS or localhost with
both headers:

```text
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

The default offline build needs no server, shared memory, or isolation headers. The multi-core checkbox explains when
threading is unavailable. Both builds embed their runtime assets and avoid
requests for neighboring `.wasm`, `.js`, or `.data` files.

To embed replacement music, add any of `titl.ogg`, `slct.ogg`, `over.ogg`, and
`vict.ogg` to `assets/music/` before configuring CMake. These replace title,
selection, race-end, and victory music respectively. Each absent or unusable
replacement falls back to its original song. The decoder accepts mono/stereo
Ogg Vorbis at 8,000–192,000 Hz and is bundled with the game. Reconfigure and
rebuild after adding, changing, or removing recordings; the resulting HTML and
relink kit contain the configured files. No recordings are included by default.
See [music asset instructions](../assets/music/README.md).

## Extended 2D track editor

The browser build also supplies `tracked.html`, a single offline HTML file
with its styles and JavaScript embedded. Open it directly, or use
**Track Editor** on the game page to open it in a new tab. The game
itself remains a standalone `restunts.html`.
Scores on extended tracks save as `.cshig`; folder saves and save-bundle
import/export include these tables alongside `.csrpl` replays.

Selecting your own Stunts folder is required before editing. The editor reads
`TEDIT`, `SDTEDIT`, and `SDMAIN` resources from that folder for the original
palette and artwork, and requires `MAIN.RES` or `MAIN.PRE`. No original artwork
is included in the editor package. Files stay on your device.

The left controls occupy 30% of the desktop view. Hide tools / Show tools above
the canvas collapses or reopens the sidebar; small screens use a wide drawer.
A Terrain / Track library switch shows one section at a time. Each track shape
appears once, with four direction arrows updating the palette thumbnails and
the variation to place.
Terrain tools are separate from track elements; shared corner heights support
four elevation levels with automatic adjoining slopes. Shore combines any two
different materials from grass, ice, dirt, and water. Its second material row
excludes the selected primary material and appears above the four corner
previews. Track pieces use their original groups, with dirt and ice selected
through the separate road surface control. Incompatible pieces
are disabled. The canvas supports tracks up to 90 × 90 tiles, zooming, panning,
and an overview map. Paint, Shore and Level show square previews below their
tool row; the Level height choices are only shown for that tool. Right-button
dragging pans with any tool, and the Navigator minimap supports click-and-drag
positioning. Q / E rotate pieces or Shore corners, and R selects Remove.
Use **Track notes** for up to 8000 ASCII characters. Undo and redo
include terrain strokes, placements, and notes.

**Open** loads `.cstrk` files; the editor does not import legacy `.trk` files.
**Save** writes `.cstrk` directly to the selected folder in browsers with
read/write folder access, or downloads the track on the read-only fallback.
Use filenames with one to eight ASCII characters, without spaces or dots;
the extension is added automatically. Keep a downloaded track in the Stunts
folder to use it in the game, or import it on the browser game's fallback path.
The game accepts `.cstrk` tracks and `.csrpl` replays on SDL3 builds, including
WebAssembly; entries in these formats appear red in its load dialogs.

## Play from a website or offline

For direct `file://` play, open `restunts.html` from `restunts-browser.zip`.
This package uses the serial build and runs without a local server. The HTML's
location does not determine where the game looks for data.

The `restunts-browser-threaded.zip` package enables multi-core rendering,
a dedicated worker for UNIT's live AI planning, and off-main-thread audio.
Extract the full ZIP and use the launcher for your system.

- On **Windows 11**, double-click `Play-In-Browser.bat`. It opens Google Chrome,
  Chromium, Microsoft Edge, or the system default browser, in that order. The
  launcher uses the included official Authenticode-signed x64 CPython 3.14.10
  embeddable runtime in `python/`. Windows 11 on Arm64 runs it using x64
  emulation.
- On **Linux**, install Python 3.7 or later with `python3` available. From the
  extracted folder, run `./Play-In-Browser.sh`. The Bash launcher opens your
  default browser.
- On **macOS**, install Python 3.7 or later with `python3` available. Double-click
  `Play-In-Browser.command` in Finder, or run `./Play-In-Browser.command` from
  the extracted folder in Terminal. The launcher opens your default browser.

The launchers serve `http://127.0.0.1:8000/restunts.html` with the required
isolation headers. Press Ctrl+C in the launcher window to stop the server.
If your ZIP extractor removes execute permissions, run
`chmod +x Play-In-Browser.sh Play-In-Browser.command` in the extracted folder.

For manual hosting, serve the extracted threaded `restunts.html` over HTTPS or
localhost using the two isolation headers in [Build](#build).

To serve a build from the source checkout on Windows 11, install Python 3.7
or later and open Command Prompt. From the repository root, pass the directory
containing `restunts.html` to the launcher.

```bat
tools\scripts\Play-In-Browser.bat "out\sdl3-wasm-windows"
```

Use your threaded build directory to run the threaded features. The launcher
can use `py -3` or `python.exe` from your installation. Add a port after the
directory to override the default of 8000.

1. Have your own Broderbund Stunts 1.1 game files in a folder on your device.
2. Click **Choose game folder** and select the folder containing those files.
   Supported browsers remember it for this page and reopen it when permission
   is still granted. Otherwise, click **Allow folder access** to approve access
   again. Use **Change game folder** to select a different folder.
3. Choose the startup options above the game. **Skip intro** is optional.
   **Input settings** starts with **Keyboard** as the input method. **Joystick**
   and **Mouse** select the other initial driving modes. Use **Controller bindings...**
   to assign controller inputs for racing, replays, and menus. **Vibration** starts
   on. A supported controller gives impact feedback when it was the last input
   used. On supported phones, the phone vibrates for the same impacts when no
   controller is connected, after you interact with the page.
   **Show control layout** enables the touch controls. It starts on for phones
   and tablets and off for desktop browsers. A saved choice takes precedence.
   Use **Edit control layout** to move or resize the controls before starting.
   On phones, fullscreen landscape mode places them in the side areas.
   **Sound settings** contains **Sound mode** in this order: **No sound**,
   **PC Speaker**, **Tandy**, **Ad Lib** (default), **MT-32**. No sound disables
   music and effects (`--nosound`). MT-32 shows the ROM-folder picker and detected **ROM
   set** selector. PC Speaker uses the
   original PC instruments and plays PCM through WebAudio, without ROMs or extra
   dependencies. Tandy plays the original TD instruments through WebAudio
   without ROM files. Existing saved sound preferences are preserved. The Ogg
   replacement choice is remembered independently of the sound mode.
   **OGG music replacement** (formerly **New MIDI**) selects recorded Ogg music
   (`--ogg:on`); leave it unchecked to hear the chosen PC Speaker, Tandy, Ad Lib
   or MT-32 synthesizer (`--ogg:off`). It starts off unless a remembered choice enables it.
   **Graphics settings** contains **Fullscreen**, **Widescreen** (off by default;
   `--widescreen:on/off`), **Show FPS (F11)** (`--fps:on`), followed by
   **Show MPH (Shift+F11)** (`--mph:on/off`) for speed during races and replay playback,
   **Show Dashboard** (`--dashboard:on/off`), **Multi-core rendering** (`--multi-core:on/off`,
   initially on when supported), and the **HyperVision**
   selector. **Widescreen** expands HyperVision races and replays up to 20:9 and
   centers the image with black side borders on wider displays. Multi-core
   rendering requires the threaded build and an isolated page; a saved choice
   overrides its default. Offline builds keep it disabled.
   **Video mode** selects **VGA** (the default), **EGA**, **CGA**, or **Tandy**
   for the classic renderer and passes the corresponding `--videomode:` option,
   including `--videomode:tandy`. EGA, CGA and Tandy use original DOS graphics
   and dithering; HyperVision always uses VGA. The selected classic mode is
   remembered independently of HyperVision and returns when HyperVision is
   turned off. Existing saved choices keep their meaning.
   HyperVision offers **Off**, **Auto**, **Full**,
   **High**, **Medium**, and **Low**, matching Android. Auto is the browser
   default (`--hv:auto`); fixed presets pass the matching `--hv:` option, while
   Off starts without HyperVision. Show FPS and Show MPH start off. Show Dashboard
   controls visibility when starting or restarting a drive and defaults to on.
   The browser remembers this choice. Press **D** to toggle it while driving.
   The separate **Driving rules** group below graphics contains
   **Fix Power Gear Bug**, **Fix Original Collision Bugs**, **Fix Left Corner Bias**,
   **Fix Dual-Way Switching Bug**, **Fix Chicane Fast-Grass Bug**, **Amiga Grass**,
   and **OWOOT**. Each group lays out its controls horizontally and wraps to more
   lines as needed, without horizontal scrolling. Check a fix to apply it. All
   five fixes start unchecked, preserving original game behavior. Upgrades
   keep your saved driving choices. Check
   **Fix Dual-Way Switching Bug** to correct penalties for shortcuts between
   split-track branches (`--dws:off`). Check **Fix Chicane Fast-Grass Bug** to
   give green chicane areas ordinary grass grip and drag (`--cfg:off`).
   **Amiga Grass** and **OWOOT** start off. Check **Amiga Grass** to use the
   original Amiga grass grip for stock cars (`--amigagrass`). Custom-car surface
   adhesion is activated by the car resource capability flag. All settings are
   remembered for this page, including
   with read-only folder access. Earlier HyperVision checkbox choices are retained
   as Auto when enabled and Off when disabled.
4. Click **Start game**. This user gesture enables browser audio. Click the
   canvas to focus the game keyboard.

On phones and tablets, an in-game keyboard appears automatically while editing
high-score names or track/replay filenames. In track/replay **Load** dialogs,
tap the top path field to edit it. If a path contains no matching files, the
empty list stays open; tap the path again to edit it.

The keyboard offers English letters, digits, space, dash, underscore, period,
and slash. **Shift** switches between lowercase and uppercase. Use **Backspace**,
**Left**, **Right**, **Home**, and **End** to edit, then **Done** to accept or
**Cancel** to leave the field. The game stays visible beside the keyboard in
wide landscape mode and above it in other layouts. This keyboard is available
even when **Show Control Layout** is disabled. Desktop browsers keep their
existing hardware-keyboard input.

**Your game files and saves stay on your device and are never uploaded**, even
when you play from a website. Selecting a folder gives the game local access to
its files; it does not send them to the hosting server.

Immediate game files, car resources in `cars/`, tracks and high score tables in
`tracks/`, and custom opponent animations in
`opponents/animations/opp1win.webm` through `opp6win.webm`, or `opp1lose.webm`
through `opp6lose.webm`, are loaded. Animation names describe the opponent's
result. Use WebM with VP8 video; animations play silently while HyperVision is
on, keeping the game's music. Missing or unusable clips retain the original
animation. The `cars/` folder accepts `.RES`, `.PRE`, `.3SH`, `.P3S`, `.VSH`, and
`.PVS` resources directly; loose car resources in the game folder still work.
Bundled cars load automatically, alongside cars in your selected folder.
Custom horizon PNGs in `horizons/` retain their exact UTF-8 filenames. The bundled
Antarctica horizon is always available unless your folder supplies a PNG with
the same name (ignoring ASCII letter case). Reselecting a folder without that
override restores the bundled artwork. The track editor also includes
Antarctica automatically. The package contains a loose `horizons/Antarctica.png`
for sharing with tracks or copying into another installation. Other subfolders,
executables, and the HTML are ignored. The `tracks/` folder accepts
`.TRK`, `.CSTRK`, `.HIG`, and `.CSHIG` files directly. Glacier, Keukenhof, and
Ninh Binh are bundled and appear in the track menu. For matching filenames,
loose tracks take priority over your `tracks/` folder, followed by bundled
tracks. Each matching filename appears once in the track menu. Saved tracks
and updated scores remain in the game folder.
Filenames are resolved case-insensitively. Identical files differing
only in case are accepted; conflicting contents report an error. The selected
folder must contain the original game resources, including `MAIN.RES` (or
`MAIN.PRE`), `FONTDEF.FNT`, and `FONTN.FNT`. Other missing resources are reported by
the game. Files are read locally and are never uploaded.

Folder loading checks and reads up to eight files concurrently, with separate
scanning, checking, and reading progress. A horizontal yellow progress bar fills
to 50% while checking files and to 100% while reading them. Thin brown diagonal
stripes move across the fill during loading, unless reduced motion is requested.
All files are validated and read before replacing the current selection, so read
and filename errors keep the previous game data.
Large track/replay collections and cloud or network folders can still take longer.

On **Start game**, the game checks the version text in `MISC.RES` (preferred) or
`MISC.PRE`. It requires Broderbund Stunts 1.1 (12 Feb. 1991), while allowing
modifications to other resources. A missing or incompatible version displays an
error on the page; reload and choose the correct game folder before starting
again.

## Saving and browser support

Chrome and Edge support a folder picker with **read/write** permission. After
that permission is granted, game saves are written directly into the selected
folder, preserving existing filename casing. The game waits for each write to
finish before treating the file as closed. Disk failures are reported to the
game and on the page. Deletions are also propagated. Closing or reloading a tab
while a save is in progress can interrupt it; wait until the page reports the
save is complete.

The selected directory handle and startup settings are stored in IndexedDB
for this HTML's location; original game data is not stored in that database. On
reopening, the game checks read/write permission and asks for approval through
**Allow folder access** only when needed. Clearing browser storage, moving the
HTML, or browser restrictions can require selecting the folder and startup
choices again. If storage is unavailable, folder selection, startup options, and
saving still work for the current session.

Firefox, Safari, and other browsers without that API use a read-only directory
picker and require selecting the folder each time. That picker may scan all
subfolders before returning the selection, including folders whose files the game
ignores; keeping unrelated large subfolders outside the game folder avoids that
browser-controlled delay. The page shows **Export saves** and **Import saves, tracks, or replays**
only on this fallback path (or after a direct-write failure). Export downloads a
JSON bundle of changed/new tracks, replays, high scores, and configuration files;
it does not copy unchanged original resources. Select the game folder and import
that bundle before starting the next session. Imported files are available to
the game in memory; this fallback does not overwrite the selected disk folder.
Deleting files in fallback mode affects the current session only. Landscape
cache files are regenerated rather than exported.

**Shift+F9** captures the last completed game frame as a PNG. With read/write
folder access, screenshots are saved directly to the selected game folder as
`SHOT0001.PNG` through `SHOT9999.PNG`, skipping existing names. With read-only
folder access, or if the folder write fails, the PNG is downloaded instead.
Screenshots are separate from the JSON save export.

Browser support for directory writes is described in
[Chrome's File System Access documentation](https://developer.chrome.com/docs/capabilities/web-apis/file-system-access)
and [MDN's directory picker reference](https://developer.mozilla.org/en-US/docs/Web/API/Window/showDirectoryPicker).
Both paths work offline. Browser settings and policies may restrict folder
access. Audio needs a user gesture; browser shortcuts can take precedence over
some function keys. Check **Fullscreen** in Graphics settings before clicking
**Start game** to enter fullscreen with that same click. This preference starts
off and is remembered with the other startup settings. If the browser refuses
fullscreen, the game continues in the page. The page's **Fullscreen** button and
**Alt+Enter** remain available during play. Entering fullscreen requests
landscape orientation even when the phone is held upright, and keeps it in
landscape as the device rotates.
The orientation lock is released when fullscreen ends. This requires browser
support for the Screen Orientation lock API; if it is unavailable or refused,
fullscreen still works with the browser's normal orientation behavior.
With the canvas focused, **F12** toggles HyperVision Auto and **Shift+F12** cycles
fixed **Full → High → Medium → Low** presets. **F11** toggles FPS and render
time. If your browser intercepts F11 for fullscreen, enable **Show FPS (F11)** in
Graphics settings before starting. **Shift+F11** toggles the session's MPH
display and preserves the saved launcher checkbox. Speed appears at the bottom
right during races and replay playback. **Shift+F10** switches between Ogg
replacement music and the selected original synthesizer during the intro, menus,
and race-end/victory screens.

The browser presents frames through SDL3's WebGL renderer and uses WebAudio
output. Scene rendering runs on the CPU. **Multi-core rendering** uses
background CPU workers by default in supported threaded builds. Offline builds
render serially. Asyncify preserves the existing
nested game/menu loops. Browser waits share one scheduler: explicit waits also
satisfy the bounded input/presentation yield interval, and SDL's additional
implicit sleeps are disabled. Each wait resumes through a `MessageChannel` task
so repeated short waits do not accumulate the browser's nested-timer minimum.
The existing game clock still targets 60 visual FPS in HyperVision; physics and
replay formats use the same game code as native builds. This does not require
an Emscripten main-loop callback or change the native VSync setting.
Background tabs may still be throttled by the browser.

## Distribution and rebuilding the audio library

```sh
cmake --install out/sdl3-wasm --prefix out/package-wasm --component Runtime
```

The installed game `restunts.html` and editor `tracked.html` each run by
themselves; the editor needs no adjacent stylesheets or scripts. Redistribute
the complete package to include both HTML files, the required dependency notices,
licenses, and both audio libraries' sources/relink materials. Original game
files and Roland ROMs must be supplied separately by each player.
Do not copy them into the package.

The browser links Nuked OPL2 Lite and Munt libmt32emu statically. The package
includes their exact source and a standalone relink kit under
`share/restunts/wasm-relink/`, with the Munt core in the adjoining `../mt32emu/`.
The kit contains
the compiled application/SDL objects, enhanced artwork, any embedded optional
music replacements, HTML shell, and build instructions. Recipients can modify
and rebuild either audio library and relink the HTML without the game's source,
original game data or Roland ROMs. Use the SDK version recorded
in the kit. See its `wasm-relink.md` and `THIRD-PARTY-NOTICES.txt` for details.

## Verification

The pacing regression builds a small WebAssembly fixture with the real Asyncify
wait implementation, then runs it in Playwright without original game data.
It checks that input polling shares explicit waits, repeated short waits resume
through browser message tasks without nesting timers, and waits complete even
when animation callbacks are unavailable. Activate the Emscripten SDK and install
Playwright as described below, then run:

```sh
NODE_PATH="$PWD/out/wasm-test-tools/node_modules" node tools/scripts/test-wasm-pacing.js \
    --sdl-include out/sdl3-wasm/_deps/sdl3-src/include
```

Use `--browser firefox` for Firefox. `--emcc` accepts an explicit compiler path,
and `--sdl-include` names the SDL3 public include directory from a configured build.

The actual WebAssembly file I/O regression checks asynchronous commit ordering
and failure propagation with Node.js (included in the SDK):

```sh
emcc -O2 -Wno-pointer-sign -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS \
    -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 -sENVIRONMENT=node -sEXIT_RUNTIME=1 -sASSERTIONS=1 \
    src/restunts/tests/test-wasm-fileio.c src/restunts/platform/sdl3/file.c \
    src/restunts/c/fileio.c -o out/test-wasm-fileio.js
node out/test-wasm-fileio.js
```

The launch-form browser test needs Node.js and Playwright, but no Emscripten
build or game files. It checks startup flags, sound enable/disable, remembered
settings, migration of removed preferences, mobile layout, one-click startup
fullscreen and nonfatal request denial, fullscreen canvas sizing,
and concurrent folder loading with filename validation and failed-import recovery
with a stub for the native runtime:

```sh
NODE_PATH="$PWD/out/wasm-test-tools/node_modules" node tools/scripts/test-wasm-shell.js
```

Set `CHROMIUM_EXECUTABLE_PATH` to use an existing Chromium installation.
This form test does not exercise the native touch controls or renderer.

The full browser smoke test uses Node.js and Playwright with Chromium installed:

```sh
npm install --prefix out/wasm-test-tools playwright
out/wasm-test-tools/node_modules/.bin/playwright install chromium firefox
NODE_PATH="$PWD/out/wasm-test-tools/node_modules" node tools/scripts/test-wasm.js \
    --html out/sdl3-wasm/restunts.html --data-dir stunts
```

Add `--browser firefox --output out/wasm-browser-test/firefox-results` to run
the same smoke test in Firefox. Chromium and Firefox have both been tested.
Use `--browser-executable /path/to/browser` to select an existing browser.
Both the pacing driver and full smoke test accept `--serve` to use a temporary
loopback HTTP server when browser policy prevents local-file navigation. This
mode exercises the same functional assertions and rejects runtime dependencies,
but does not verify offline `file://` access. Omitting `--serve` preserves the
offline-file test. For a threaded build, use `--serve --multi-core`; the temporary
server supplies isolation headers and the test checks that renderer workers
actually start. `--serve --no-isolation` checks the serial build without those
headers. Add `--track /path/to/glacier.cstrk` to load an extended track as the
startup track in browser memory while leaving the input game folder unchanged.
Add `--idle-only` to check that the main-menu idle demo starts and keeps playing;
this waits for the normal idle timeout and requires `DEFAULT.RPL` in the supplied folder.

The game data path is a local test input only; it is not embedded or packaged.
The test opens the HTML with `file://`, rejects runtime network dependencies,
checks that original resources are absent until a folder is selected, exercises
keyboard gameplay and fallback save round trips, and checks direct-write
behavior using test directory adapters. Remembered-folder checks exercise real
IndexedDB across reloads with simulated permission approval, denial, and retry.
The real native directory picker and permission dialogs still require a manual
browser check.

## MT-32 audio

The **Sound settings** group offers No sound, PC Speaker, Tandy, Ad Lib, and MT-32
in that order, and independently enables
**OGG music replacement**. For MT-32, select your own control/PCM ROM folder and
choose a detected model if several complete sets are available. With File System
Access support, the page remembers a read-only folder handle; use the access
button if the browser requires permission again. The fallback directory input
requires selecting the ROM folder again after reloading. ROM files are read
locally into a separate virtual folder and are never uploaded, saved with game
files or embedded into the distributed HTML. See [MT-32 setup](mt32.md).
