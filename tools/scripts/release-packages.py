#!/usr/bin/env python3
"""Create and verify complete release archives without original game data."""

import argparse
import gzip
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import runpy
import stat
import struct
import subprocess
import tarfile
import tempfile
import zipfile
import zlib


ROOT = Path(__file__).resolve().parents[2]
CAR_ARCHIVES = runpy.run_path(str(ROOT / "tools/scripts/prepare-car-archives.py"))
CAR_ARCHIVE_MEMBERS = CAR_ARCHIVES["CAR_ARCHIVE_MEMBERS"]
CAR_ARCHIVE_ALLOWED_FLAGS = 0x0806
CAR_ARCHIVE_DEFLATE_FLAGS = 0x0006
CAR_ARCHIVE_MAX_VERSION = 20
CAR_ARCHIVE_MIN_VERSIONS = {zipfile.ZIP_STORED: 10, zipfile.ZIP_DEFLATED: 20}
CAR_ARCHIVE_LOCAL_HEADER = struct.Struct("<4s5H3I2H")
CAR_ARCHIVE_LOCAL_SIGNATURE = b"PK\x03\x04"
MANIFEST = "PACKAGE-MANIFEST.json"
MANIFEST_VERSION = 1
README = "README-PACKAGE.txt"
RECOMPLAUNCHER = "recomplauncher.json"
GENERATED_PACKAGE_FILES = {README, RECOMPLAUNCHER}
DOS_EXECUTABLES = ("restunts", "restunto", "repldump", "repldumo", "pixldump", "pixldumo")
DOS32_EXECUTABLES = ("restunts", "repldump", "pixldump")
NATIVE_EXECUTABLES = (*DOS32_EXECUTABLES, "genghost", "restunts-launcher", "genghost-gui")
MACOS_LAUNCHER = "Restunts.app/Contents/MacOS/restunts-launcher"
MACOS_GENGHOST_GUI = "Genghost.app/Contents/MacOS/genghost-gui"
WINDOWS_AUDITED_EXECUTABLES = ("restunts-launcher", "genghost-gui")
WINDOWS_GCC_TARGETS = {"windows-x86", "windows-x86-no-sse2", "windows-x64"}
GCC_RUNTIME_NOTICES = {"COPYING3.txt", "COPYING.RUNTIME.txt",
                       "gcc-mingw-w64-copyright.txt", "README.md"}
LLVM_RUNTIME_NOTICES = {"libcxx-LICENSE.txt", "libcxxabi-LICENSE.txt", "libunwind-LICENSE.txt",
                        "compiler-rt-LICENSE.txt", "README.md"}
TARGETS = {
    "amiga-m68k": ".tar.gz",
    "android-armv7": ".zip",
    "android-arm64": ".zip",
    "dos16": ".zip",
    "dos32": ".zip",
    "freebsd-x64": ".tar.gz",
    "freebsd-x86": ".tar.gz",
    "freebsd-armv7": ".tar.gz",
    "freebsd-arm64": ".tar.gz",
    "freebsd-riscv64": ".tar.gz",
    "haiku-x64": ".tar.gz",
    "haiku-x86": ".tar.gz",
    "linux-appimage-x64": ".tar.gz",
    "linux-appimage-x86": ".tar.gz",
    "linux-appimage-x86-no-sse2": ".tar.gz",
    "linux-appimage-armv7": ".tar.gz",
    "linux-appimage-arm64": ".tar.gz",
    "linux-appimage-riscv64": ".tar.gz",
    "linux-arm32": ".tar.gz",
    "linux-arm64": ".tar.gz",
    "linux-riscv64": ".tar.gz",
    "linux-x86": ".tar.gz",
    "linux-x86-no-sse2": ".tar.gz",
    "linux-x64": ".tar.gz",
    "netbsd-x64": ".tar.gz",
    "netbsd-armv7": ".tar.gz",
    "netbsd-arm64": ".tar.gz",
    "netbsd-riscv64": ".tar.gz",
    "netbsd-x86": ".tar.gz",
    "netbsd-x86-no-sse2": ".tar.gz",
    "openbsd-x64": ".tar.gz",
    "openbsd-x86": ".tar.gz",
    "openbsd-arm64": ".tar.gz",
    "openbsd-riscv64": ".tar.gz",
    "windows-arm64": ".zip",
    "windows-x86": ".zip",
    "windows-x86-no-sse2": ".zip",
    "windows-x64": ".zip",
    "macos-universal": ".zip",
    "browser": ".zip",
    "browser-threaded": ".zip",
    "templeos": ".zip",
}
BROWSER_TARGETS = {"browser", "browser-threaded"}
BROWSER_UNIX_LAUNCHERS = {"Play-In-Browser.sh", "Play-In-Browser.command"}
BROWSER_PYTHON_FILES = {
    f"python/{name}": digest for name, digest in json.loads(
        Path(__file__).with_name("browser-python-files.json").read_text(encoding="utf-8")).items()
}
SDL3_TARGETS = set(TARGETS) - {"dos16", "amiga-m68k", "templeos"}
TRACK_EDITOR = "tracked.html"
TRACK_EDITOR_DOCUMENTS = ("cstrk-format.md", "csrpl-format.md", "cshig-format.md", "track-editor.md")
TEMPLEOS = runpy.run_path(str(ROOT / "tools/scripts/templeos-package.py"))
TEMPLEOS_PREFIX = TEMPLEOS["PREFIX"]
TEMPLEOS_ISO = TEMPLEOS["ISO"]
TEMPLEOS_PACKAGE_FILES = TEMPLEOS["PACKAGE_FILES"]
AMIGA_EXECUTABLE = "restunts"
AMIGA_PACKAGE_FILES = {AMIGA_EXECUTABLE, "restunts.map", "README.md"}
BSD_TARGETS = {
    "freebsd-x64": "FreeBSD x86-64",
    "freebsd-x86": "FreeBSD 32-bit x86 with SSE2",
    "freebsd-armv7": "FreeBSD ARMv7 hard-float",
    "freebsd-arm64": "FreeBSD AArch64",
    "freebsd-riscv64": "FreeBSD RISC-V 64-bit",
    "openbsd-x64": "OpenBSD x86-64",
    "openbsd-x86": "OpenBSD 32-bit x86 with SSE2",
    "openbsd-arm64": "OpenBSD AArch64",
    "openbsd-riscv64": "OpenBSD RISC-V 64-bit",
    "netbsd-x64": "NetBSD x86-64",
    "netbsd-armv7": "NetBSD ARMv7 hard-float",
    "netbsd-arm64": "NetBSD AArch64",
    "netbsd-riscv64": "NetBSD RISC-V 64-bit",
    "netbsd-x86": "NetBSD 32-bit x86 with SSE2",
    "netbsd-x86-no-sse2": "NetBSD 32-bit x86; SSE2 instructions are disabled",
}
BSD_BASELINES = {
    "freebsd-x64": "14.4",
    "freebsd-x86": "14.5",
    "freebsd-armv7": "14.5",
    "freebsd-arm64": "14.4",
    "freebsd-riscv64": "15.0",
    "openbsd-x64": "7.9",
    "openbsd-x86": "8.0",
    "openbsd-arm64": "7.9",
    "openbsd-riscv64": "7.9",
    "netbsd-x64": "10.2",
    "netbsd-armv7": "10.2",
    "netbsd-arm64": "10.2",
    "netbsd-riscv64": "11.0",
    "netbsd-x86": "10.2",
    "netbsd-x86-no-sse2": "10.2",
}
HAIKU_TARGETS = {"haiku-x64": "Haiku x86-64", "haiku-x86": "Haiku 32-bit x86 with SSE2"}
LINUX_ELF_TARGETS = {"linux-riscv64": "Linux RISC-V 64-bit"}
ELF_TARGETS = {**BSD_TARGETS, **HAIKU_TARGETS, **LINUX_ELF_TARGETS}
ANDROID_TARGETS = {"android-armv7": "armeabi-v7a", "android-arm64": "arm64-v8a"}
ANDROID_TOOLCHAIN_PROPERTIES = ROOT / "android/toolchain.properties"
ANDROID_MINIMUM_KEYS = {"android-armv7": "ANDROID_ARMV7_MIN_SDK", "android-arm64": "ANDROID_ARM64_MIN_SDK"}
ANDROID_VERSIONS = {21: "5.0", 28: "9"}
ANDROID_ADAPTIVE_ICON_API = 26
ANDROID_FALLBACK_ICON = "res/mipmap-anydpi-v21/ic_launcher.xml"
ANDROID_APK = "bin/restunts.apk"
ANDROID_GENGHOST_APK = "bin/genghost.apk"
ANDROID_TRACKS_README = "assets/tracks/README.TXT"
ANDROID_LIBRARIES = ("libSDL3.so", "libmain.so", "libnuked-opl2.so", "libmt32emu.so")
ANDROID_LICENSES = ("THIRD-PARTY-NOTICES.txt", "SDL-LICENSE.txt", "Nuked-OPL2-LICENSE.txt",
                    "stb-LICENSE.txt", "libvpx-LICENSE.txt", "libvpx-PATENTS.txt", "nestegg-LICENSE.txt",
                    "MT32EMU-COPYING.LESSER.txt", "MT32EMU-COPYING.txt", "MAME-PSG-LICENSE.txt")
ANDROID_DEX_PATTERN = re.compile(r"classes(?:[2-9]|[1-9][0-9]+)?\.dex")
ANDROID_SIGNATURE_PATTERN = re.compile(r"META-INF/[A-Za-z0-9_-]+\.(?:SF|RSA|DSA|EC)")
ANDROID_ASSET_METADATA = {"assets/menus/manifest.json", "assets/opponents/game/manifest.json",
                          "assets/opponents/game/unit-manifest.json",
                          "assets/skyboxes/manifest.json", "assets/music/README.md"}
ANDROID_RESOURCES = {"res/drawable/ic_launcher_foreground.xml", "res/drawable/tv_banner.xml",
                     "res/mipmap-anydpi-v26/ic_launcher.xml"}
ANDROID_METADATA = {"AndroidManifest.xml", "resources.arsc", "META-INF/MANIFEST.MF",
                    "META-INF/com/android/build/gradle/app-metadata.properties",
                    "META-INF/version-control-info.textproto"}
ANDROID_GENGHOST_ASSETS = {"assets/genghost.md", "assets/genghost-android.md",
                           "assets/licenses/SDL-LICENSE.txt",
                           "assets/licenses/Android-NDK-NOTICE.txt",
                           "assets/licenses/Android-NDK-NOTICE.toolchain.txt"}
ANDROID_GENGHOST_RESOURCES = {"res/drawable/ic_genghost.xml"}
ELF_MAGIC = b"\x7fELF"
APPIMAGE = "bin/restunts.AppImage"
RELEASE_APPIMAGE_TARGET = "linux-appimage-x64"
RELEASE_ANDROID_TARGET = "android-arm64"
RELEASE_ASSET_TARGETS = {"stage-appimage": RELEASE_APPIMAGE_TARGET, "stage-android-apk": RELEASE_ANDROID_TARGET}
RELEASE_ASSET_NAME_MAX = 255
RELEASE_TAG_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9._/-]*")
RELEASE_ASSET_VERSION_PATTERN = re.compile(r"[A-Za-z0-9_-][A-Za-z0-9._-]*")
APPIMAGE_TARGETS = {
    "linux-appimage-x64": "x64",
    "linux-appimage-x86": "x86",
    "linux-appimage-x86-no-sse2": "x86",
    "linux-appimage-armv7": "armv7",
    "linux-appimage-arm64": "arm64",
    "linux-appimage-riscv64": "riscv64",
}
APPIMAGE_ARCHITECTURE_NAMES = {
    "x64": "x86-64", "x86": "32-bit x86",
    "armv7": "ARMv7 hard-float", "arm64": "AArch64",
    "riscv64": "RISC-V 64-bit (RV64GC, LP64D)",
}
APPIMAGE_BASELINES = {
    "x64": "Ubuntu 10.04 (glibc 2.11)",
    "x86": "Ubuntu 10.04 (glibc 2.11)",
    "armv7": "Raspbian 7 Wheezy (glibc 2.13)",
    "arm64": "Debian 8 Jessie (glibc 2.19)",
    "riscv64": "Debian 13 Trixie (glibc 2.41)",
}
APPIMAGE_MAGIC = b"AI\x02"
APPIMAGE_MAGIC_OFFSET = 8
ELF_CLASS_32 = 1
ELF_CLASS_64 = 2
ELF_DATA_LSB = 1
ELF_CLASS_OFFSET = 4
ELF_DATA_OFFSET = 5
ELF_MACHINE_X86 = 3
ELF_MACHINE_X64 = 62
ELF_MACHINE_ARM = 40
ELF_MACHINE_AARCH64 = 183
ELF_MACHINE_RISCV = 243
ELF_MACHINE_OFFSET = 18
ELF_TYPE_OFFSET = 16
ELF_TYPE_SHARED = 3
ELF_FLAGS_32_OFFSET = 36
ELF_ARM_EABI_MASK = 0xff000000
ELF_ARM_EABI_VERSION_5 = 0x05000000
ELF_ARM_FLOAT_ABI_MASK = 0x00000600
ELF_ARM_FLOAT_ABI_HARD = 0x00000400
ELF_HEADER_SIZES = {ELF_CLASS_32: 52, ELF_CLASS_64: 64}
ELF_ARCHITECTURES = {
    "x86": (ELF_CLASS_32, ELF_MACHINE_X86),
    "x64": (ELF_CLASS_64, ELF_MACHINE_X64),
    "armv7": (ELF_CLASS_32, ELF_MACHINE_ARM),
    "arm64": (ELF_CLASS_64, ELF_MACHINE_AARCH64),
    "riscv64": (ELF_CLASS_64, ELF_MACHINE_RISCV),
}
ELF_FILES = {f"bin/{name}" for name in NATIVE_EXECUTABLES} | {
    "lib/libnuked-opl2.so", "lib/libmt32emu.so"}
MT32EMU_MANIFEST = json.loads((ROOT / "cmake/mt32emu-source-manifest.json").read_text(encoding="utf-8"))
MT32EMU_SOURCE_FILES = tuple(MT32EMU_MANIFEST["files"])
MT32_ROM_SHA1S = frozenset(MT32EMU_MANIFEST["rom_sha1s"])
MT32EMU_BUILD_CONTEXT_FILES = ("CMakeLists.txt", "cmake/mt32emu.cmake", "cmake/mt32emu-install.cmake",
                               "cmake/mt32emu-build-info.txt.in", "cmake/mt32emu-source-manifest.json",
                               "cmake/mt32emu-rebuild.CMakeLists.txt", "cmake/mt32emu-rebuild.md")
ORIGINAL_SUFFIXES = {
    ".res", ".pre", ".3sh", ".vsh", ".pvs", ".rpl", ".trk", ".vce", ".drv", ".fnt",
    ".cod", ".dif", ".hig", ".bin", ".bni", ".pdo", ".pdd",
}
NUKED_FILES = ("opl2.c", "opl2.h", "CMakeLists.txt", "LICENSE", "README.md")
NUKED_TOOLCHAIN_PATTERNS = ("*.cmake", "*.h")
WASM_RELINK_DIRECTORY = "share/restunts/wasm-relink"
WASM_AUDIO_RELINK_FILES = (
    "CMakeLists.txt", "browser_audio.js", "browser_audio_worker.js", "browser_audio_worklet.js",
    "generate-audio-sources.py", "objects/browser_audio_runtime.c.o", "objects/audio_commands.c.o",
    "objects/audio_completions.c.o", "source/browser_audio_runtime.c", "source/audio_commands.c",
    "source/audio_completions.c")
WASM_AUDIO_SERIAL_ARCHIVES = {f"{WASM_RELINK_DIRECTORY}/audio/lib/{name}" for name in
                              ("librestunts_game.a", "librestunts_webm.a", "libSDL3.a")}
CMAKE_FALSE_VALUES = {"", "0", "OFF", "NO", "FALSE", "N", "IGNORE", "NOTFOUND"}
SKYBOX_THEMES = ("desert", "tropical", "alpine", "city", "country")
SKYBOX_IMAGES = ("scen", "sce2", "sce3", "sce4")
OPPONENT_COUNT = 7
MENU_BACKGROUNDS = ("main", "showroom", "opponent")
MUSIC_TRACKS = ("titl", "slct", "over", "vict")
CLASSIC_CUSTOM_CAR_FILES = ("CARMCMU.RES", "CARTERR.RES", "STMCMU.3SH", "STTERR.3SH",
                            "STDAMCMU.VSH", "STDATERR.VSH", "STDBMCMU.VSH", "STDBTERR.VSH")
CUSTOM_HORIZON_FILES = ("Antarctica.png",)
DOS_CUSTOM_HORIZON_FILES = {"antarct.png": "Antarctica.png"}
CUSTOM_HORIZON_DIRECTORIES = {"horizons", "bin/horizons", "assets/horizons",
                              "share/restunts/wasm-relink/data/assets/horizons"}
CUSTOM_TRACK_FILES = ("glacier.cstrk", "keukenhof.cstrk", "ninhbinh.cstrk")
CUSTOM_TRACK_DIRECTORIES = {"bin/tracks", "assets/tracks",
                            f"{WASM_RELINK_DIRECTORY}/data/assets/tracks"}
CUSTOM_CAR_FILES = CLASSIC_CUSTOM_CAR_FILES + ("STMCMU.H3D",)
CUSTOM_CAR_DIRECTORIES = {"cars", "bin/cars", "assets/cars",
                          "share/restunts/wasm-relink/data/assets/cars"}
CUSTOM_CAR_ARCHIVE_DIRECTORIES = CUSTOM_CAR_DIRECTORIES - {"cars"}
SDL_DECODER_LICENSES = ("stb-LICENSE", "libvpx-LICENSE", "libvpx-PATENTS", "nestegg-LICENSE",
                        "puff-LICENSE")
SHA256_PATTERN = re.compile(r"[0-9a-f]{64}")
COMMIT_PATTERN = re.compile(r"[0-9a-f]{40}")
RUN_ATTEMPT_PATTERN = re.compile(r"[1-9][0-9]*")
DOS_RUNTIME_NAME_PATTERN = re.compile(r"[A-Za-z0-9_-]{1,8}(?:\.[A-Za-z0-9_-]{1,3})?")
ZIP_EPOCH = (1980, 1, 1, 0, 0, 0)
FILE_MODE = 0o644
EXECUTABLE_MODE = 0o755


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def archive_name(target):
    return f"restunts-{target}{TARGETS[target]}"


def release_asset_name(tag, suffix, *, strip_version_prefix=False):
    version = tag.rsplit("/", 1)[-1]
    require(RELEASE_TAG_PATTERN.fullmatch(tag) and RELEASE_ASSET_VERSION_PATTERN.fullmatch(version),
            "Tag cannot be used in a release asset filename")
    if strip_version_prefix and version.startswith("v") and version[1:2].isdigit():
        version = version[1:]
    name = f"ChocolateStunts-{version}{suffix}"
    require(len(name + ".sha256") <= RELEASE_ASSET_NAME_MAX, "Tag is too long for a release asset filename")
    return name


def release_appimage_name(tag):
    return release_asset_name(tag, "-x86_64.AppImage", strip_version_prefix=True)


def standalone_release_assets(tag):
    return {
        RELEASE_APPIMAGE_TARGET: (release_appimage_name(tag), APPIMAGE, EXECUTABLE_MODE),
        RELEASE_ANDROID_TARGET: (release_asset_name(tag, "-android-arm64.apk"), ANDROID_APK, FILE_MODE),
    }


def track_editor_path(target):
    return TRACK_EDITOR if target in BROWSER_TARGETS else f"share/restunts/editor/{TRACK_EDITOR}"


def custom_car_source(name):
    path = PurePosixPath(name)
    if str(path.parent) in CUSTOM_CAR_DIRECTORIES and path.name in CUSTOM_CAR_FILES:
        return ROOT / "assets/cars" / path.name
    return None


def custom_car_archive_members(name):
    path = PurePosixPath(name)
    if str(path.parent) in CUSTOM_CAR_ARCHIVE_DIRECTORIES:
        return CAR_ARCHIVE_MEMBERS.get(path.name)
    return None


def build_custom_car_archives():
    return CAR_ARCHIVES["build_archives"](ROOT / "assets/cars")


def validate_custom_car_local_header(name, content, entry):
    offset = entry.header_offset
    require(0 <= offset <= len(content) - CAR_ARCHIVE_LOCAL_HEADER.size,
            f"Truncated custom car archive header: {name}/{entry.filename}")
    (signature, version, flags, method, _time, _date, crc, compressed, expanded,
     name_length, extra_length) = CAR_ARCHIVE_LOCAL_HEADER.unpack_from(content, offset)
    name_offset = offset + CAR_ARCHIVE_LOCAL_HEADER.size
    data_offset = name_offset + name_length + extra_length
    # The generated archives are seekable and have complete local headers.
    # Reject descriptors and extras rather than accepting metadata the native loader rejects.
    require(signature == CAR_ARCHIVE_LOCAL_SIGNATURE and version == entry.extract_version and
            flags == entry.flag_bits and method == entry.compress_type and crc == entry.CRC and
            compressed == entry.compress_size and expanded == entry.file_size and
            extra_length == 0 and data_offset + compressed <= len(content) and
            content[name_offset:name_offset + name_length] == entry.filename.encode("ascii"),
            f"Inconsistent custom car archive header: {name}/{entry.filename}")


def validate_custom_car_archive(name, content, members):
    try:
        with zipfile.ZipFile(io.BytesIO(content)) as archive:
            entries = archive.infolist()
            require(len(entries) == len(members) and
                    {entry.filename for entry in entries} == set(members),
                    f"Custom car archive members differ: {name}")
            for entry in entries:
                require(entry.filename == entry.orig_filename and
                        stat.S_ISREG(entry.external_attr >> 16),
                        f"Unsupported custom car archive member: {name}/{entry.filename}")
                require(entry.compress_type in {zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED} and
                        CAR_ARCHIVE_MIN_VERSIONS[entry.compress_type] <= entry.extract_version <=
                        CAR_ARCHIVE_MAX_VERSION and entry.reserved == 0 and
                        (entry.compress_type != zipfile.ZIP_STORED or
                         not entry.flag_bits & CAR_ARCHIVE_DEFLATE_FLAGS) and
                        entry.flag_bits & ~CAR_ARCHIVE_ALLOWED_FLAGS == 0 and not entry.extra,
                        f"Unsupported custom car archive format: {name}/{entry.filename}")
                validate_custom_car_local_header(name, content, entry)
                source = ROOT / "assets/cars" / entry.filename
                require(source.is_file(), f"Missing custom car source resource: {source}")
                require(entry.file_size == source.stat().st_size and
                        archive.read(entry) == source.read_bytes(),
                        f"Custom car resource differs from source: {name}/{entry.filename}")
    except (zipfile.BadZipFile, RuntimeError, NotImplementedError, EOFError, zlib.error) as error:
        raise ValueError(f"Invalid custom car archive: {name}: {error}") from error


def validate_custom_car_resources(files):
    for name, content in files.items():
        members = custom_car_archive_members(name)
        if members is not None:
            validate_custom_car_archive(name, content, members)
            continue
        source = custom_car_source(name)
        if source is not None:
            require(source.is_file(), f"Missing custom car source resource: {source}")
            require(content == source.read_bytes(),
                    f"Custom car resource differs from source: {name}")


def custom_horizon_source(name):
    path = PurePosixPath(name)
    if str(path.parent) in CUSTOM_HORIZON_DIRECTORIES and path.name in CUSTOM_HORIZON_FILES:
        return ROOT / "assets/horizons" / path.name
    if str(path.parent) == "bin/horizons" and path.name in DOS_CUSTOM_HORIZON_FILES:
        return ROOT / "assets/horizons" / DOS_CUSTOM_HORIZON_FILES[path.name]
    return None


def custom_track_source(name):
    path = PurePosixPath(name)
    if str(path.parent) in CUSTOM_TRACK_DIRECTORIES and path.name in CUSTOM_TRACK_FILES:
        return ROOT / "assets/tracks" / path.name
    return None


def validate_custom_resources(files, source_for_name, resource_type):
    for name, content in files.items():
        source = source_for_name(name)
        if source is not None:
            require(source.is_file(), f"Missing custom {resource_type} source resource: {source}")
            require(content == source.read_bytes(),
                    f"Custom {resource_type} resource differs from source: {name}")


def custom_horizon_files(directory):
    return {f"{directory}/{name}" for name in CUSTOM_HORIZON_FILES}


def custom_track_files(directory):
    return {f"{directory}/{name}" for name in CUSTOM_TRACK_FILES}


def custom_car_files(directory):
    # Classic ports install directly under cars/ or TempleOS PORT/CARS.
    names = CLASSIC_CUSTOM_CAR_FILES if directory in {"cars", "PORT/CARS"} else CAR_ARCHIVE_MEMBERS
    return {f"{directory}/{name}" for name in names}


def checked_path(name):
    path = PurePosixPath(name)
    require(name and path.parts and not path.is_absolute() and ".." not in path.parts and
            ":" not in name and not any(ord(character) < 32 for character in name) and
            "\\" not in name and str(path) == name,
            f"Unsafe or noncanonical package path: {name!r}")
    require(path.suffix.lower() not in ORIGINAL_SUFFIXES or custom_car_source(name) is not None,
            f"Original game content or regression output is forbidden: {name}")
    require(path.suffix.lower() != ".rom", f"Proprietary synthesizer ROM is forbidden: {name}")
    require("stunts" not in (part.lower() for part in path.parts),
            f"Original game directory is forbidden: {name}")
    return path


def reject_synthesizer_rom(name, content):
    # A recognized ROM must not become distributable merely by being renamed.
    require(hashlib.sha1(content).hexdigest() not in MT32_ROM_SHA1S,
            f"Proprietary synthesizer ROM content is forbidden: {name}")


def optional_music_files(target):
    if target in {"dos16", "amiga-m68k", "templeos"} or target in ANDROID_TARGETS:
        return set()
    if target in BROWSER_TARGETS:
        prefix = "share/restunts/wasm-relink/data/assets"
    else:
        prefix = "bin"
    # Match CMake's named optional music. Present source files must survive
    # installation and archiving; an absent replacement keeps original playback.
    return {f"{prefix}/music/{track}.ogg" for track in MUSIC_TRACKS
            if (ROOT / "assets/music" / f"{track}.ogg").is_file()}


def nuked_source_files():
    prefix = "share/restunts/nuked-opl2-lite"
    required = {f"{prefix}/{name}" for name in NUKED_FILES}
    required |= {f"{prefix}/nuked-build-info.txt", f"{prefix}/build-context/CMakeLists.txt",
                 f"{prefix}/build-context/cmake/nuked-build-info.txt.in"}
    # Match the recursive source-context install in CMakeLists.txt, including
    # compatibility headers that are required to use the bundled toolchains.
    required |= {f"{prefix}/build-context/" + path.relative_to(ROOT).as_posix()
                 for pattern in NUKED_TOOLCHAIN_PATTERNS
                 for path in (ROOT / "cmake/toolchains").rglob(pattern) if path.is_file()}
    return required


def mt32emu_source_files():
    prefix = "share/restunts/mt32emu"
    required = {f"{prefix}/{name}" for name in MT32EMU_SOURCE_FILES} | {
        f"{prefix}/rebuild/CMakeLists.txt", f"{prefix}/README-restunts.md",
        f"{prefix}/mt32emu-build-info.txt", f"{prefix}/mt32emu-source-manifest.json"}
    required |= {f"{prefix}/build-context/{name}" for name in MT32EMU_BUILD_CONTEXT_FILES}
    required |= {f"{prefix}/build-context/" + path.relative_to(ROOT).as_posix()
                 for pattern in NUKED_TOOLCHAIN_PATTERNS
                 for path in (ROOT / "cmake/toolchains").rglob(pattern) if path.is_file()}
    return required


def browser_audio_relink_archives(target, files):
    configuration = f"{WASM_RELINK_DIRECTORY}/CMakeLists.txt"
    if configuration not in files:
        return set()
    settings = re.findall(
        r"^[ \t]*set\(RESTUNTS_WASM_THREADS(?:[ \t]+([A-Za-z0-9_.+-]*))?[ \t]*\)[ \t]*$",
        files[configuration].decode("utf-8"), re.MULTILINE | re.IGNORECASE)
    require(len(settings) == 1, "Browser relink kit must record exactly one thread setting")
    value = settings[0].upper()
    if target == "browser-threaded":
        require(value == "ON", "Threaded browser package requires RESTUNTS_WASM_THREADS ON")
    if value in CMAKE_FALSE_VALUES or value.endswith("-NOTFOUND"):
        return set()
    # Pthread game archives cannot serve the independent serial audio realm.
    return WASM_AUDIO_SERIAL_ARCHIVES


def android_minimum_sdk(target):
    key = ANDROID_MINIMUM_KEYS[target]
    settings = ANDROID_TOOLCHAIN_PROPERTIES.read_text(encoding="utf-8")
    match = re.search(r"^" + re.escape(key) + r"=(\d+)\s*$", settings, re.MULTILINE)
    require(match is not None, f"Missing or invalid Android toolchain property: {key}")
    minimum = int(match.group(1))
    require(minimum in ANDROID_VERSIONS, f"Unsupported Android package minimum API: {minimum}")
    return minimum


def android_required_resources(target):
    required = ANDROID_RESOURCES.copy()
    if android_minimum_sdk(target) < ANDROID_ADAPTIVE_ICON_API:
        required.add(ANDROID_FALLBACK_ICON)
    return required


def android_required_assets():
    required = {f"assets/licenses/{name}" for name in ANDROID_LICENSES}
    required.add(ANDROID_TRACKS_README)
    required |= custom_car_files("assets/cars")
    required |= custom_horizon_files("assets/horizons")
    required |= custom_track_files("assets/tracks")
    required |= {f"assets/skyboxes/{theme}-{image}.png"
                 for theme in SKYBOX_THEMES for image in SKYBOX_IMAGES}
    required |= {f"assets/menus/{background}.png" for background in MENU_BACKGROUNDS}
    required |= {f"assets/opponents/game/opp{opponent}.png"
                 for opponent in range(1, OPPONENT_COUNT + 1)}
    required |= {f"assets/music/{track}.ogg" for track in MUSIC_TRACKS
                 if (ROOT / "assets/music" / f"{track}.ogg").is_file()}
    return required


def validate_elf(target, name, content, elf_class, machine):
    require(len(content) >= ELF_HEADER_SIZES[elf_class] and content.startswith(ELF_MAGIC),
            f"Missing or truncated ELF header: {name}")
    require(content[ELF_CLASS_OFFSET] == elf_class and
            content[ELF_DATA_OFFSET] == ELF_DATA_LSB and
            struct.unpack_from("<H", content, ELF_MACHINE_OFFSET)[0] == machine,
            f"Wrong ELF architecture for {target}: {name}")
    if target in BSD_TARGETS and machine == ELF_MACHINE_ARM:
        flags = struct.unpack_from("<I", content, ELF_FLAGS_32_OFFSET)[0]
        require(flags & ELF_ARM_EABI_MASK == ELF_ARM_EABI_VERSION_5 and
                flags & ELF_ARM_FLOAT_ABI_MASK == ELF_ARM_FLOAT_ABI_HARD,
                f"Wrong ARM EABI or hard-float calling convention for {target}: {name}")


def validate_android_pie(target, name, content):
    elf_class, machine = ELF_ARCHITECTURES[target.split("-")[1]]
    validate_elf(target, name, content, elf_class, machine)
    word = "<I" if elf_class == ELF_CLASS_32 else "<Q"
    entry = struct.unpack_from(word, content, 24)[0]
    phoff = struct.unpack_from(word, content, 28 if elf_class == ELF_CLASS_32 else 32)[0]
    phsize, phcount = struct.unpack_from("<HH", content, 42 if elf_class == ELF_CLASS_32 else 54)
    require(struct.unpack_from("<H", content, ELF_TYPE_OFFSET)[0] == ELF_TYPE_SHARED and entry,
            f"Expected an Android ELF PIE executable: {name}")
    require(phsize == (32 if elf_class == ELF_CLASS_32 else 56) and phcount and
            phoff >= ELF_HEADER_SIZES[elf_class] and phoff + phsize * phcount <= len(content),
            f"Missing or truncated ELF program headers: {name}")
    interpreters = []
    for index in range(phcount):
        header = phoff + phsize * index
        kind = struct.unpack_from("<I", content, header)[0]
        offset = struct.unpack_from(word, content, header + (4 if elf_class == ELF_CLASS_32 else 8))[0]
        size = struct.unpack_from(word, content, header + (16 if elf_class == ELF_CLASS_32 else 32))[0]
        require(offset + size <= len(content), f"Truncated ELF program segment: {name}")
        if kind == 3:  # PT_INTERP identifies a dynamically linked executable.
            interpreters.append(content[offset:offset + size])
    interpreter = b"/system/bin/linker\0" if elf_class == ELF_CLASS_32 else b"/system/bin/linker64\0"
    require(interpreters == [interpreter], f"Wrong or missing Android ELF PIE interpreter: {name}")


def validate_android_apk(target, content):
    abi = ANDROID_TARGETS[target]
    native = {f"lib/{abi}/{name}" for name in ANDROID_LIBRARIES}
    required = {"AndroidManifest.xml", "classes.dex", "resources.arsc"} | native
    required |= android_required_resources(target)
    required |= android_required_assets()
    allowed_assets = android_required_assets() | ANDROID_ASSET_METADATA
    allowed_assets |= {f"assets/skyboxes/{theme}.png" for theme in SKYBOX_THEMES}
    files = {}
    names = set()
    with zipfile.ZipFile(io.BytesIO(content)) as apk:
        for entry in apk.infolist():
            name = entry.filename
            checked_path(name[:-1] if entry.is_dir() else name)
            require(name not in names, f"Duplicate APK member: {name}")
            names.add(name)
            mode = entry.external_attr >> 16
            require(not stat.S_IFMT(mode) or stat.S_ISREG(mode) or
                    (entry.is_dir() and stat.S_ISDIR(mode)), f"Unsupported APK member: {name}")
            require(not entry.flag_bits & 1, f"Encrypted APK member: {name}")
            if entry.is_dir():
                continue
            if name.startswith("lib/"):
                require(name in native, f"Unexpected Android ABI or native library for {target}: {name}")
            elif name.startswith("assets/"):
                require(name in allowed_assets, f"Unexpected APK asset: {name}")
            else:
                require(name in ANDROID_METADATA or name in ANDROID_RESOURCES or
                        name == ANDROID_FALLBACK_ICON or
                        ANDROID_DEX_PATTERN.fullmatch(name) or
                        ANDROID_SIGNATURE_PATTERN.fullmatch(name), f"Unexpected APK member: {name}")
            files[name] = apk.read(entry)
            require(files[name], f"Empty APK member: {name}")
            reject_synthesizer_rom(name, files[name])
    missing = required - files.keys()
    require(not missing, f"{target}: missing APK members: {', '.join(sorted(missing))}")
    require(files[ANDROID_TRACKS_README] == (ROOT / ANDROID_TRACKS_README).read_bytes(),
            "Android tracks README differs from source")
    validate_custom_car_resources(files)
    validate_custom_resources(files, custom_horizon_source, "horizon")
    validate_custom_resources(files, custom_track_source, "track")
    elf_class, machine = ELF_ARCHITECTURES[target.split("-")[1]]
    for name in native:
        validate_elf(target, name, files[name], elf_class, machine)
        require(struct.unpack_from("<H", files[name], ELF_TYPE_OFFSET)[0] == ELF_TYPE_SHARED,
                f"Expected an Android ELF shared library: {name}")


def validate_android_genghost_apk(target, content):
    abi = ANDROID_TARGETS[target]
    native = f"lib/{abi}/libgenghost_exec.so"
    required = {"AndroidManifest.xml", "classes.dex", "resources.arsc", native}
    allowed_assets = ANDROID_GENGHOST_ASSETS | custom_car_files("assets/cars")
    required |= allowed_assets | ANDROID_GENGHOST_RESOURCES
    files = {}
    names = set()
    with zipfile.ZipFile(io.BytesIO(content)) as apk:
        for entry in apk.infolist():
            name = entry.filename
            checked_path(name[:-1] if entry.is_dir() else name)
            require(name not in names, f"Duplicate APK member: {name}")
            names.add(name)
            mode = entry.external_attr >> 16
            require(not stat.S_IFMT(mode) or stat.S_ISREG(mode) or
                    (entry.is_dir() and stat.S_ISDIR(mode)), f"Unsupported APK member: {name}")
            require(not entry.flag_bits & 1, f"Encrypted APK member: {name}")
            if entry.is_dir():
                continue
            if name.startswith("lib/"):
                require(name == native, f"Unexpected Android ABI or native library for {target}: {name}")
            elif name.startswith("assets/"):
                require(name in allowed_assets, f"Unexpected APK asset: {name}")
            else:
                require(name in ANDROID_METADATA or name in ANDROID_GENGHOST_RESOURCES or
                        ANDROID_DEX_PATTERN.fullmatch(name) or
                        ANDROID_SIGNATURE_PATTERN.fullmatch(name), f"Unexpected APK member: {name}")
            files[name] = apk.read(entry)
            require(files[name], f"Empty APK member: {name}")
            reject_synthesizer_rom(name, files[name])
    missing = required - files.keys()
    require(not missing, f"{target}: missing generator APK members: {', '.join(sorted(missing))}")
    validate_custom_car_resources(files)
    validate_android_pie(target, native, files[native])


def required_files(target):
    required = GENERATED_PACKAGE_FILES | optional_music_files(target)
    if target in SDL3_TARGETS:
        required.add(track_editor_path(target))
        document_directory = "" if target in BROWSER_TARGETS else "share/docs/restunts/"
        required |= {f"{document_directory}{name}" for name in TRACK_EDITOR_DOCUMENTS}
    if target == "templeos":
        return required | TEMPLEOS_PACKAGE_FILES
    if target == "amiga-m68k":
        return required | AMIGA_PACKAGE_FILES | custom_car_files("cars") | {"tracks/README.TXT"}
    if target != "dos16":
        required.add("THIRD-PARTY-NOTICES.txt")
        required |= {f"share/licenses/restunts/{name}" for name in SDL_DECODER_LICENSES}
    if target in SDL3_TARGETS and target != "dos32":
        required |= mt32emu_source_files() | {
            "share/licenses/restunts/MT32EMU-COPYING.LESSER.txt", "share/licenses/restunts/MT32EMU-COPYING.txt"}
        required.add("mt32.md" if target in BROWSER_TARGETS else "share/docs/restunts/mt32.md")
        required |= {"share/licenses/restunts/MAME-PSG-LICENSE",
                     "share/restunts/mame-psg/mame_psg.c", "share/restunts/mame-psg/mame_psg.h",
                     "share/restunts/mame-psg/README.md"}
    if target in ANDROID_TARGETS:
        required |= {ANDROID_APK, ANDROID_GENGHOST_APK, "share/docs/restunts/android.md",
                     "share/docs/restunts/genghost.md", "share/docs/restunts/genghost-android.md",
                     "share/licenses/restunts/SDL-LICENSE.txt",
                     "share/licenses/restunts/Nuked-OPL2-LICENSE"}
        return required | nuked_source_files() | custom_horizon_files("horizons")
    if target in BROWSER_TARGETS:
        required |= {"restunts.html", "wasm.md", "THIRD-PARTY-NOTICES.txt",
                     "share/licenses/restunts/SDL-LICENSE.txt",
                     "share/licenses/restunts/Nuked-OPL2-LICENSE"}
        relink = WASM_RELINK_DIRECTORY
        required |= {f"{relink}/{name}" for name in (
            "CMakeLists.txt", "wasm-link.cmake", "wasm-relink.md", "shell.html",
            "controller-bindings.js", "control-layout.js",
            "nuked-build-info.txt", "lib/librestunts_game.a", "lib/librestunts_webm.a",
            "lib/libSDL3.a", "objects/main.c.o")}
        required |= {f"{relink}/nuked-opl2-lite/{name}" for name in NUKED_FILES}
        required |= {f"{relink}/audio/{name}" for name in WASM_AUDIO_RELINK_FILES}
        required |= {f"{relink}/data/assets/skyboxes/{theme}-{image}.png"
                     for theme in SKYBOX_THEMES for image in SKYBOX_IMAGES}
        required |= {f"{relink}/data/assets/menus/{background}.png"
                     for background in MENU_BACKGROUNDS}
        required |= {f"{relink}/data/assets/opponents/game/opp{opponent}.png"
                     for opponent in range(1, OPPONENT_COUNT + 1)}
        if target == "browser-threaded":
            required |= {"Play-In-Browser.bat", "serve-browser-game.py"} | BROWSER_PYTHON_FILES.keys()
            required |= BROWSER_UNIX_LAUNCHERS | WASM_AUDIO_SERIAL_ARCHIVES
        return (required | custom_car_files(f"{relink}/data/assets/cars") |
                custom_horizon_files(f"{relink}/data/assets/horizons") | custom_horizon_files("horizons") |
                custom_track_files(f"{relink}/data/assets/tracks"))
    if target == "dos16":
        names = DOS_EXECUTABLES
    elif target == "dos32":
        names = DOS32_EXECUTABLES
    else:
        names = NATIVE_EXECUTABLES
    extension = ".exe" if target.startswith(("dos", "windows")) else ""
    prefix = "" if target == "dos16" else "bin/"
    required |= {f"{prefix}{name}{extension}" for name in names}
    if target == "dos16":
        return required | custom_car_files("cars") | {"tracks/README.TXT"}
    required |= custom_car_files("bin/cars") | {"bin/tracks/README.TXT"}
    required |= custom_track_files("bin/tracks")
    required |= ({f"bin/horizons/{name}" for name in DOS_CUSTOM_HORIZON_FILES}
                 if target == "dos32" else custom_horizon_files("bin/horizons"))
    required |= {"share/docs/restunts/sdl3.md", "share/licenses/restunts/SDL-LICENSE.txt"}
    if target in HAIKU_TARGETS:
        required.add("share/docs/restunts/haiku.md")
    required |= {f"bin/menus/{background}.png" for background in MENU_BACKGROUNDS}
    required |= {f"bin/skyboxes/sky{theme}-{image}.png"
                 for theme in range(len(SKYBOX_THEMES)) for image in range(len(SKYBOX_IMAGES))}
    opponent_directory = "opponent" if target == "dos32" else "opponents"
    required |= {f"bin/{opponent_directory}/game/opp{opponent}.png"
                 for opponent in range(1, OPPONENT_COUNT + 1)}
    if target == "dos32":
        return required | {"bin/CWSDPMI.EXE", "share/licenses/restunts/CWSDPMI.DOC"}
    required |= {"share/docs/restunts/genghost.md", "share/docs/restunts/genghost-state-planner.md"}
    required |= {"share/docs/restunts/launcher.md", "share/licenses/restunts/wxWidgets-LICENSE",
                 "share/licenses/restunts/wxWidgets-LGPL.txt"}
    if target.startswith("linux") or target in BSD_TARGETS:
        required |= {"share/applications/restunts.desktop", "share/applications/genghost.desktop",
                     "share/icons/hicolor/scalable/apps/restunts.svg"}
    if target.startswith("windows-x86"):
        required |= {f"share/restunts/{name}-audit.json" for name in WINDOWS_AUDITED_EXECUTABLES}
    required |= {"THIRD-PARTY-NOTICES.txt", "share/licenses/restunts/Nuked-OPL2-LICENSE"}
    required |= nuked_source_files()
    if target.startswith("windows"):
        required |= {"bin/nuked-opl2.dll", "bin/mt32emu.dll"}
        if target in WINDOWS_GCC_TARGETS:
            required |= {f"share/licenses/gcc-runtime/{name}" for name in GCC_RUNTIME_NOTICES}
        else:
            required |= {f"share/licenses/llvm-runtime/{name}" for name in LLVM_RUNTIME_NOTICES}
    elif target == "macos-universal":
        required |= {"lib/libnuked-opl2.dylib", "lib/libmt32emu.dylib", "run-restunts.sh", MACOS_LAUNCHER,
                     "Restunts.app/Contents/Info.plist", MACOS_GENGHOST_GUI,
                     "Genghost.app/Contents/Info.plist"}
    else:
        required |= {"lib/libnuked-opl2.so", "lib/libmt32emu.so"}
    if target in APPIMAGE_TARGETS:
        required.add(APPIMAGE)
    return required


def validate_windows_gui_audits(target, files):
    if not target.startswith("windows-x86"):
        return
    for name in WINDOWS_AUDITED_EXECUTABLES:
        try:
            audit = json.loads(files[f"share/restunts/{name}-audit.json"])
        except (ValueError, UnicodeError) as error:
            raise ValueError(f"Invalid Windows {name} audit: {error}") from error
        require(isinstance(audit, dict), f"Windows {name} audit must be a JSON object")
        require(audit.get("passed") is True and audit.get("problems") == [],
                f"Windows {name} compatibility audit did not pass")
        require(audit.get("sha256") == sha256(files[f"bin/{name}.exe"]),
                f"Windows {name} differs from its compatibility audit")
        require(audit.get("forbid_simd") is target.endswith("-no-sse2"),
                f"Windows {name} audit used the wrong instruction policy")


def validate_contents(target, files, modes):
    required = required_files(target)
    if target in BROWSER_TARGETS:
        required |= browser_audio_relink_archives(target, files)
    missing = required - files.keys()
    require(not missing, f"{target}: missing packaged files: {', '.join(sorted(missing))}")
    require(files[RECOMPLAUNCHER] == (ROOT / RECOMPLAUNCHER).read_bytes(),
            f"{target}: {RECOMPLAUNCHER} differs from source")
    for name, content in files.items():
        path = checked_path(name)
        require(content, f"Empty package file: {name}")
        reject_synthesizer_rom(name, content)
        # Bundled extended tracks use DOS long filename support.
        if target == "dos32" and name.startswith("bin/") and custom_track_source(name) is None:
            require(all(DOS_RUNTIME_NAME_PATTERN.fullmatch(part) for part in path.parts),
                    f"DOS runtime path must use 8.3 names: {name}")
        require(name in required, f"Unexpected package file: {name}")
        if target.startswith("dos"):
            require("nuked" not in name.lower() and "mt32emu" not in name.lower(),
                    f"DOS package must omit emulation libraries: {name}")
    validate_custom_car_resources(files)
    validate_custom_resources(files, custom_horizon_source, "horizon")
    validate_custom_resources(files, custom_track_source, "track")
    validate_windows_gui_audits(target, files)
    if target == "templeos":
        validate_templeos_package({name: content for name, content in files.items()
                                  if name not in GENERATED_PACKAGE_FILES})
    if target == "amiga-m68k":
        require(files["README.md"] == (ROOT / "docs/amiga.md").read_bytes(),
                "Amiga package guide differs from source")
    if target in BROWSER_TARGETS:
        require(any(name.startswith("share/restunts/wasm-relink/objects/") for name in files),
                "Browser package is missing application entry objects for relinking")
    if target == "browser-threaded":
        for name, digest in BROWSER_PYTHON_FILES.items():
            require(sha256(files[name]) == digest, f"Embedded Python file differs from upstream: {name}")
        for name in BROWSER_UNIX_LAUNCHERS:
            require(modes.get(name, 0) & stat.S_IXUSR, f"Missing executable permission: {name}")
    if TARGETS[target] == ".tar.gz" or target == "macos-universal":
        executables = ({AMIGA_EXECUTABLE} if target == "amiga-m68k" else
                       {f"bin/{name}" for name in NATIVE_EXECUTABLES})
        if target == "macos-universal":
            executables |= {"run-restunts.sh", MACOS_LAUNCHER, MACOS_GENGHOST_GUI}
        if target in APPIMAGE_TARGETS:
            executables.add(APPIMAGE)
        for name in executables:
            require(modes[name] & stat.S_IXUSR, f"Missing executable permission: {name}")
    if target in ELF_TARGETS:
        elf_class, machine = ELF_ARCHITECTURES[target.split("-")[1]]
        for name in ELF_FILES:
            validate_elf(target, name, files[name], elf_class, machine)
    if target in ANDROID_TARGETS:
        validate_android_apk(target, files[ANDROID_APK])
        validate_android_genghost_apk(target, files[ANDROID_GENGHOST_APK])
    if target in APPIMAGE_TARGETS:
        elf_class, machine = ELF_ARCHITECTURES[APPIMAGE_TARGETS[target]]
        for name in ELF_FILES:
            validate_elf(target, name, files[name], elf_class, machine)
        content = files[APPIMAGE]
        validate_elf(target, APPIMAGE, content, elf_class, machine)
        require(content[APPIMAGE_MAGIC_OFFSET:APPIMAGE_MAGIC_OFFSET + len(APPIMAGE_MAGIC)] ==
                APPIMAGE_MAGIC, f"Expected a Type-2 AppImage: {APPIMAGE}")


def readme(target, commit):
    lines = [f"Restunts package: {target}", f"Source commit: {commit}", "",
             "Supply your own original Broderbund Stunts 1.1 game data (12 Feb. 1991).",
             "Original game content is not included. Keep this package's files together.", ""]
    if target == "templeos":
        lines += ["Install the HolyC port on stock TempleOS 5.03 using RESTUNTS.ISO.",
                  "See README.MD for installation, game-data import and launch instructions.",
                  "The RedSea data CD contains the port sources and bundled custom cars.",
                  "Use DATA_CD_TOOL/MAKE_DATA_CD.PY to create a separate private game-data CD."]
        return ("\r\n".join(lines) + "\r\n").encode("utf-8")
    if target == "amiga-m68k":
        lines += ["Requires an Amiga 500+ compatible system with a Motorola 68000 CPU or newer.",
                  "See README.md for hardware requirements, game-data setup and controls.",
                  "Run restunts from the game directory; keep the cars and tracks folders beside it.",
                  "Place custom tracks in tracks; loose tracks take priority on name conflicts.",
                  "restunts.map is the linker map for this executable."]
        return ("\r\n".join(lines) + "\r\n").encode("utf-8")
    if target in SDL3_TARGETS:
        lines += [f"Open {track_editor_path(target)} in a modern browser to edit tracks offline.",
                  "The track editor is self-contained; no server or extra editor files are needed.",
                  "Bundled cars use TERR.zip and MCMU.zip in the cars asset folder.",
                  "These car ZIPs load directly; do not extract them. MCMU includes its HyperVision model.",
                  "Glacier, Keukenhof, and Ninh Binh are available in the track selector."]
        if target != "dos32":
            guide = "mt32.md" if target in BROWSER_TARGETS else "share/docs/restunts/mt32.md"
            lines += ["Video mode offers VGA (the default), EGA, CGA, and Tandy for classic graphics.",
                      "Use --videomode:tandy for Tandy video; HyperVision keeps VGA graphics.",
                      "Sound settings offers No sound, PC Speaker, Tandy, Ad Lib, and MT-32.",
                      "OGG music replacement is separate. Tandy uses original TD instruments without ROMs.",
                      "MT-32 requires your own compatible Roland control/PCM ROMs; none are included.",
                      f"See {guide} for ROM-folder detection, model selection and command-line options."]
    if target in ANDROID_TARGETS:
        minimum = android_minimum_sdk(target)
        version = ANDROID_VERSIONS[minimum]
        lines += [f"Requires Android {version} (API {minimum}) or newer. The game runs in landscape.",
                  f"Both APKs contain only {ANDROID_TARGETS[target]} native code.",
                  "Install bin/restunts.apk, then use Choose game folder or Import Stunts ZIP.",
                  "Install bin/genghost.apk to generate ghosts on the same Android device.",
                  "See share/docs/restunts/genghost-android.md for generator setup and exports,",
                  "and share/docs/restunts/genghost.md for search options and driving rules.",
                  "Original resources and custom game files use one selected public folder.",
                  "ZIP import extracts into the exact destination folder you select.",
                  "The app manages its private working cache and copies completed game writes",
                  "back to your selected folder, including tracks, replays and screenshots.",
                  "Custom cars are inside both APKs; enhanced artwork/music are inside the game APK.",
                  "The game APK includes the bundled tracks under assets/tracks.",
                  "Antarctica is included in the game APK and as horizons/Antarctica.png.",
                  "Both APKs include dependency notices.",
                  "Release workflow APKs use the project's persistent release signing key.",
                  "PR/local debug APKs use debug keys, which may differ between builds.",
                  "Android updates require the same signing key. A different key may require",
                  "uninstalling the old app. Folders selected through the system picker survive.",
                  "The app-owned TV fallback media folder, including game files, saves and source",
                  "ZIPs, is deleted on uninstall. Back up those files outside it beforehand.",
                  "Uninstalling removes private preferences, cache and unexported pending writes.",
                  "See share/docs/restunts/android.md for import, controls and rebuild/signing",
                  "details. Audio library sources and rebuild instructions are in",
                  "share/restunts/nuked-opl2-lite and share/restunts/mt32emu."]
        if target == "android-armv7":
            lines += [f"Suitable for Samsung Galaxy S5 SM-G900F running Android {version} or newer."]
        else:
            lines += ["Requires a 64-bit ARM Android operating system."]
    elif target in BROWSER_TARGETS:
        if target == "browser-threaded":
            lines += ["Extract the whole ZIP before starting the game.",
                      "On Windows 11, run Play-In-Browser.bat.",
                      "It tries Google Chrome, Chromium, Microsoft Edge, then the default browser.",
                      "The package includes signed x64 Python. On Windows Arm64 it uses x64 emulation.",
                      "See python/LICENSE.txt for Python's redistribution terms.",
                      "On Linux, run ./Play-In-Browser.sh from a terminal in the extracted folder.",
                      "On macOS, open Play-In-Browser.command in Finder.",
                      "Linux and macOS use system Python 3.7 or later and open the default browser.",
                      "The launcher serves restunts.html on loopback with cross-origin isolation.",
                      "Keep the launcher window open while playing. Press Ctrl+C to stop."]
        else:
            lines += ["Open restunts.html in your browser. The HTML runs offline by itself."]
        lines += ["Choose your game-data folder on the game page.",
                  "Custom cars are embedded under /assets/cars and loaded automatically.",
                  "Bundled tracks are embedded under /assets/tracks and loaded automatically.",
                  "Antarctica is embedded and supplied separately as horizons/Antarctica.png.",
                  "Keep the licenses, Nuked and Munt sources, and relink kit with redistributed packages.",
                  "See wasm.md for instructions."]
    elif target == "dos16":
        lines += ["Copy the executables, cars and tracks folders into your original game's directory.",
                  "Place custom tracks in tracks; loose tracks take priority on name conflicts.",
                  "Run restunts.exe in DOS or DOSBox with core=dynamic and cycles=max.",
                  "The other executables are original/rebuilt game and regression tools."]
    else:
        executable = "restunts.exe" if target.startswith(("windows", "dos")) else "restunts"
        lines += [f"Run bin/{executable} --data-dir PATH_TO_YOUR_STUNTS_FOLDER.",
                  "Enhanced skyboxes, opponent portraits, and menu backgrounds are included",
                  "beside the game. Custom cars in bin/cars are loaded automatically.",
                  "The bundled Antarctica horizon in bin/horizons is available automatically.",
                  "Place custom tracks in bin/tracks; loose tracks take priority on name conflicts.",
                  "See share/docs/restunts/sdl3.md for controls and platform details."]
        if target != "dos32":
            launcher = "restunts-launcher.exe" if target.startswith("windows") else "restunts-launcher"
            lines += [f"Open bin/{launcher} to choose the game folder and startup options.",
                      "The original game folder must be writable; preferences are per user.",
                      "See share/docs/restunts/launcher.md for desktop dependencies and direct CLI use."]
            generator = "genghost.exe" if target.startswith("windows") else "genghost"
            generator_gui = "genghost-gui.exe" if target.startswith("windows") else "genghost-gui"
            lines += [f"Open bin/{generator_gui} to generate ghosts with the desktop interface.",
                      f"Generate ghosts offline with bin/{generator} TRACK.TRK CAR_CODE",
                      "--data-dir PATH_TO_YOUR_STUNTS_FOLDER. Track input can also be an .RPL file.",
                      "See share/docs/restunts/genghost.md for search options and physics settings."]
    if target == "macos-universal":
        lines += ["macOS 11.0 or newer; Intel and Apple Silicon are in the same binary.",
                  "Open Restunts.app or Genghost.app while keeping the complete package beside it.",
                  "With no arguments, bash run-restunts.sh also opens the startup window.",
                  "For direct CLI use: bash run-restunts.sh --data-dir PATH_TO_YOUR_STUNTS_FOLDER"]
    if target in APPIMAGE_TARGETS:
        architecture = APPIMAGE_TARGETS[target]
        lines += [f"Linux {APPIMAGE_ARCHITECTURE_NAMES[architecture]}; targets "
                  f"{APPIMAGE_BASELINES[architecture]} or newer.",
                  "Built using a verified distribution sysroot; the host's glibc is not bundled.",
                  "Start the AppImage with:",
                  "bin/restunts.AppImage (no arguments opens the startup window)",
                  "For direct CLI use: bin/restunts.AppImage --data-dir PATH_TO_YOUR_STUNTS_FOLDER",
                  "The AppImage embeds the complete runtime and dependency notices.",
                  "If FUSE is unavailable, run it with --appimage-extract, then use",
                  "squashfs-root/AppRun --data-dir PATH_TO_YOUR_STUNTS_FOLDER.",
                  "The unpacked runtime, tools, licenses and both audio-library rebuild kits are retained",
                  "in this archive; redistribute the complete archive."]
        if target.endswith("-no-sse2"):
            lines += ["The game and bundled dependencies are built without SSE2 instructions."]
        elif APPIMAGE_TARGETS[target] == "x86":
            lines += ["This 32-bit AppImage requires a processor with SSE2."]
        elif architecture == "armv7":
            lines += ["Requires an ARMv7 CPU, such as Raspberry Pi 2 or newer;",
                      "Pi 1 and the original Pi Zero use ARMv6."]
        elif architecture == "arm64":
            lines += ["Requires a 64-bit ARM operating system; Wheezy had no ARM64 release.",
                      "Raspberry Pi OS 64-bit starts with the Buster beta (2020),",
                      "or Bullseye for its first stable 64-bit release (2022)."]
        elif architecture == "riscv64":
            lines += ["Requires RV64GC with the LP64D ABI; RISC-V vector extensions are not required."]
    if target == "linux-riscv64":
        lines += ["Requires Debian 13 Trixie (glibc 2.41) or newer, RV64GC and the LP64D ABI.",
                  "RISC-V vector extensions are not required."]
    if target.startswith("windows-x86"):
        lines += ["Requires Windows XP SP2 or newer (the pinned SDL system API minimum)."]
    if target in ELF_TARGETS:
        lines += [f"Built for {ELF_TARGETS[target]}."]
    if target in BSD_TARGETS:
        system = BSD_TARGETS[target].split()[0]
        lines += [f"Runtime baseline: {system} {BSD_BASELINES[target]}.",
                  "Packages for different BSD operating systems are not interchangeable."]
    if target in HAIKU_TARGETS:
        lines += ["See share/docs/restunts/haiku.md for Haiku setup and VM testing."]
    if target == "dos32":
        lines += ["Antarctica uses the DOS-compatible file bin/horizons/antarct.png.",
                  "Tracks and the editor retain its canonical name Antarctica.png.",
                  "The bundled .cstrk tracks require long filename support. For DOSBox-X,",
                  "enable lfn=true and use DOS version 7.1 or newer.",
                  "You can instead copy the entire contents of bin (including artwork folders)",
                  "into your original game's directory, then run restunts.exe there.",
                  "", "CWSDPMI release 7 is included unmodified in bin/CWSDPMI.EXE.",
                  "You have the right to receive its source code and binary updates:",
                  "https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7s.zip",
                  "https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7b.zip",
                  "Its redistribution terms are in share/licenses/restunts/CWSDPMI.DOC."]
    return ("\r\n".join(lines) + "\r\n").encode("utf-8")


def create_package(args):
    require(COMMIT_PATTERN.fullmatch(args.commit), "Source commit must be a full Git SHA-1")
    head = subprocess.check_output(["git", "-c", f"safe.directory={ROOT}", "rev-parse", "HEAD"],
                                   cwd=ROOT, text=True).strip()
    require(head == args.commit, "Package source commit differs from the checked-out commit")
    files = {}
    modes = {}
    for source in sorted(args.runtime.rglob("*")):
        require(not source.is_symlink(), f"Package symlinks are not supported: {source}")
        if source.is_dir():
            continue
        require(source.is_file(), f"Unsupported package entry: {source}")
        name = source.relative_to(args.runtime).as_posix()
        require(name not in GENERATED_PACKAGE_FILES | {MANIFEST},
                f"Generated package file already exists: {name}")
        files[name] = source.read_bytes()
        modes[name] = EXECUTABLE_MODE if source.stat().st_mode & stat.S_IXUSR else FILE_MODE
    files[README] = readme(args.target, args.commit)
    files[RECOMPLAUNCHER] = (ROOT / RECOMPLAUNCHER).read_bytes()
    modes.update(dict.fromkeys(GENERATED_PACKAGE_FILES, FILE_MODE))
    validate_contents(args.target, files, modes)
    manifest = {
        "version": MANIFEST_VERSION,
        "target": args.target,
        "source_commit": args.commit,
        "source_ref": os.environ.get("GITHUB_REF", ""),
        "github_run_id": os.environ.get("GITHUB_RUN_ID", ""),
        "github_run_attempt": os.environ.get("GITHUB_RUN_ATTEMPT", ""),
        "files": [{"path": name, "sha256": sha256(data), "size": len(data), "mode": modes[name]}
                  for name, data in sorted(files.items())],
    }
    files[MANIFEST] = (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode()
    modes[MANIFEST] = FILE_MODE
    args.directory.mkdir(parents=True, exist_ok=True)
    archive = args.directory / archive_name(args.target)
    require(not archive.exists(), f"Refusing to overwrite release archive: {archive}")
    if TARGETS[args.target] == ".zip":
        with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as output:
            for name, data in sorted(files.items()):
                info = zipfile.ZipInfo(name, ZIP_EPOCH)
                info.create_system = 3
                info.external_attr = (stat.S_IFREG | modes[name]) << 16
                info.compress_type = zipfile.ZIP_DEFLATED
                output.writestr(info, data)
    else:
        with archive.open("wb") as raw, gzip.GzipFile(filename="", fileobj=raw, mode="wb", mtime=0) as compressed:
            with tarfile.open(fileobj=compressed, mode="w") as output:
                for name, data in sorted(files.items()):
                    info = tarfile.TarInfo(name)
                    info.size = len(data)
                    info.mode = modes[name]
                    output.addfile(info, io.BytesIO(data))
    checksum = f"{sha256(archive.read_bytes())}  {archive.name}\n"
    archive.with_name(archive.name + ".sha256").write_text(checksum, encoding="ascii")
    verify_package(archive, args.target, args.commit)
    print(f"Created and verified {archive}")


def templeos_disc_sources():
    return TEMPLEOS["disc_sources"]()


def validate_templeos_package(files):
    TEMPLEOS["validate_package"](files)


def create_imported_package(args, target, files, modes):
    expected = required_files(target) - GENERATED_PACKAGE_FILES
    require(files.keys() == expected, f"{target}: imported distribution file set differs")
    with tempfile.TemporaryDirectory(prefix=f"restunts-{target}-release-") as temporary:
        runtime = Path(temporary)
        for name, content in files.items():
            destination = runtime / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(content)
            destination.chmod(modes[name])
        create_package(argparse.Namespace(target=target, runtime=runtime,
                                          directory=args.directory, commit=args.commit))


def import_templeos(args):
    files = {}
    modes = {}
    prefix = TEMPLEOS_PREFIX + "/"
    with zipfile.ZipFile(args.archive) as source:
        for entry in source.infolist():
            require(entry.filename.startswith(prefix),
                    f"Unexpected TempleOS ZIP prefix: {entry.filename}")
            name = entry.filename[len(prefix):]
            checked_path(name)
            require(name in TEMPLEOS_PACKAGE_FILES, f"Unexpected TempleOS ZIP member: {name}")
            require(name not in files, f"Duplicate TempleOS ZIP member: {name}")
            require(stat.S_ISREG(entry.external_attr >> 16),
                    f"Unsupported TempleOS ZIP member: {name}")
            files[name] = source.read(entry)
            modes[name] = FILE_MODE
    create_imported_package(args, "templeos", files, modes)


def import_amiga(args):
    files = {}
    modes = {}
    directories = set()
    expected = required_files("amiga-m68k") - GENERATED_PACKAGE_FILES
    allowed_directories = {".", "cars", "tracks"}
    with tarfile.open(args.archive, "r:gz") as source:
        for entry in source:
            # The validation job's tar uses a conventional leading ./ and
            # explicit directory records. Keep every other path check strict.
            name = entry.name[2:] if entry.name.startswith("./") else entry.name
            if entry.isdir():
                require(name in allowed_directories and name not in directories,
                        f"Unexpected or duplicate Amiga directory: {entry.name}")
                directories.add(name)
                continue
            checked_path(name)
            require(entry.isfile(), f"Unsupported Amiga archive member: {entry.name}")
            require(name in expected, f"Unexpected Amiga archive member: {name}")
            require(name not in files, f"Duplicate Amiga archive member: {name}")
            files[name] = source.extractfile(entry).read()
            modes[name] = EXECUTABLE_MODE if entry.mode & stat.S_IXUSR else FILE_MODE
    create_imported_package(args, "amiga-m68k", files, modes)


def archive_contents(archive):
    files = {}
    modes = {}

    def add(name, data, mode):
        checked_path(name)
        require(name not in files, f"Duplicate archive entry: {name}")
        files[name] = data
        modes[name] = stat.S_IMODE(mode)

    if archive.name.endswith(".zip"):
        with zipfile.ZipFile(archive) as source:
            for entry in source.infolist():
                mode = entry.external_attr >> 16
                require(stat.S_ISREG(mode), f"Unsupported ZIP member: {entry.filename}")
                add(entry.filename, source.read(entry), mode)
    else:
        with tarfile.open(archive, "r:gz") as source:
            for entry in source:
                require(entry.isfile(), f"Unsupported tar member: {entry.name}")
                add(entry.name, source.extractfile(entry).read(), entry.mode)
    return files, modes


def verify_checksum(path):
    checksum = path.with_name(path.name + ".sha256")
    require(path.is_file() and not path.is_symlink(), f"Missing regular file: {path}")
    require(checksum.is_file() and not checksum.is_symlink(), f"Missing regular checksum: {checksum}")
    digest = sha256(path.read_bytes())
    require(checksum.read_text(encoding="ascii") == f"{digest}  {path.name}\n",
            f"SHA256 mismatch or malformed checksum: {path.name}")
    return digest


def verify_package(archive, target, commit, run_id=None, run_attempt=None, *, member=None):
    """Verify an archive and return the requested member if supplied."""
    verify_checksum(archive)
    files, modes = archive_contents(archive)
    require(MANIFEST in files, f"Missing {MANIFEST} in {archive.name}")
    manifest = json.loads(files.pop(MANIFEST))
    require(manifest.get("version") == MANIFEST_VERSION, "Unsupported package manifest version")
    require(manifest.get("target") == target, f"Wrong target in {archive.name}")
    source_commit = manifest.get("source_commit")
    require(isinstance(source_commit, str) and COMMIT_PATTERN.fullmatch(source_commit)
            and (commit is None or source_commit == commit), f"Wrong source commit in {archive.name}")
    if run_id is not None:
        require(run_id and manifest.get("github_run_id") == run_id,
                f"Wrong workflow run in {archive.name}")
    if run_attempt is not None:
        require(isinstance(run_attempt, str) and RUN_ATTEMPT_PATTERN.fullmatch(run_attempt),
                "Run attempt must be a positive decimal integer")
        producer_attempt = manifest.get("github_run_attempt")
        require(isinstance(producer_attempt, str) and RUN_ATTEMPT_PATTERN.fullmatch(producer_attempt),
                f"Invalid producer run attempt in {archive.name}")
        # Reused artifacts from earlier attempts must belong to this run.
        if run_id is not None:
            require(int(producer_attempt) <= int(run_attempt), f"Wrong run attempt in {archive.name}")
        else:
            require(producer_attempt == run_attempt, f"Wrong run attempt in {archive.name}")
    inventory = manifest.get("files")
    require(isinstance(inventory, list), f"Missing file inventory in {archive.name}")
    names = []
    for entry in inventory:
        name = entry["path"]
        require(name in files, f"Manifest file is absent from archive: {name}")
        require(SHA256_PATTERN.fullmatch(entry["sha256"]), f"Invalid manifest hash: {name}")
        require(sha256(files[name]) == entry["sha256"] and len(files[name]) == entry["size"],
                f"File differs from manifest: {name}")
        require(modes[name] == entry["mode"], f"File permissions differ from manifest: {name}")
        names.append(name)
    require(len(names) == len(set(names)), "Duplicate file in package manifest")
    require(set(names) == files.keys(), f"Unlisted files in {archive.name}")
    validate_contents(target, files, modes)
    return files[member] if member is not None else None


def stage_release_asset(args, target):
    name, member, mode = standalone_release_assets(args.tag)[target]
    archive = args.directory / archive_name(target)
    content = verify_package(archive, target, os.environ.get("GITHUB_SHA"),
                             os.environ.get("GITHUB_RUN_ID"), os.environ.get("GITHUB_RUN_ATTEMPT"),
                             member=member)
    digest = sha256(content)
    with tempfile.TemporaryDirectory(dir=args.directory) as temporary:
        asset = Path(temporary) / name
        checksum = asset.with_name(name + ".sha256")
        asset.write_bytes(content)
        asset.chmod(mode)
        checksum.write_text(f"{digest}  {name}\n", encoding="ascii")
        require(verify_checksum(asset) == digest, f"{name} differs from the archived {Path(member).name}")
        asset.replace(args.directory / name)
        checksum.replace(args.directory / checksum.name)
    print(f"Staged {name} from {archive.name}")


def verify_directory(args, *, release_tag=None):
    require(COMMIT_PATTERN.fullmatch(args.commit), "Source commit must be a full Git SHA-1")
    targets = TARGETS if args.all else (args.target,)
    standalone_assets = standalone_release_assets(release_tag) if release_tag is not None else {}
    require(not standalone_assets or args.all, "--release-tag requires --all")
    if args.all:
        expected = {name for target in targets for name in
                    (archive_name(target), archive_name(target) + ".sha256")}
        for name, _, _ in standalone_assets.values():
            expected.update((name, name + ".sha256"))
        actual = {path.name for path in args.directory.iterdir()}
        require(actual == expected, f"Release file set differs: missing={sorted(expected - actual)}, "
                                   f"unexpected={sorted(actual - expected)}")
    for target in targets:
        archive = args.directory / archive_name(target)
        name, member, _ = standalone_assets.get(target, (None, None, None))
        content = verify_package(archive, target, args.commit, args.run_id, args.run_attempt, member=member)
        if member is not None:
            require(verify_checksum(args.directory / name) == sha256(content),
                    f"{name} differs from the archived {Path(member).name}")
    print(f"Verified {len(targets)} complete package(s) from {args.commit}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    create = commands.add_parser("create", help="Archive an installed Runtime component")
    create.add_argument("--target", required=True, choices=TARGETS)
    create.add_argument("--runtime", required=True, type=Path)
    create.add_argument("--directory", required=True, type=Path)
    create.add_argument("--commit", required=True)
    for command, description in (("import-templeos", "Import the validated TempleOS distribution ZIP"),
                                 ("import-amiga", "Import the validated Amiga runtime archive")):
        imported = commands.add_parser(command, help=description)
        imported.add_argument("--archive", required=True, type=Path)
        imported.add_argument("--directory", required=True, type=Path)
        imported.add_argument("--commit", required=True)
    for command, description in (("stage-appimage", "Copy the archived x86-64 AppImage into the release inventory"),
                                 ("stage-android-apk", "Copy the archived ARM64 game APK into the release inventory")):
        stage = commands.add_parser(command, help=description)
        stage.add_argument("--tag", required=True)
        stage.add_argument("--directory", required=True, type=Path)
    verify = commands.add_parser("verify", help="Verify downloaded release artifacts before publishing")
    group = verify.add_mutually_exclusive_group(required=True)
    group.add_argument("--target", choices=TARGETS)
    group.add_argument("--all", action="store_true")
    verify.add_argument("--directory", required=True, type=Path)
    verify.add_argument("--commit", required=True)
    verify.add_argument("--release-tag", help="Require the versioned standalone AppImage and APK with --all")
    verify.add_argument("--run-id", help="Require this workflow run ID")
    verify.add_argument("--run-attempt", help="Current positive workflow attempt; accept matching or "
                        "earlier producer attempts with --run-id (exact match without --run-id)")
    args = parser.parse_args()
    try:
        if args.command == "create":
            create_package(args)
        elif args.command == "import-templeos":
            import_templeos(args)
        elif args.command == "import-amiga":
            import_amiga(args)
        elif args.command in RELEASE_ASSET_TARGETS:
            stage_release_asset(args, RELEASE_ASSET_TARGETS[args.command])
        else:
            verify_directory(args, release_tag=args.release_tag)
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile, tarfile.TarError) as error:
        parser.exit(1, f"Package validation failed: {error}\n")


if __name__ == "__main__":
    main()
