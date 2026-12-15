# Android port

The Android APKs run in landscape. `android-armv7` contains 32-bit ARM
(`armeabi-v7a`) libraries and supports Android 5.0 (API 21) or newer, including
the Samsung Galaxy S5 SM-G900F. `android-arm64` contains 64-bit ARM (`arm64-v8a`)
libraries and supports Android 5.0 (API 21) or newer on phones and Android TVs
running a 64-bit ARM Android system. Each APK contains only its target
architecture. Some TVs with 64-bit CPUs run 32-bit Android; those need the
ARMv7 APK. Android 4.x is below the supported SDL3/native-toolchain minimum.

## Game files

The APK does not contain original Stunts game data. On phones and TVs with a
working system document picker, use **Choose game folder** to select your
Brøderbund Stunts 1.1 (12 Feb. 1991) game files. TVs without a working picker can
use the app's TV game folder, described below. The selected folder holds original
resources, custom cars, opponents, graphics, tracks, replays, high scores and any
other game files.
Car resources may be placed directly in the game folder or in its `cars/`
subfolder. The bundled Tesla Roadster and McMurtry cars load automatically from
the app's private `cars/` folder alongside its music and skyboxes.
The game APK also includes **Antarctica**, a snowy mountain horizon for extended
tracks, in its private `horizons/` folder. Tracks using `Antarctica.png` can play
without copying the image into the selected game folder. A matching PNG in that
folder's `horizons/` subdirectory takes priority over the bundled artwork.
The bundled image stays separate from synchronized game files and is retained
when changing or refreshing the selected folder.
The game APK bundles Glacier, Keukenhof, and Ninh Binh as `.CSTRK` tracks. They
appear automatically in the track selector from the app's private `tracks/`
folder. Your own `.TRK` and `.CSTRK` tracks may remain loose or go directly in
`tracks/` in the selected game folder. Loose files take priority over files in
`tracks/`, and files in the selected folder take priority over matching bundled
tracks. Optional `.HIG`/`.CSHIG` high score tables can accompany them. Updated
scores and saved tracks are written to the selected game folder.
The choice is remembered. Copy custom content into this folder with a file
manager, then press **Start game** again to load it.

For **Import Stunts ZIP**, first select the ZIP. After validation, a dialog
explains that you need to choose its extraction folder. Tap **OK** to open
Android's folder picker, then create or select **Documents/Chocolate Stunts**
(or another destination). The app extracts the game into that exact folder and
remembers it. Only the selected game folder receives persistent read/write
access; no grant for all of Documents or the whole storage is needed. ZIPs may
contain a parent directory around the game files; its game root is extracted
without that wrapper. Choose an empty destination for different game data:
ZIP import preserves existing files and refuses to replace different contents.
An interrupted extraction can leave completed files in the destination; retrying
the same ZIP reuses identical copies and finishes missing files.

Both folder selection and ZIP import require `MAIN.RES` (or `MAIN.PRE`),
`FONTDEF.FNT` and `FONTN.FNT`, and validate the `gver` resource in `MISC.RES`, or
`MISC.PRE` when no unpacked resource exists. The accepted value is exactly
`Version 1.1 (Feb 12 1991)`, matching the common SDL3 startup check. A present
but invalid `MISC.RES` does not fall back to `MISC.PRE`. Other game resources
are not compared, so custom content remains supported. Validation also runs
before every start; bad or missing data does not replace the last working cache.
The game reports other missing resources during loading.

No network or broad storage permission is declared. With a system document
picker, access follows the
[Android Storage Access Framework](https://developer.android.com/training/data-storage/shared/documents-files),
using its grant for one folder. The TV fallback also needs no storage permission.
For system picker selection, prefer a normal shared folder such as Documents
rather than `Android/data`, which newer Android versions restrict. The document provider must support creating, renaming and deleting
files so failed replacements can preserve previous data. Game content is limited
to 4096 files/subfolders and 256 MiB in total, including custom videos.

The native game uses a private working cache because document-provider URIs
cannot be opened as normal filesystem paths. Every **Start game** refreshes
that cache from the selected folder, including externally edited, added and
deleted files and empty subfolders. This cache is managed automatically; users only manage the one
selected public game folder. Bundled optional port artwork/music and launcher
preferences remain in app storage, with custom content in the game folder
available to the existing resource loaders.

Completed game writes and screenshots are copied to the selected game folder
immediately. Failed copies retain a durable pending copy outside the replaceable
cache and show an explanation; **Start game** retries them before refreshing.
If the shared file was also edited, the app preserves both versions and reports
the conflict. Rename the shared version to keep it, then retry to publish the
pending game write under its original name. Files in a folder chosen through
the system picker survive app uninstallation; after reinstalling, choose that
same game folder. The app-owned TV fallback folder is deleted on uninstall;
back it up first. Private preferences, cached data and unexported pending writes
are removed by clearing app storage or uninstalling.

**Startup options** contains **Skip intro**. **Input settings** contains
**Vibration** for phone and controller feedback during impacts, **Tilt steering**
and **Show Control Layout** for the touch circles. **Sound settings** contains
**Sound mode** and **OGG music replacement** (formerly **New MIDI**).
The modes are ordered **No sound**, **PC Speaker**, **Tandy**, **Ad Lib**, **MT-32**.
Ogg replaces music independently of the selected sound mode. MT-32 reveals its
ROM-folder and ROM-set controls. Ad Lib and Vibration start enabled, and Skip
intro starts disabled. These choices are
remembered without resetting existing preferences. PC Speaker plays the original
PC music/effects as PCM through the normal audio output; it requires no ROMs
or extra dependency installation. Tandy plays the original TD instruments as
PCM and requires no ROM files. Selecting No sound passes `--nosound`, and
selecting Skip intro passes `--nointro`.

**Graphics settings** contains **Video mode**, **Widescreen** (off by default),
**Show FPS** for the FPS/render-time display, **Show MPH (Shift+F11)** for speed
during races and replay playback, **Show Dashboard** (on by default),
**Multi-core rendering** (`--multi-core:on/off`, initially on unless a saved
choice overrides it), and the **HyperVision** selector with **Off**, **Auto**,
**Full**, **High**, **Medium**, and **Low** presets. **Widescreen** expands
HyperVision races and replays up to 20:9 and centers the image with black side
borders on wider displays.
Directly below it, **Driving rules** groups **Fix Power Gear Bug**,
**Fix Original Collision Bugs**, **Fix Left Corner Bias**,
**Fix Dual-Way Switching Bug**, **Fix Chicane Fast-Grass Bug**,
**Amiga Grass**, and **OWOOT**. Each settings group
places its controls side by side and wraps onto additional rows on smaller
screens, keeping every option visible without horizontal scrolling. The
HyperVision label and selector share their own horizontal row; other settings wrap
when needed. Start game applies all selections and remembers them for later
launches. Show MPH starts off and passes `--mph:on` or `--mph:off`.
With a keyboard, Shift+F11 toggles it for the current session without changing
the saved checkbox. Show Dashboard passes `--dashboard:on` or
`--dashboard:off` to set the initial dashboard visibility. Press D during
a drive to toggle the dashboard. Defaults use original AdLib music, hide FPS,
keep **Show Control Layout** checked, and leave HyperVision off.
Check a driving fix to apply it. The five fixes start unchecked, preserving
original game behavior. Upgrades keep your saved driving choices. Check
**Fix Dual-Way Switching Bug** to correct penalties for
shortcuts between split-track branches (`--dws:off`). Check
**Fix Chicane Fast-Grass Bug** to give green chicane areas ordinary grass grip
and drag (`--cfg:off`). **Amiga Grass** and **OWOOT** start off. Check
**Amiga Grass** to use the original Amiga grass grip for stock cars. Use the
same driving rules that were selected when generating a ghost or recording
a replay.

**Video mode** selects **VGA** (the default), **EGA**, **CGA**, or **Tandy** for
classic graphics. EGA, CGA and Tandy use the original DOS conversion tables
and dithering. Tandy provides the original 320x200, 16-color option through
`--videomode:tandy`. HyperVision always keeps VGA graphics. Existing saved
choices keep their meaning; the classic selection is remembered and restored
when HyperVision is turned off.

Custom car capabilities are declared by each car's resources and activate
automatically. For example, a car with the `fand=1` resource uses surface adhesion
at zero speed on loops and vertical roads. Cars without this flag retain their
original driving behavior.

## Touch controls

With **Show Control Layout** checked in the launcher and **Keyboard** input
selected in Options, transparent circles appear in their default or saved
positions. Unchecking **Show Control Layout** hides the circles. Direct touch on
menus, car/opponent choices and replay controls, including the timeline and swipe
seeking, remains available. The circles are hidden throughout the intro. Tap the
screen to skip it.

Choose **Edit Control Layout** in the launcher's **Input settings** and drag any
circle to a new position. The slider in the center resizes all circles from their
original size up to three times that size. Tap the green checkmark in the upper
right to save the layout for future sessions. Tap the red cross or press Android
Back to discard the draft. Circles stay inside the usable screen area, clear of
display cutouts and system bars. The default layout leaves at least 10 pixels
between each circle and the usable screen edges.

Left and right arrows steer. The up and down arrows accelerate and brake. You can
hold several circles at once. Moving outside a circle releases that control.

With **Vibration** enabled, the player's suspension bump, wall scrape, and crash
sounds produce a short 40 ms phone vibration during racing and replay playback.
This includes slow wall contacts that make a sound without crashing, and crashes
into the opponent, walls, or solid scenery. Existing sounds are preserved: silent
car-to-car contact stays silent and does not vibrate. Soft landings, impacts affecting only the opponent,
disabled sound effects, paused replays, and timeline seeking do not vibrate. Devices
without a vibrator skip the effect. Vibration stops when the app loses focus.

A connected controller also gives a 40 ms rumble for these same sounds when it
was the last input used. Keyboard, mouse, touch, or tilt input stops controller
feedback until the controller is used again. Controllers without rumble support
skip the effect. The **Vibration** option enables both phone and controller
feedback; phone vibration remains available when using a controller.

During a live race, **Q** holds rewind. **Shift up/down** appear only with
manual gears selected. Each press sends one gear-change request, even if you
keep holding the circle. Q and shifting are hidden in menus and replays. The four
arrows navigate menus and replay controls. In the default layout, **ESC** is at
the upper left, **C** is at the upper right, and **T** is directly below **C**.
Tap **C** to cycle F1, F2, F3, the close, normal and far F3 chase views,
then F4. Tap **T** to switch which car the camera follows.
Tap the game buttons to activate choices.

All existing car/opponent and replay toolbar buttons accept direct touch,
including the camera icon, camera adjustment controls, and replay timeline.
Drag or tap the timeline to seek. In replay mode, swipe left/right above the
toolbar to skip backward/forward ten seconds, clamped to the recording's ends.
Seeking pauses playback. Text fields open the Android software keyboard.
Text-entry dialogs appear at the top so names and paths remain visible while
editing highscore names, track/replay filenames, or file-picker directories.

## Tilt steering

Enable **Input settings → Tilt steering** before starting to steer by tilting your
phone, tablet or handheld console. The game runs in landscape: lower the left
edge to steer left and the right edge to steer right. Both landscape rotations
work.
A 4-degree deadzone keeps small movements neutral; steering increases gradually
until full steering at 30 degrees. Use touch controls or a gamepad for the
accelerator and brake.

Tilt steering starts **off on every device**. Devices with a gravity sensor or
accelerometer can opt in with the checkbox. Devices without either sensor
show a disabled, unchecked option. The choice is remembered, so an earlier
saved selection takes precedence over the default. Sensor input stops and
steering returns to neutral when the app is suspended, loses focus or closes.

## Android TV

Both APKs declare touchscreen support optional and provide a TV launcher entry,
icon and banner, following [Android TV setup](https://developer.android.com/training/tv/start/start).
Use the APK matching the TV's Android ABI. TVs with 32-bit ARM Android need the
ARMv7 APK, including TVs whose processors also support 64-bit instructions.

With a working document picker, folder selection and ZIP import use the normal
flow described above. If the picker is missing or opens a broken TV screen,
choose **Use TV game folder**. Its **Choose TV ZIP** action opens the local ZIP
list directly, bypassing the system picker. The app also offers the fallback
when it detects an unavailable picker. The dialog shows the actual folder paths
for that TV; use those paths because storage locations can differ between devices.

Open the app before transferring files so it can create its TV media folder.
A typical location for a source ZIP is
`/sdcard/Android/media/org.restunts.android/Stunts11.zip`. Transfer it with a
file manager or ADB, then choose **Use TV game folder**, **Choose TV ZIP**, and
select it from the list. After validation, confirm **Extract ZIP here**. The
source ZIP is retained in the media folder. Extracted game files go in its
`ChocolateStunts` subfolder, typically
`/sdcard/Android/media/org.restunts.android/ChocolateStunts`.
You can also copy an already extracted game into that subfolder and confirm
**Use this folder** through **Use TV game folder**.

Original resources, custom cars and other custom content all belong in
`ChocolateStunts`. Tracks, replays, high scores and screenshots are copied back
there during play. Add or update custom files with a file manager or ADB, then
press **Start game** to refresh them. For example, using the typical paths:

```sh
adb push Stunts11.zip /sdcard/Android/media/org.restunts.android/Stunts11.zip
adb push CUSTOM.TRK /sdcard/Android/media/org.restunts.android/ChocolateStunts/CUSTOM.TRK
adb pull /sdcard/Android/media/org.restunts.android/ChocolateStunts ./ChocolateStunts-backup
```

This fallback reads and writes only the app's own media folder and requests no
storage or network permissions. Android deletes this
[app-owned media folder on uninstall](https://developer.android.com/reference/android/content/Context#getExternalMediaDirs()),
including the source ZIP, original game files, custom content and saved games.
Keep a backup outside it before uninstalling. Install updates with
`adb install -r PATH_TO_APK` using the same signing key to retain app data and the
TV game folder. If an update reports a different signing certificate, back up
the game folder before removing the old app.

Use an external keyboard or compatible controller for racing. The TV remote
navigates the import screen with its D-pad and center/select; Back leaves it.
In the game, basic remotes send arrows, Enter and Escape, and stay separate
from the racing joystick. This uses SDL's
[remote keyboard input setting](https://wiki.libsdl.org/SDL3/SDL_HINT_TV_REMOTE_AS_JOYSTICK).

TV remote color buttons use these gamepad face-button actions:

| Remote button | Gamepad button | Game action |
| --- | --- | --- |
| Green | A | Enter: confirm |
| Red | B | Escape |
| Blue | X | D: show or hide the dashboard |
| Yellow | Y | T: switch player/opponent view |

Green also confirms and red goes back in the launcher. Each press sends one
action; holding a color button does not repeat it. These mappings depend on
TV firmware delivering Android's standard `KEYCODE_PROG_*` events to the app.

TV remote number and channel buttons use these shortcuts in the game:

| Remote button | Keyboard key | Game action |
| --- | --- | --- |
| 1 | T | Switch player/opponent view |
| 2 | C | Cycle camera |
| 3 | Q | Hold to rewind a live race |
| 4 | R | Show or hide the replay bar during playback |
| 5 | D | Show or hide the dashboard |
| 6 or Channel Up | A | Shift up |
| 9 or Channel Down | Z | Shift down |

Buttons 1, 2, 4 and 5 send one command per tap. Release 3 to resume driving.
With manual transmission, each tap of a gear button requests one shift.

The app accepts remote digits sent directly or forwarded through Android's
system keyboard. Full keyboards and text fields keep their normal digit
behavior. Channel mappings depend on the TV firmware forwarding channel-button
events.

An external keyboard works with **Keyboard** selected: arrows drive, A/Z shift,
Q rewinds, Enter selects and Escape leaves racing/replay. Recognized gamepads
use SDL's standard controller mappings automatically, alongside keyboard input.
While racing, steer with the left stick, brake with the left trigger and
accelerate with the right trigger. A/Cross shifts down and B/Circle shifts up.
The right stick adjusts the F3 camera. Click it to select or cycle the custom
and chase views during a race or replay. Menu/Options opens the race or replay
menu. In menus, use the left stick to navigate. A/Cross, the right bumper or
clicking the left stick confirms. B/Circle, the left bumper or the left trigger
goes back. See the full
[SDL3 controller bindings](sdl3.md) for the remaining buttons and steering rules.
Remote-only racing is not a supported setup; controller guidance follows
[Android TV controller requirements](https://developer.android.com/training/tv/get-started/controllers).

## Build

Install Java 17, Python 3.12+, Android SDK platform 35 and build tools 35.0.0,
Android NDK 28.2.13676358, and SDK CMake 3.31.6. Set `JAVA_HOME` and
`ANDROID_HOME` (or `ANDROID_SDK_ROOT`) to your toolchain locations. Then run:

```sh
bash tools/scripts/build-android.sh android-armv7
bash tools/scripts/build-android.sh android-arm64
```

Omit the target (or use `all`) to build both APKs.

The helper downloads and verifies the repository's pinned SDL source, uses its
matching Android Java glue and Gradle wrapper, and builds the shared native
game through the root CMake project. Gradle 8.12 and Android Gradle Plugin 8.7.3
are pinned. SDK/NDK/CMake versions and the per-ABI minimum APIs are shared with CI in
`android/toolchain.properties`. The results are:

- `android/app/build/outputs/apk/armv7/debug/app-armv7-debug.apk`
- `android/app/build/outputs/apk/arm64/debug/app-arm64-debug.apk`

When the checkout lives on a VM shared folder, put native archives and Gradle
outputs on a local disk to avoid filesystem stalls:

```sh
bash tools/scripts/build-android.sh android-armv7 \
    -PrestuntsAndroidBuildRoot=/tmp/restunts-android-build
```

The APK then appears at
`/tmp/restunts-android-build/app/build/outputs/apk/armv7/debug/app-armv7-debug.apk`.

These commands create debug APKs with the local Android debug signing key.
Install with `adb install -r PATH_TO_APK`.

For a signed release build, keep your private keystore outside the checkout.
Set `ANDROID_KEYSTORE_FILE` to its path, `ANDROID_KEYSTORE_PASSWORD` to its password,
and `ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD` to the signing key's alias and
password. Supply passwords through your environment or secret manager, then run:

```sh
bash tools/scripts/build-android.sh android-armv7 --release
bash tools/scripts/build-android.sh android-arm64 --release
```

The results are `android/app/build/outputs/apk/armv7/release/app-armv7-release.apk`
and `android/app/build/outputs/apk/arm64/release/app-arm64-release.apk`, or the
corresponding paths below `restuntsAndroidBuildRoot` when set. Release APKs are
non-debuggable. The helper requires all signing settings; missing settings fail
before building rather than falling back to a debug or unsigned APK. Keep the
same private release key for updates. For signed builds you publish outside CI,
set `RESTUNTS_ANDROID_VERSION_CODE` to a higher code than your last published game
APK and `RESTUNTS_ANDROID_VERSION_NAME` to the version players should see.
[Android versioning](https://developer.android.com/studio/publish/versioning).

No signing keys or passwords are stored in the repository or included in APKs
or package archives.

## CI packages

PR validation and Release both call the shared package workflow. Its Android
matrix builds `android-armv7` and `android-arm64` independently and uploads
`packages-android-armv7` and `packages-android-arm64`. Both jobs build and verify
the game and the Android ghost generator for their selected ABI. Each artifact
contains `restunts-android-<cpu>.zip` and its SHA-256 sidecar. The ZIP includes the
installable `bin/restunts.apk` and `bin/genghost.apk`, these instructions,
[generator instructions](genghost-android.md), dependency licenses, and
the exact Nuked OPL2 and Munt libmt32emu library sources/build settings. Release verifies and
attests both archives with the other platform packages before publishing.
Original Stunts data is never downloaded by the Android build or bundled.

Release also publishes the signed ARM64 game APK directly as
`ChocolateStunts-<version>-android-arm64.apk`, alongside its SHA-256 file. The
APK is byte-for-byte identical to `bin/restunts.apk` in the ARM64 ZIP and goes
through the same release verification and attestation. The version is the last
component of the release tag. The game's Android `versionCode` is the Release
workflow run number plus one, so retries keep the same code and newer runs
can update older installations. Publish releases in run order, including
manually published drafts, so installed copies can update.

Recomp Launcher installs this APK and opens the game's Android launcher. Choose
or import your Stunts data and set your options in the app. Recomp Launcher's
Android Easy Setup picker offers individual files. Chocolate Stunts declares
an extracted game folder as its desktop input, so use **Choose game folder**
or **Import Stunts ZIP** with your Android device's files.
[Recomp Launcher Android builds](https://github.com/elripalda/RecompLauncher/blob/main/docs/ANDROID.md).

Each job tests the folder/ZIP importer, version validation, launcher options and
complete-folder synchronization, checks both APKs' signatures and 16 KB alignment,
verifies each target's minimum SDK (21 for both ARMv7 and ARM64) and common target
SDK, and checks that all native binaries match the selected ABI. Package
verification also checks required enhancement assets/licenses and rejects embedded
original game resources. CI builds do
not replace installation, performance, audio, controller, or lifecycle testing
on a real Galaxy S5, phone, or TV. Both game APKs include a classic launcher
icon for Android 5-7 and a JAR/v1 signature for pre-Android 7 installation;
newer systems can use their adaptive icons and newer signature schemes.

The manually dispatched Release workflow builds both apps for both ABIs as
non-debuggable release variants using the project's persistent release signing key.
Configure GitHub Actions secrets `ANDROID_KEYSTORE_BASE64` (the base64-encoded keystore),
`ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD`.
Release forwards only these signing secrets to the shared package workflow.
PR validation and local builds use debug variants by default and need no release
secrets. CI verifies release APKs against the supplied signing certificate, checks
that they are non-debuggable, and requires both v1 and v2 signature verification.
Keystores and signing credentials are kept outside the runtime package and are
not uploaded as artifacts.

Android updates require the same signing key. Debug keys from separate CI runs,
local builds, or an existing debug installation can differ from the release key,
so Android may require uninstalling the old app before installing another build.
Uninstalling removes private preferences, cache and unexported pending writes.
A public game folder selected through the system picker survives; choose it
again after reinstalling. The app-owned TV fallback media folder is deleted,
so copy its game files and saved games elsewhere before uninstalling.

## Replacing the audio libraries

The CI ZIP includes `share/restunts/nuked-opl2-lite/` with the exact library
source and its standalone CMake build. Build it with the pinned NDK toolchain,
`ANDROID_PLATFORM=android-21` for either `armeabi-v7a` or `arm64-v8a`.
`nuked-build-info.txt` records the original compiler and flags.
Replace `lib/<abi>/libnuked-opl2.so` inside a copy of the APK with the rebuilt
shared library, then use SDK `zipalign -P 16` and `apksigner` to align and sign
the modified APK with your own key. The library must retain the public ABI in
`opl2.h`. Re-signing with a different key requires uninstalling the original
app before installing the replacement. No game executable relinking is needed.

The package also includes `share/restunts/mt32emu/`, with the exact Munt source,
LGPL/GPL texts, build settings and standalone rebuild wrapper. Rebuild it for
the same NDK/ABI/API, replace `lib/<abi>/libmt32emu.so` in a copy of the APK,
and align/sign as above. See that source tree's `README-restunts.md`. Compatible
C/C++ ABI replacements are allowed; no Roland ROMs are required to rebuild either
library or included in the source package.

## Verification

The importer, version validation, launcher options, tilt steering math/default
policy, folder synchronization and local TV folder can be tested without Android:

```sh
javac -d out/android-import-tests \
    android/app/src/main/java/org/restunts/android/GameDataImport.java \
    android/app/src/main/java/org/restunts/android/GameDataVersion.java \
    android/app/src/main/java/org/restunts/android/LaunchOptions.java \
    android/app/src/main/java/org/restunts/android/TiltSteeringMath.java \
    android/app/src/main/java/org/restunts/android/GameDataSync.java \
    android/app/src/main/java/org/restunts/android/LocalGameFolder.java \
    android/tests/GameDataImportTest.java android/tests/GameDataVersionTest.java \
    android/tests/LaunchOptionsTest.java android/tests/TiltSteeringTest.java \
    android/tests/GameDataSyncTest.java android/tests/LocalGameFolderTest.java
java -cp out/android-import-tests org.restunts.android.GameDataImportTest
java -cp out/android-import-tests org.restunts.android.GameDataVersionTest
java -cp out/android-import-tests org.restunts.android.LaunchOptionsTest
java -cp out/android-import-tests org.restunts.android.TiltSteeringTest
java -cp out/android-import-tests org.restunts.android.GameDataSyncTest
java -cp out/android-import-tests org.restunts.android.LocalGameFolderTest
```

Host CTest covers touch geometry, visibility, simultaneous holds, cancellation,
single-tap shifting, replay gestures, and pointer delivery. Test installation,
audio, background/resume, keyboard, and real multitouch on the target phone.

## MT-32 audio

In **Sound settings**, choose MT-32 and select a separate ROM folder through the
system picker. The app requests read-only persistent access and copies only
recognized ROM files into a separate private cache for native playback. This
folder is independent of game-data imports, synchronization and save writeback.
Choose a detected model when multiple complete sets are present. The app
remembers the folder and model; it reports missing or revoked access before
launch. ROM images are supplied by the player and are never bundled in the APK.
See [MT-32 setup](mt32.md) for compatible sets and the command-line options.
Ogg replacements remain an independent music choice; engines and effects use
the chosen synthesizer.
