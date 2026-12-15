#!/usr/bin/env python3
"""Exercise archive integrity failures before release publication."""

import argparse
import base64
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest import mock
import zipfile


SCRIPT = Path(__file__).with_name("release-packages.py")
SPEC = importlib.util.spec_from_file_location("release_packages", SCRIPT)
PACKAGES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGES)
COMMIT = "a" * 40
OTHER_COMMIT = "b" * 40
RUN_ID = "12345"
RUN_ATTEMPT = "2"
FILE_DATA = b"release fixture\n"
FIXTURE_ZIP_TIMESTAMP = (1980, 1, 1, 0, 0, 0)
FIXTURE_TEMPLEOS_DATE = 1
TEMPLEOS_TOOLS = PACKAGES.ROOT / "src/restunts/platform/templeos/tools"
TEMPLEOS_FORMAT = runpy.run_path(str(TEMPLEOS_TOOLS / "MAKE_DATA_CD.PY"))
PORTED_TARGETS = {"templeos", "amiga-m68k"}
CAR_ARCHIVE_BUILDER = runpy.run_path(str(SCRIPT.with_name("prepare-car-archives.py")))
EXPECTED_CAR_ARCHIVE_MEMBERS = {
    "TERR.zip": {"CARTERR.RES", "STTERR.3SH", "STDATERR.VSH", "STDBTERR.VSH"},
    "MCMU.zip": {"CARMCMU.RES", "STMCMU.3SH", "STMCMU.H3D", "STDAMCMU.VSH", "STDBMCMU.VSH"},
}
ELF_TARGETS = {
    "freebsd-x64": "FreeBSD x86-64",
    "freebsd-x86": "FreeBSD 32-bit x86 with SSE2",
    "freebsd-armv7": "FreeBSD ARMv7 hard-float",
    "freebsd-arm64": "FreeBSD AArch64",
    "freebsd-riscv64": "FreeBSD RISC-V 64-bit",
    "haiku-x64": "Haiku x86-64",
    "haiku-x86": "Haiku 32-bit x86 with SSE2",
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
    "linux-riscv64": "Linux RISC-V 64-bit",
}
BSD_ARMV7_BASELINES = {"freebsd-armv7": "FreeBSD 14.5", "netbsd-armv7": "NetBSD 10.2"}
BSD32_BASELINES = {"freebsd-x86": "FreeBSD 14.5", "openbsd-x86": "OpenBSD 8.0",
                   **BSD_ARMV7_BASELINES}
ARM_EABI_4_HARD_FLOAT = 0x04000400
ARM_EABI_5_UNSPECIFIED_FLOAT = 0x05000000
ARM_EABI_5_SOFT_FLOAT = 0x05000200
ARM_EABI_5_CONFLICTING_FLOAT = 0x05000600


class ReleasePackageTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.output = self.root / "archives"
        self.browser_python_data = {name: name.encode() for name in PACKAGES.BROWSER_PYTHON_FILES}
        fixture_hashes = {name: PACKAGES.sha256(data) for name, data in self.browser_python_data.items()}
        patch = mock.patch.object(PACKAGES, "BROWSER_PYTHON_FILES", fixture_hashes)
        patch.start()
        self.addCleanup(patch.stop)

    def copy_bundled_sources(self, source):
        track_readme = source / "assets/tracks/README.TXT"
        track_readme.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(PACKAGES.ROOT / PACKAGES.RECOMPLAUNCHER, source / PACKAGES.RECOMPLAUNCHER)
        track_readme.write_bytes((PACKAGES.ROOT / "assets/tracks/README.TXT").read_bytes())
        for name in PACKAGES.CUSTOM_TRACK_FILES:
            shutil.copyfile(PACKAGES.ROOT / "assets/tracks" / name, track_readme.parent / name)
        for name in PACKAGES.CUSTOM_HORIZON_FILES:
            path = source / "assets/horizons" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes((PACKAGES.ROOT / "assets/horizons" / name).read_bytes())
        for name in PACKAGES.CUSTOM_CAR_FILES:
            path = source / "assets/cars" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes((PACKAGES.ROOT / "assets/cars" / name).read_bytes())

    def bundled_car_archives(self):
        source = PACKAGES.ROOT / "assets/cars"
        key = source.resolve()
        if not hasattr(type(self), "car_archive_cache"):
            type(self).car_archive_cache = {}
        cache = type(self).car_archive_cache
        if key not in cache:
            cache[key] = CAR_ARCHIVE_BUILDER["build_archives"](source)
        return cache[key]

    def car_archive(self, archive_name, entries=None, compression=zipfile.ZIP_DEFLATED,
                    modes=None, force_zip64=False):
        if entries is None:
            entries = [(name, (PACKAGES.ROOT / "assets/cars" / name).read_bytes())
                       for name in sorted(EXPECTED_CAR_ARCHIVE_MEMBERS[archive_name])]
        output = io.BytesIO()
        with zipfile.ZipFile(output, "w") as archive:
            for name, content in entries:
                entry = zipfile.ZipInfo(name, FIXTURE_ZIP_TIMESTAMP)
                entry.create_system = 3
                entry.external_attr = (modes or {}).get(name, stat.S_IFREG | PACKAGES.FILE_MODE) << 16
                entry.compress_type = compression
                with contextlib.redirect_stderr(io.StringIO()):
                    if force_zip64:
                        with archive.open(entry, "w", force_zip64=True) as member:
                            member.write(content)
                    else:
                        archive.writestr(entry, content)
        return output.getvalue()

    def elf_data(self, elf_class, machine, shared=False, flags=0):
        header = bytearray(PACKAGES.ELF_HEADER_SIZES[elf_class])
        header[:len(PACKAGES.ELF_MAGIC)] = PACKAGES.ELF_MAGIC
        header[PACKAGES.ELF_CLASS_OFFSET] = elf_class
        header[PACKAGES.ELF_DATA_OFFSET] = PACKAGES.ELF_DATA_LSB
        struct.pack_into("<H", header, PACKAGES.ELF_MACHINE_OFFSET, machine)
        if elf_class == PACKAGES.ELF_CLASS_32:
            struct.pack_into("<I", header, PACKAGES.ELF_FLAGS_32_OFFSET, flags)
        if shared:
            struct.pack_into("<H", header, PACKAGES.ELF_TYPE_OFFSET, PACKAGES.ELF_TYPE_SHARED)
        return bytes(header) + FILE_DATA

    def apk_data(self, target, replacements=None, missing=()):
        abi = PACKAGES.ANDROID_TARGETS[target]
        elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
        files = {name: self.runtime_data(target, name) for name in
                 PACKAGES.android_required_assets() | PACKAGES.android_required_resources(target)}
        files |= {"AndroidManifest.xml": FILE_DATA, "classes.dex": FILE_DATA,
                  "classes2.dex": FILE_DATA, "resources.arsc": FILE_DATA}
        files |= {f"lib/{abi}/{name}": self.elf_data(elf_class, machine, shared=True)
                  for name in PACKAGES.ANDROID_LIBRARIES}
        files.update(replacements or {})
        for name in missing:
            files.pop(name)
        output = io.BytesIO()
        with zipfile.ZipFile(output, "w") as apk:
            for name, content in files.items():
                apk.writestr(zipfile.ZipInfo(name, FIXTURE_ZIP_TIMESTAMP), content)
        return output.getvalue()

    def pie_data(self, target, interpreter=None):
        elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
        header = bytearray(self.elf_data(elf_class, machine, shared=True)[
                           :PACKAGES.ELF_HEADER_SIZES[elf_class]])
        word = "<I" if elf_class == PACKAGES.ELF_CLASS_32 else "<Q"
        phsize = 32 if elf_class == PACKAGES.ELF_CLASS_32 else 56
        interpreter = interpreter or (b"/system/bin/linker\0" if elf_class == PACKAGES.ELF_CLASS_32
                                      else b"/system/bin/linker64\0")
        struct.pack_into(word, header, 24, 4096)
        struct.pack_into(word, header, 28 if elf_class == PACKAGES.ELF_CLASS_32 else 32, len(header))
        struct.pack_into("<HH", header, 42 if elf_class == PACKAGES.ELF_CLASS_32 else 54, phsize, 1)
        program = bytearray(phsize)
        struct.pack_into("<I", program, 0, 3)  # PT_INTERP
        struct.pack_into(word, program, 4 if elf_class == PACKAGES.ELF_CLASS_32 else 8,
                         len(header) + phsize)
        struct.pack_into(word, program, 16 if elf_class == PACKAGES.ELF_CLASS_32 else 32,
                         len(interpreter))
        return bytes(header + program) + interpreter

    def genghost_apk_data(self, target, replacements=None, missing=()):
        abi = PACKAGES.ANDROID_TARGETS[target]
        files = {name: self.runtime_data(target, name) for name in
                 PACKAGES.ANDROID_GENGHOST_ASSETS | PACKAGES.ANDROID_GENGHOST_RESOURCES |
                 PACKAGES.custom_car_files("assets/cars")}
        files |= {"AndroidManifest.xml": FILE_DATA, "classes.dex": FILE_DATA,
                  "classes2.dex": FILE_DATA, "classes3.dex": FILE_DATA, "resources.arsc": FILE_DATA,
                  f"lib/{abi}/libgenghost_exec.so": self.pie_data(target)}
        files.update(replacements or {})
        for name in missing:
            files.pop(name)
        output = io.BytesIO()
        with zipfile.ZipFile(output, "w") as apk:
            for name, content in files.items():
                apk.writestr(zipfile.ZipInfo(name, FIXTURE_ZIP_TIMESTAMP), content)
        return output.getvalue()

    def templeos_iso_data(self, replacements=None, missing=()):
        files = {name: source.read_bytes() for name, source in
                 PACKAGES.templeos_disc_sources().items()}
        files.update(replacements or {})
        for name in missing:
            files.pop(name)
        root = {}
        for name, content in sorted(files.items()):
            directory = root
            parts = name.split("/")
            for part in parts[:-1]:
                directory = directory.setdefault(part, {})
            directory[parts[-1]] = content

        def entries(directory):
            return [{"name": name, "children": entries(value)} if isinstance(value, dict)
                    else {"name": name, "data": value, "date": FIXTURE_TEMPLEOS_DATE}
                    for name, value in directory.items()]

        return bytes(TEMPLEOS_FORMAT["build_image"](entries(root), []))

    def templeos_checksums(self, files):
        return "".join(f"{PACKAGES.sha256(content)}  {name}\r\n"
                       for name, content in sorted(files.items())).encode("ascii")

    def templeos_files(self, replacements=None, missing=()):
        port = TEMPLEOS_TOOLS.parent
        files = {
            PACKAGES.TEMPLEOS_ISO: self.templeos_iso_data(replacements, missing),
            "README.MD": (PACKAGES.ROOT / "docs/templeos.md").read_bytes(),
            "BUILD.TXT": b"Restunts stock TempleOS CD\r\nNo original game data is included.\r\n",
            "CONTENTS.TXT": self.templeos_checksums({name: source.read_bytes() for name, source in
                                                     PACKAGES.templeos_disc_sources().items()}),
            "DATA_CD_TOOL/MAKE_DATA_CD.PY": (TEMPLEOS_TOOLS / "MAKE_DATA_CD.PY").read_bytes(),
            "DATA_CD_TOOL/LEGACY.HH": (port / "LEGACY.HH").read_bytes(),
            "DATA_CD_TOOL/IMPORT.HC": (port / "package/IMPORT.HC").read_bytes(),
            "DATA_CD_TOOL/VERIFY.HH": (port / "package/VERIFY.HH").read_bytes(),
        }
        files["SHA256SUMS.TXT"] = self.templeos_checksums(files)
        return files

    def source_archive(self, name, files, special=None):
        archive = self.root / name
        if name.lower().endswith(".zip"):
            with zipfile.ZipFile(archive, "w") as output:
                for path, content in files.items():
                    entry = zipfile.ZipInfo(path, FIXTURE_ZIP_TIMESTAMP)
                    entry.external_attr = (stat.S_IFREG | PACKAGES.FILE_MODE) << 16
                    output.writestr(entry, content)
                if special is not None:
                    path, mode, content = special
                    entry = zipfile.ZipInfo(path, FIXTURE_ZIP_TIMESTAMP)
                    entry.external_attr = mode << 16
                    with contextlib.redirect_stderr(io.StringIO()):
                        output.writestr(entry, content)
        else:
            with tarfile.open(archive, "w:gz") as output:
                for path in (".", "./cars", "./tracks"):
                    entry = tarfile.TarInfo(path)
                    entry.type = tarfile.DIRTYPE
                    entry.mode = PACKAGES.EXECUTABLE_MODE
                    output.addfile(entry)
                for path, content in files.items():
                    entry = tarfile.TarInfo("./" + path)
                    entry.size = len(content)
                    entry.mode = (PACKAGES.EXECUTABLE_MODE if path == "restunts"
                                  else PACKAGES.FILE_MODE)
                    output.addfile(entry, io.BytesIO(content))
                if special is not None:
                    path, mode, content = special
                    entry = tarfile.TarInfo(path)
                    entry.mode = PACKAGES.FILE_MODE
                    if stat.S_ISLNK(mode):
                        entry.type = tarfile.SYMTYPE
                        entry.linkname = "outside"
                    else:
                        entry.size = len(content)
                    output.addfile(entry, io.BytesIO(content))
        return archive

    def import_package(self, target, archive):
        arguments = argparse.Namespace(archive=archive, directory=self.output, commit=COMMIT)
        environment = {"GITHUB_RUN_ID": RUN_ID, "GITHUB_RUN_ATTEMPT": RUN_ATTEMPT}
        importer = PACKAGES.import_templeos if target == "templeos" else PACKAGES.import_amiga
        with mock.patch.object(subprocess, "check_output", return_value=COMMIT + "\n"), \
                mock.patch.dict(os.environ, environment), contextlib.redirect_stdout(io.StringIO()):
            importer(arguments)
        return self.output / PACKAGES.archive_name(target)

    def runtime_data(self, target, name):
        if name == PACKAGES.RECOMPLAUNCHER:
            return (PACKAGES.ROOT / name).read_bytes()
        if target in PACKAGES.BROWSER_TARGETS and name == "share/restunts/wasm-relink/CMakeLists.txt":
            mode = "ON" if target == "browser-threaded" else "OFF"
            return f"set(RESTUNTS_WASM_THREADS {mode})\n".encode()
        if name in self.browser_python_data:
            return self.browser_python_data[name]
        if target == "templeos":
            if not hasattr(self, "templeos_runtime"):
                self.templeos_runtime = self.templeos_files()
            return self.templeos_runtime.get(name, FILE_DATA)
        if target == "amiga-m68k" and name == "README.md":
            return (PACKAGES.ROOT / "docs/amiga.md").read_bytes()
        if target in PACKAGES.SDL3_TARGETS and name == PACKAGES.track_editor_path(target):
            if not hasattr(type(self), "editor_data"):
                builder = runpy.run_path(str(SCRIPT.with_name("build-track-editor.py")))
                type(self).editor_data = builder["build_editor"]().replace("\n", "\r\n").encode("utf-8")
            return type(self).editor_data
        if name in {f"share/restunts/{executable}-audit.json" for executable in
                    PACKAGES.WINDOWS_AUDITED_EXECUTABLES}:
            return json.dumps({"passed": True, "problems": [],
                               "sha256": PACKAGES.sha256(FILE_DATA),
                               "forbid_simd": target.endswith("-no-sse2")}).encode()
        if name in {"tracks/README.TXT", "bin/tracks/README.TXT", "assets/tracks/README.TXT"}:
            return (PACKAGES.ROOT / "assets/tracks/README.TXT").read_bytes()
        source = PACKAGES.custom_horizon_source(name) or PACKAGES.custom_track_source(name)
        if source is not None:
            return source.read_bytes()
        if PACKAGES.custom_car_archive_members(name) is not None:
            return self.bundled_car_archives()[Path(name).name]
        car_source = PACKAGES.custom_car_source(name)
        if car_source is not None:
            return car_source.read_bytes()
        if target in PACKAGES.ANDROID_TARGETS and name == PACKAGES.ANDROID_APK:
            return self.apk_data(target)
        if target in PACKAGES.ANDROID_TARGETS and name == PACKAGES.ANDROID_GENGHOST_APK:
            return self.genghost_apk_data(target)
        if target in PACKAGES.APPIMAGE_TARGETS:
            elf_class, machine = PACKAGES.ELF_ARCHITECTURES[PACKAGES.APPIMAGE_TARGETS[target]]
            if name == PACKAGES.APPIMAGE:
                content = bytearray(self.elf_data(elf_class, machine))
                offset = PACKAGES.APPIMAGE_MAGIC_OFFSET
                content[offset:offset + len(PACKAGES.APPIMAGE_MAGIC)] = PACKAGES.APPIMAGE_MAGIC
                return bytes(content)
            if name in PACKAGES.ELF_FILES:
                return self.elf_data(elf_class, machine)
        if target not in ELF_TARGETS or name not in PACKAGES.ELF_FILES:
            return FILE_DATA
        elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
        flags = (PACKAGES.ELF_ARM_EABI_VERSION_5 | PACKAGES.ELF_ARM_FLOAT_ABI_HARD
                 if target in BSD_ARMV7_BASELINES else 0)
        return self.elf_data(elf_class, machine, flags=flags)

    def create(self, target, asset_data=None, run_attempt=RUN_ATTEMPT, run_id=RUN_ID):
        runtime = self.root / target
        executables = {f"bin/{name}" for name in PACKAGES.NATIVE_EXECUTABLES} | {
            "restunts", "run-restunts.sh", PACKAGES.MACOS_LAUNCHER, PACKAGES.MACOS_GENGHOST_GUI,
            PACKAGES.APPIMAGE} | PACKAGES.BROWSER_UNIX_LAUNCHERS
        for name in PACKAGES.required_files(target) - PACKAGES.GENERATED_PACKAGE_FILES:
            path = runtime / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(self.runtime_data(target, name))
            if name in executables:
                path.chmod(PACKAGES.EXECUTABLE_MODE)
        for name, content in (asset_data or {}).items():
            path = runtime / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        arguments = argparse.Namespace(target=target, runtime=runtime,
                                       directory=self.output, commit=COMMIT)
        environment = {"GITHUB_RUN_ID": run_id, "GITHUB_RUN_ATTEMPT": run_attempt}
        with mock.patch.object(subprocess, "check_output", return_value=COMMIT + "\n"), \
                mock.patch.dict(os.environ, environment), contextlib.redirect_stdout(io.StringIO()):
            PACKAGES.create_package(arguments)
        return self.output / PACKAGES.archive_name(target)

    def checksum(self, archive):
        archive.with_name(archive.name + ".sha256").write_text(
            f"{PACKAGES.sha256(archive.read_bytes())}  {archive.name}\n", encoding="ascii")

    def test_complete_matrix_from_mixed_attempts_preserves_executable_permissions(self):
        expected_profile = (PACKAGES.ROOT / "recomplauncher.json").read_bytes()
        for index, target in enumerate(PACKAGES.TARGETS):
            archive = self.create(target, run_attempt="1" if index % 2 else RUN_ATTEMPT)
            with self.subTest(target=target):
                files, modes = PACKAGES.archive_contents(archive)
                self.assertEqual(files["recomplauncher.json"], expected_profile)
                self.assertEqual(modes["recomplauncher.json"], PACKAGES.FILE_MODE)
        arguments = argparse.Namespace(directory=self.output, commit=COMMIT, all=True,
                                       run_id=RUN_ID, run_attempt=RUN_ATTEMPT)
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGES.verify_directory(arguments)
        files, modes = PACKAGES.archive_contents(self.output / PACKAGES.archive_name("linux-x64"))
        self.assertTrue(modes["bin/restunts"] & stat.S_IXUSR)
        self.assertEqual(files["bin/restunts"], FILE_DATA)

    def test_nuked_build_context_includes_nested_toolchain_sources_only(self):
        source = self.root / "source"
        toolchains = source / "cmake/toolchains"
        toolchains.mkdir(parents=True)
        included = ("target.cmake", "compat.h", "nested/target.cmake", "nested/compat.h")
        for name in (*included, "notes.txt", "nested/private.key"):
            path = toolchains / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(FILE_DATA)
        (toolchains / "directory.h").mkdir()
        prefix = "share/restunts/nuked-opl2-lite"
        expected = {f"{prefix}/{name}" for name in PACKAGES.NUKED_FILES}
        expected |= {f"{prefix}/nuked-build-info.txt", f"{prefix}/build-context/CMakeLists.txt",
                     f"{prefix}/build-context/cmake/nuked-build-info.txt.in"}
        expected |= {f"{prefix}/build-context/cmake/toolchains/{name}" for name in included}
        with mock.patch.object(PACKAGES, "ROOT", source):
            self.assertEqual(PACKAGES.nuked_source_files(), expected)

    def test_native_packages_require_installed_toolchain_headers_and_reject_unknown_headers(self):
        header = "cmake/toolchains/netbsd-clang-compat.h"
        packaged_header = f"share/restunts/nuked-opl2-lite/build-context/{header}"
        unexpected = "share/restunts/nuked-opl2-lite/build-context/cmake/toolchains/private.h"
        for target in sorted(PACKAGES.SDL3_TARGETS - PACKAGES.BROWSER_TARGETS - {"dos32"}):
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            # Add the actual installed header independently of required_files:
            # fixtures derived only from that inventory concealed this mismatch.
            files[packaged_header] = (PACKAGES.ROOT / header).read_bytes()
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            with self.subTest(target=target, complete=True):
                PACKAGES.validate_contents(target, files, modes)
            with self.subTest(target=target, missing=packaged_header), \
                    self.assertRaisesRegex(ValueError, "missing packaged files"):
                PACKAGES.validate_contents(target, {name: data for name, data in files.items()
                                                   if name != packaged_header}, modes)
            with self.subTest(target=target, unexpected=unexpected), \
                    self.assertRaisesRegex(ValueError, "Unexpected package file"):
                PACKAGES.validate_contents(target, {**files, unexpected: FILE_DATA}, modes)

    def test_every_sdl3_archive_contains_one_standalone_track_editor(self):
        for target in PACKAGES.TARGETS:
            if target in PORTED_TARGETS | {"dos16"}:
                self.assertFalse(any(name.endswith("tracked.html")
                                     for name in PACKAGES.required_files(target)))
                continue
            with self.subTest(target=target):
                editor = ("tracked.html" if target in PACKAGES.BROWSER_TARGETS else
                          "share/restunts/editor/tracked.html")
                archive = self.create(target)
                files, _ = PACKAGES.archive_contents(archive)
                self.assertEqual(files[editor], self.editor_data)
                self.assertEqual([name for name in files if Path(name).name == "tracked.html"],
                                 [editor])
                self.assertFalse(any(Path(name).name.startswith("track-editor") and
                                     name.endswith((".html", ".css", ".js")) for name in files))
                self.assertIn(editor, files[PACKAGES.README].decode("utf-8"))

    def test_missing_editor_and_editor_sidecars_are_rejected_for_every_sdl3_target(self):
        extras = ("track-editor.html", "track-editor.css", "track-editor.js",
                  "share/restunts/editor/track-editor-model.js",
                  "share/restunts/wasm-relink/tracked.html")
        for target in PACKAGES.TARGETS.keys() - PORTED_TARGETS - {"dos16"}:
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            editor = PACKAGES.track_editor_path(target)
            with self.subTest(target=target, missing=editor), \
                    self.assertRaisesRegex(ValueError, "missing packaged files"):
                PACKAGES.validate_contents(target, {name: data for name, data in files.items()
                                                   if name != editor}, modes)
            for extra in extras:
                with self.subTest(target=target, extra=extra), \
                        self.assertRaisesRegex(ValueError, "Unexpected package file"):
                    PACKAGES.validate_contents(target, {**files, extra: FILE_DATA}, modes)

    def test_custom_horizons_survive_supported_archives_and_android_game_apk(self):
        for target in PACKAGES.SDL3_TARGETS:
            with self.subTest(target=target):
                archive = self.create(target)
                files, _ = PACKAGES.archive_contents(archive)
                expected = (PACKAGES.ROOT / "assets/horizons/Antarctica.png").read_bytes()
                self.assertIn(base64.b64encode(expected), files[PACKAGES.track_editor_path(target)])
                if target in PACKAGES.BROWSER_TARGETS:
                    self.assertEqual(files["horizons/Antarctica.png"], expected)
                    self.assertEqual(files[
                        "share/restunts/wasm-relink/data/assets/horizons/Antarctica.png"], expected)
                elif target in PACKAGES.ANDROID_TARGETS:
                    self.assertEqual(files["horizons/Antarctica.png"], expected)
                    with zipfile.ZipFile(io.BytesIO(files[PACKAGES.ANDROID_APK])) as apk:
                        self.assertEqual(apk.read("assets/horizons/Antarctica.png"), expected)
                else:
                    filename = "antarct.png" if target == "dos32" else "Antarctica.png"
                    self.assertEqual(files[f"bin/horizons/{filename}"], expected)
                self.assertIn("Antarctica", files[PACKAGES.README].decode("utf-8"))

    def test_custom_horizons_are_required_and_cannot_be_substituted(self):
        for target in PACKAGES.SDL3_TARGETS:
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.FILE_MODE for name in files}
            for name in files:
                if PACKAGES.custom_horizon_source(name) is None:
                    continue
                with self.subTest(target=target, missing=name), \
                        self.assertRaisesRegex(ValueError, "missing packaged files"):
                    PACKAGES.validate_contents(target, {key: data for key, data in files.items()
                                                        if key != name}, modes)
                with self.subTest(target=target, replaced=name), \
                        self.assertRaisesRegex(ValueError, "Custom horizon resource differs from source"):
                    PACKAGES.validate_contents(target, {**files, name: FILE_DATA}, modes)
        for target in PACKAGES.ANDROID_TARGETS:
            name = "assets/horizons/Antarctica.png"
            with self.subTest(target=target, missing=name), \
                    self.assertRaisesRegex(ValueError, "missing.*APK members"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, missing=(name,)))
            with self.subTest(target=target, replaced=name), \
                    self.assertRaisesRegex(ValueError, "Custom horizon resource differs from source"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, {name: FILE_DATA}))

    def test_bundled_tracks_are_required_and_keep_their_original_bytes(self):
        track_names = ("glacier.cstrk", "keukenhof.cstrk", "ninhbinh.cstrk")
        targets = {"linux-x64": "bin/tracks", "dos32": "bin/tracks",
                   "browser": f"{PACKAGES.WASM_RELINK_DIRECTORY}/data/assets/tracks"}
        for target, directory in targets.items():
            files, modes = PACKAGES.archive_contents(self.create(target))
            files.pop(PACKAGES.MANIFEST)
            for track in track_names:
                name = f"{directory}/{track}"
                expected = (PACKAGES.ROOT / "assets/tracks" / track).read_bytes()
                with self.subTest(target=target, track=name):
                    self.assertEqual(files[name], expected)
                    self.assertEqual(modes[name], PACKAGES.FILE_MODE)
                    with self.assertRaisesRegex(ValueError, "missing packaged files"):
                        PACKAGES.validate_contents(target, {key: data for key, data in files.items()
                                                            if key != name}, modes)
                    with self.assertRaisesRegex(ValueError, "Custom track resource differs from source"):
                        PACKAGES.validate_contents(target, {**files, name: FILE_DATA}, modes)
        for target in PACKAGES.ANDROID_TARGETS:
            with zipfile.ZipFile(io.BytesIO(self.apk_data(target))) as apk:
                for track in track_names:
                    name = f"assets/tracks/{track}"
                    expected = (PACKAGES.ROOT / "assets/tracks" / track).read_bytes()
                    with self.subTest(target=target, track=name):
                        self.assertEqual(apk.read(name), expected)
                        with self.assertRaisesRegex(ValueError, "missing APK members"):
                            PACKAGES.validate_android_apk(target, self.apk_data(target, missing=(name,)))
                        with self.assertRaisesRegex(ValueError, "Custom track resource differs from source"):
                            PACKAGES.validate_android_apk(target, self.apk_data(target, {name: FILE_DATA}))

    def test_custom_cars_survive_every_archive_and_both_android_apks(self):
        for target in PACKAGES.TARGETS:
            with self.subTest(target=target):
                archive = self.create(target)
                files, _ = PACKAGES.archive_contents(archive)
                if target in PACKAGES.ANDROID_TARGETS:
                    collections = []
                    for apk_name in (PACKAGES.ANDROID_APK, PACKAGES.ANDROID_GENGHOST_APK):
                        with zipfile.ZipFile(io.BytesIO(files[apk_name])) as apk:
                            collections.append({name: apk.read(name) for name in apk.namelist()})
                    directory = "assets/cars"
                elif target == "templeos":
                    contents, _ = PACKAGES.TEMPLEOS["redsea_contents"](files[PACKAGES.TEMPLEOS_ISO])
                    collections = [contents]
                    directory = "PORT/CARS"
                else:
                    collections = [files]
                    directory = "cars" if target in {"dos16", "amiga-m68k"} else "bin/cars"
                    if target in PACKAGES.BROWSER_TARGETS:
                        directory = "share/restunts/wasm-relink/data/assets/cars"
                for contents in collections:
                    packaged = {name for name in contents if name.startswith(directory + "/")}
                    self.assertEqual(packaged, PACKAGES.custom_car_files(directory))
                    if target in PACKAGES.SDL3_TARGETS:
                        self.assertEqual(packaged, {f"{directory}/{name}"
                                                   for name in EXPECTED_CAR_ARCHIVE_MEMBERS})
                    for name in packaged:
                        if target in PACKAGES.SDL3_TARGETS:
                            with zipfile.ZipFile(io.BytesIO(contents[name])) as car:
                                expected_names = EXPECTED_CAR_ARCHIVE_MEMBERS[Path(name).name]
                                self.assertEqual(set(car.namelist()), expected_names)
                                self.assertEqual(len(car.infolist()), len(expected_names))
                                for member in car.infolist():
                                    expected = (PACKAGES.ROOT / "assets/cars" / member.filename).read_bytes()
                                    self.assertEqual(car.read(member), expected)
                        else:
                            expected = (PACKAGES.ROOT / "assets/cars" / Path(name).name).read_bytes()
                            self.assertEqual(contents[name], expected)
                            self.assertEqual(PACKAGES.sha256(contents[name]), PACKAGES.sha256(expected))

    def test_native_archives_preserve_the_tracks_folder(self):
        expected = (PACKAGES.ROOT / "assets/tracks/README.TXT").read_bytes()
        targets = (PACKAGES.TARGETS.keys() - PACKAGES.ANDROID_TARGETS.keys() -
                   PACKAGES.BROWSER_TARGETS - {"templeos"})
        for target in targets:
            with self.subTest(target=target):
                name = ("tracks/README.TXT" if target in {"dos16", "amiga-m68k"}
                        else "bin/tracks/README.TXT")
                archive = self.create(target)
                files, modes = PACKAGES.archive_contents(archive)
                self.assertEqual(files[name], expected)
                self.assertEqual(modes[name], PACKAGES.FILE_MODE)
                with self.assertRaisesRegex(ValueError, "missing packaged files"):
                    PACKAGES.validate_contents(target, {key: data for key, data in files.items()
                                                       if key != name}, modes)

    def test_custom_car_sources_are_required_and_cannot_be_substituted(self):
        for target in PACKAGES.TARGETS:
            if target in PACKAGES.ANDROID_TARGETS or target == "templeos":
                continue
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            for name in files:
                if (PACKAGES.custom_car_source(name) is None and
                        PACKAGES.custom_car_archive_members(name) is None):
                    continue
                with self.subTest(target=target, missing=name), \
                        self.assertRaisesRegex(ValueError, "missing packaged files"):
                    PACKAGES.validate_contents(target, {key: data for key, data in files.items()
                                                        if key != name}, modes)
                with self.subTest(target=target, replaced=name), self.assertRaises(ValueError):
                    PACKAGES.validate_contents(target, {**files, name: FILE_DATA}, modes)
        for target in PACKAGES.ANDROID_TARGETS:
            for make_apk, validate in ((self.apk_data, PACKAGES.validate_android_apk),
                                       (self.genghost_apk_data, PACKAGES.validate_android_genghost_apk)):
                for name in PACKAGES.custom_car_files("assets/cars"):
                    with self.subTest(target=target, apk=make_apk.__name__, missing=name), \
                            self.assertRaisesRegex(ValueError, "missing.*APK members"):
                        validate(target, make_apk(target, missing=(name,)))
                    with self.subTest(target=target, apk=make_apk.__name__, replaced=name), \
                            self.assertRaises(ValueError):
                        validate(target, make_apk(target, {name: FILE_DATA}))

    def test_sdl3_packages_reject_loose_cars_beside_the_archives(self):
        for target in ("linux-x64", "dos32", "browser"):
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            directory = ("share/restunts/wasm-relink/data/assets/cars" if target == "browser"
                         else "bin/cars")
            for resource in PACKAGES.CUSTOM_CAR_FILES:
                name = f"{directory}/{resource}"
                with self.subTest(target=target, resource=resource), \
                        self.assertRaisesRegex(ValueError, "Unexpected package file"):
                    PACKAGES.validate_contents(target, {
                        **files, name: (PACKAGES.ROOT / "assets/cars" / resource).read_bytes()},
                        {**modes, name: PACKAGES.FILE_MODE})
        loose = "assets/cars/CARTERR.RES"
        data = (PACKAGES.ROOT / "assets/cars/CARTERR.RES").read_bytes()
        for target in PACKAGES.ANDROID_TARGETS:
            for make_apk, validate in ((self.apk_data, PACKAGES.validate_android_apk),
                                       (self.genghost_apk_data, PACKAGES.validate_android_genghost_apk)):
                with self.subTest(target=target, apk=make_apk.__name__), self.assertRaises(ValueError):
                    validate(target, make_apk(target, {loose: data}))

    def test_custom_car_archives_are_deterministic_and_preserve_runtime_metadata(self):
        source = self.root / "cars"
        source.mkdir()
        for name in PACKAGES.CUSTOM_CAR_FILES:
            shutil.copyfile(PACKAGES.ROOT / "assets/cars" / name, source / name)
        expected_members = {name: set(members) for name, members in
                            CAR_ARCHIVE_BUILDER["CAR_ARCHIVE_MEMBERS"].items()}
        self.assertEqual(expected_members, EXPECTED_CAR_ARCHIVE_MEMBERS)
        first = CAR_ARCHIVE_BUILDER["build_archives"](source)
        for index, path in enumerate(source.iterdir()):
            os.utime(path, (1000000000 + index, 1700000000 + index))
            path.chmod(0o755)
        self.assertEqual(CAR_ARCHIVE_BUILDER["build_archives"](source), first)
        for name, content in first.items():
            with zipfile.ZipFile(io.BytesIO(content)) as archive:
                self.assertEqual(archive.namelist(), sorted(EXPECTED_CAR_ARCHIVE_MEMBERS[name]))
                for entry in archive.infolist():
                    self.assertEqual(entry.date_time, FIXTURE_ZIP_TIMESTAMP)
                    self.assertEqual(entry.compress_type, zipfile.ZIP_DEFLATED)
                    self.assertEqual(entry.create_system, 3)
                    self.assertTrue(stat.S_ISREG(entry.external_attr >> 16))
                    self.assertEqual(stat.S_IMODE(entry.external_attr >> 16), PACKAGES.FILE_MODE)
                    self.assertLessEqual(entry.extract_version, 20)
                    self.assertFalse(entry.flag_bits & 1)
                    self.assertEqual(archive.read(entry), (source / entry.filename).read_bytes())
            PACKAGES.validate_custom_car_resources({f"bin/cars/{name}": content})

    def test_custom_car_archive_generation_requires_complete_nonempty_sources(self):
        source = self.root / "cars"
        source.mkdir()
        with self.assertRaises(FileNotFoundError):
            CAR_ARCHIVE_BUILDER["build_archives"](source)
        for name in PACKAGES.CUSTOM_CAR_FILES:
            shutil.copyfile(PACKAGES.ROOT / "assets/cars" / name, source / name)
        (source / "CARTERR.RES").write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "Empty custom car resource"):
            CAR_ARCHIVE_BUILDER["build_archives"](source)

    def test_custom_car_zip_members_are_checked_against_exact_source_inventory(self):
        for car_name, member_names in EXPECTED_CAR_ARCHIVE_MEMBERS.items():
            entries = [(name, (PACKAGES.ROOT / "assets/cars" / name).read_bytes())
                       for name in sorted(member_names)]
            first_name, first_data = entries[0]
            variants = {
                "missing": entries[1:],
                "extra": entries + [("MISC.RES", FILE_DATA)],
                "nested": [("nested/" + first_name, first_data)] + entries[1:],
                "parent": [("../" + first_name, first_data)] + entries[1:],
                "case": [(first_name.lower(), first_data)] + entries[1:],
                "duplicate": entries + entries[:1],
                "substituted": [(first_name, FILE_DATA)] + entries[1:],
            }
            for variant, members in variants.items():
                with self.subTest(car=car_name, variant=variant), self.assertRaises(ValueError):
                    PACKAGES.validate_custom_car_resources({
                        f"bin/cars/{car_name}": self.car_archive(car_name, members)})
            with self.subTest(car=car_name, variant="symlink"), self.assertRaises(ValueError):
                PACKAGES.validate_custom_car_resources({f"bin/cars/{car_name}":
                    self.car_archive(car_name, modes={first_name: stat.S_IFLNK | 0o777})})
            with self.subTest(car=car_name, variant="wrong car"), self.assertRaises(ValueError):
                other = "MCMU.zip" if car_name == "TERR.zip" else "TERR.zip"
                PACKAGES.validate_custom_car_resources({f"bin/cars/{car_name}":
                                                       self.bundled_car_archives()[other]})
            for method in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
                with self.subTest(car=car_name, compression=method):
                    PACKAGES.validate_custom_car_resources({f"bin/cars/{car_name}":
                        self.car_archive(car_name, compression=method)})

    def test_custom_car_zip_rejects_unsupported_or_corrupt_archives(self):
        name = "bin/cars/TERR.zip"
        ordinary = self.car_archive("TERR.zip")
        encrypted = bytearray(ordinary)
        central = encrypted.index(b"PK\x01\x02")
        for offset in (6, central + 8):
            flags = struct.unpack_from("<H", encrypted, offset)[0]
            struct.pack_into("<H", encrypted, offset, flags | 1)
        wrong_crc = bytearray(ordinary)
        wrong_crc[central + 16] ^= 1
        variants = {
            "not a ZIP": FILE_DATA,
            "truncated": ordinary[:-8],
            "CRC": bytes(wrong_crc),
            "encrypted": bytes(encrypted),
            "ZIP64": self.car_archive("TERR.zip", force_zip64=True),
            "BZIP2": self.car_archive("TERR.zip", compression=zipfile.ZIP_BZIP2),
        }
        for variant, content in variants.items():
            with self.subTest(variant=variant), self.assertRaises(ValueError):
                PACKAGES.validate_custom_car_resources({name: content})

    def test_custom_car_zip_requires_runtime_compatible_local_headers(self):
        name = "bin/cars/TERR.zip"
        ordinary = self.car_archive("TERR.zip")
        local_format = struct.Struct("<4s5H3I2H")
        local_fields = ("signature", "version", "flags", "method", "time", "date", "crc",
                        "compressed_size", "expanded_size", "name_length", "extra_length")
        central_format = struct.Struct("<4s6H3I5H2I")
        central_fields = ("signature", "creator", "version", "flags", "method", "time", "date",
                          "crc", "compressed_size", "expanded_size", "name_length", "extra_length",
                          "comment_length", "disk", "internal_attributes", "attributes", "offset")
        stored_version = 10
        deflated_version = 20
        descriptor_flag = 0x0008
        utf8_flag = 0x0800

        def replace_headers(content=ordinary, local=None, central=None):
            data = bytearray(content)
            central_offset = data.index(b"PK\x01\x02")
            for fields, layout, offset, changes in (
                    (local_fields, local_format, 0, local),
                    (central_fields, central_format, central_offset, central)):
                header = dict(zip(fields, layout.unpack_from(data, offset)))
                header.update(changes or {})
                layout.pack_into(data, offset, *(header[field] for field in fields))
            return bytes(data)

        first_header = dict(zip(local_fields, local_format.unpack_from(ordinary)))
        wrong_name = bytearray(ordinary)
        wrong_name[local_format.size] ^= 0x20
        variants = {
            "DEFLATE version 1.0": replace_headers(
                local={"version": stored_version}, central={"version": stored_version}),
            "local version": replace_headers(local={"version": deflated_version + 1}),
            "local compression": replace_headers(local={"method": zipfile.ZIP_STORED}),
            "local flags": replace_headers(local={"flags": utf8_flag}),
            "local CRC": replace_headers(local={"crc": first_header["crc"] ^ 1}),
            "local compressed size": replace_headers(
                local={"compressed_size": first_header["compressed_size"] + 1}),
            "local expanded size": replace_headers(
                local={"expanded_size": first_header["expanded_size"] + 1}),
            "local name": bytes(wrong_name),
            "local extra": replace_headers(local={"extra_length": 1}),
            "data descriptor": replace_headers(
                local={"flags": descriptor_flag}, central={"flags": descriptor_flag}),
            "central reserved version byte": replace_headers(
                central={"version": deflated_version | 0x0100}),
        }
        stored = self.car_archive("TERR.zip", compression=zipfile.ZIP_STORED)
        variants["STORED version below 1.0"] = replace_headers(
            stored, local={"version": stored_version - 1}, central={"version": stored_version - 1})
        for variant, content in variants.items():
            with self.subTest(variant=variant), self.assertRaises(ValueError):
                PACKAGES.validate_custom_car_resources({name: content})
        PACKAGES.validate_custom_car_resources({name: replace_headers(
            stored, local={"version": stored_version}, central={"version": stored_version})})

    def test_custom_car_exception_allows_only_distributed_names_and_directories(self):
        for directory in PACKAGES.CUSTOM_CAR_DIRECTORIES:
            for name in PACKAGES.CUSTOM_CAR_FILES:
                self.assertEqual(PACKAGES.checked_path(f"{directory}/{name}").name, name)
            for name in ("MISC.RES", "STCOUN.3SH", "STDACOUN.VSH", "CARTERR.res", "CARMCMU.PVS"):
                with self.subTest(directory=directory, name=name), \
                        self.assertRaisesRegex(ValueError, "Original game content"):
                    PACKAGES.checked_path(f"{directory}/{name}")
        for directory in ("", "bin", "assets", "cars/nested", "other/cars"):
            name = f"{directory}/CARTERR.RES" if directory else "CARTERR.RES"
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "Original game content"):
                PACKAGES.checked_path(name)

    def test_missing_target_and_unexpected_release_asset_are_rejected(self):
        self.create("dos16")
        arguments = argparse.Namespace(directory=self.output, commit=COMMIT, all=True,
                                       run_id=RUN_ID, run_attempt=RUN_ATTEMPT)
        with self.assertRaisesRegex(ValueError, "Release file set differs"):
            PACKAGES.verify_directory(arguments)
        (self.output / "injected.exe").write_bytes(FILE_DATA)
        with self.assertRaisesRegex(ValueError, "injected.exe"):
            PACKAGES.verify_directory(arguments)

    def test_release_appimage_name_uses_the_tag_as_a_safe_version(self):
        self.assertEqual(PACKAGES.release_appimage_name("v1.4.1"), "ChocolateStunts-1.4.1-x86_64.AppImage")
        self.assertEqual(PACKAGES.release_appimage_name("releases/v1.4.1"),
                         "ChocolateStunts-1.4.1-x86_64.AppImage")
        self.assertEqual(PACKAGES.release_appimage_name("2.0.0-rc.1"),
                         "ChocolateStunts-2.0.0-rc.1-x86_64.AppImage")
        self.assertEqual(PACKAGES.release_appimage_name("version"), "ChocolateStunts-version-x86_64.AppImage")
        for tag in ("releases/", "../v1.4.1", "releases/..", "a" * 255):
            with self.subTest(tag=tag), self.assertRaisesRegex(ValueError, "release asset filename"):
                PACKAGES.release_appimage_name(tag)

    def test_release_checks_standalone_assets_against_archived_bytes(self):
        tag = "releases/v1.4.1"
        assets = {
            "linux-appimage-x64": ("ChocolateStunts-1.4.1-x86_64.AppImage", PACKAGES.APPIMAGE,
                                   PACKAGES.EXECUTABLE_MODE),
            "android-arm64": ("ChocolateStunts-v1.4.1-android-arm64.apk", PACKAGES.ANDROID_APK,
                              PACKAGES.FILE_MODE),
        }
        arguments = argparse.Namespace(directory=self.output, commit=COMMIT, all=True,
                                       run_id=RUN_ID, run_attempt=RUN_ATTEMPT)
        stage_arguments = argparse.Namespace(directory=self.output, tag=tag)
        environment = {"GITHUB_SHA": COMMIT, "GITHUB_RUN_ID": RUN_ID, "GITHUB_RUN_ATTEMPT": RUN_ATTEMPT}
        targets = {target: PACKAGES.TARGETS[target] for target in assets}
        with mock.patch.dict(PACKAGES.TARGETS, targets, clear=True), \
                mock.patch.dict(os.environ, environment), \
                contextlib.redirect_stdout(io.StringIO()):
            for target, (name, member, mode) in assets.items():
                self.create(target)
                with self.assertRaisesRegex(ValueError, f"missing=.*{re.escape(name)}"):
                    PACKAGES.verify_directory(arguments, release_tag=tag)
                with mock.patch.dict(os.environ, GITHUB_SHA=OTHER_COMMIT), \
                        self.assertRaisesRegex(ValueError, "Wrong source commit"):
                    PACKAGES.stage_release_asset(stage_arguments, target)
                PACKAGES.stage_release_asset(stage_arguments, target)
                asset = self.output / name
                self.assertEqual(asset.read_bytes(), self.runtime_data(target, member))
                self.assertEqual(stat.S_IMODE(asset.stat().st_mode), mode)
            with self.assertRaisesRegex(ValueError, "unexpected=.*ChocolateStunts-v1.4.1-android-arm64.apk"):
                PACKAGES.verify_directory(arguments)
            for target, (name, _, _) in assets.items():
                asset = self.output / name
                asset.write_bytes(b"substituted standalone asset")
                with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
                    PACKAGES.verify_directory(arguments, release_tag=tag)
                self.checksum(asset)
                with self.assertRaisesRegex(ValueError, "differs from the archived"):
                    PACKAGES.verify_directory(arguments, release_tag=tag)
                PACKAGES.stage_release_asset(stage_arguments, target)
            PACKAGES.verify_directory(arguments, release_tag=tag)

    def test_imported_platform_archives_preserve_tested_payloads_and_provenance(self):
        for target in PORTED_TARGETS:
            with self.subTest(target=target):
                if target == "templeos":
                    original = self.templeos_files()
                    source_files = {f"{PACKAGES.TEMPLEOS_PREFIX}/{name}": content
                                    for name, content in original.items()}
                    source_name = PACKAGES.TEMPLEOS_PREFIX + ".ZIP"
                    self.assertEqual(PACKAGES.archive_name(target), "restunts-templeos.zip")
                else:
                    original = {name: self.runtime_data(target, name) for name in
                                PACKAGES.required_files(target) - PACKAGES.GENERATED_PACKAGE_FILES}
                    source_files = original
                    source_name = "restunts-amiga.tar.gz"
                    self.assertEqual(PACKAGES.archive_name(target), "restunts-amiga-m68k.tar.gz")
                source = self.source_archive(source_name, source_files)
                archive = self.import_package(target, source)
                files, modes = PACKAGES.archive_contents(archive)
                self.assertEqual(set(files), original.keys() | PACKAGES.GENERATED_PACKAGE_FILES |
                                 {PACKAGES.MANIFEST})
                self.assertEqual(files["recomplauncher.json"],
                                 (PACKAGES.ROOT / "recomplauncher.json").read_bytes())
                for name, content in original.items():
                    self.assertEqual(files[name], content)
                if target == "amiga-m68k":
                    self.assertTrue(modes["restunts"] & stat.S_IXUSR)
                manifest = json.loads(files[PACKAGES.MANIFEST])
                self.assertEqual(manifest["target"], target)
                self.assertEqual(manifest["source_commit"], COMMIT)
                self.assertEqual(manifest["github_run_id"], RUN_ID)
                self.assertEqual(manifest["github_run_attempt"], RUN_ATTEMPT)
                PACKAGES.verify_package(archive, target, COMMIT, RUN_ID, RUN_ATTEMPT)

    def test_imported_platforms_reject_missing_and_unexpected_members(self):
        for target in PORTED_TARGETS:
            if target == "templeos":
                original = {f"{PACKAGES.TEMPLEOS_PREFIX}/{name}": content for name, content in
                            self.templeos_files().items()}
                archive_name = "source-templeos.zip"
                extra = f"{PACKAGES.TEMPLEOS_PREFIX}/MISC.RES"
            else:
                original = {name: self.runtime_data(target, name) for name in
                            PACKAGES.required_files(target) - PACKAGES.GENERATED_PACKAGE_FILES}
                archive_name = "source-amiga.tar.gz"
                extra = "MISC.RES"
            variants = [(name, {key: content for key, content in original.items() if key != name})
                        for name in original]
            variants.append((extra, original | {extra: FILE_DATA}))
            for name, files in variants:
                source = self.source_archive(archive_name, files)
                with self.subTest(target=target, changed=name), self.assertRaises(ValueError):
                    self.import_package(target, source)
                self.assertFalse((self.output / PACKAGES.archive_name(target)).exists())

    def test_imported_platforms_reject_duplicate_symlink_and_unsafe_members(self):
        for target in PORTED_TARGETS:
            if target == "templeos":
                original = {f"{PACKAGES.TEMPLEOS_PREFIX}/{name}": content for name, content in
                            self.templeos_files().items()}
                archive_name = "source-templeos.zip"
                existing = f"{PACKAGES.TEMPLEOS_PREFIX}/{PACKAGES.TEMPLEOS_ISO}"
            else:
                original = {name: self.runtime_data(target, name) for name in
                            PACKAGES.required_files(target) - PACKAGES.GENERATED_PACKAGE_FILES}
                archive_name = "source-amiga.tar.gz"
                existing = "restunts"
            for name, mode in ((existing, stat.S_IFREG), (existing, stat.S_IFLNK),
                               ("../outside", stat.S_IFREG), ("/absolute", stat.S_IFREG),
                               ("folder\\file", stat.S_IFREG)):
                files = {key: content for key, content in original.items()
                         if key != existing or mode != stat.S_IFLNK}
                source = self.source_archive(archive_name, files,
                                             (name, mode | PACKAGES.FILE_MODE, FILE_DATA))
                with self.subTest(target=target, name=name, mode=mode), self.assertRaises(ValueError):
                    self.import_package(target, source)
                self.assertFalse((self.output / PACKAGES.archive_name(target)).exists())

    def test_amiga_requires_executable_permission_and_the_exact_car_resources(self):
        target = "amiga-m68k"
        files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        with self.assertRaisesRegex(ValueError, "Missing executable permission: restunts"):
            PACKAGES.validate_contents(target, files, modes)
        modes["restunts"] = PACKAGES.EXECUTABLE_MODE
        PACKAGES.validate_contents(target, files, modes)
        for name in PACKAGES.custom_car_files("cars"):
            with self.subTest(replaced=name), \
                    self.assertRaisesRegex(ValueError, "Custom car resource differs from source"):
                PACKAGES.validate_contents(target, files | {name: FILE_DATA}, modes)

    def test_templeos_inventory_matches_prepared_public_disc(self):
        disc = self.root / "templeos-disc"
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGES.TEMPLEOS["PREPARE"]["prepare"](None, disc)
        for name in PACKAGES.TEMPLEOS["INSTALLER_FILES"]:
            shutil.copyfile(TEMPLEOS_TOOLS.parent / "package" / name, disc / name)
        shutil.copyfile(PACKAGES.ROOT / "docs/templeos.md", disc / "README.MD")
        prepared = {path.relative_to(disc).as_posix(): path.read_bytes()
                    for path in disc.rglob("*") if path.is_file()}
        expected = {name: source.read_bytes() for name, source in
                    PACKAGES.templeos_disc_sources().items()}
        self.assertEqual(expected.keys(), prepared.keys())
        for name, content in expected.items():
            with self.subTest(file=name):
                self.assertEqual(content, prepared[name])

    def test_templeos_package_checksums_and_source_inventories_cannot_be_substituted(self):
        original = self.templeos_files()
        PACKAGES.validate_templeos_package(original)
        for name in original:
            with self.subTest(missing=name), self.assertRaises(ValueError):
                PACKAGES.validate_templeos_package({key: content for key, content in original.items()
                                                    if key != name})
        with self.assertRaises(ValueError):
            PACKAGES.validate_templeos_package(original | {"MISC.RES": FILE_DATA})
        for name in ("README.MD", "DATA_CD_TOOL/MAKE_DATA_CD.PY", "DATA_CD_TOOL/LEGACY.HH",
                     "DATA_CD_TOOL/IMPORT.HC", "DATA_CD_TOOL/VERIFY.HH", "CONTENTS.TXT"):
            changed = original | {name: FILE_DATA}
            changed["SHA256SUMS.TXT"] = self.templeos_checksums(
                {key: content for key, content in changed.items() if key != "SHA256SUMS.TXT"})
            with self.subTest(replaced=name), self.assertRaises(ValueError):
                PACKAGES.validate_templeos_package(changed)
        checksums = original["SHA256SUMS.TXT"]
        first_line = checksums.splitlines(keepends=True)[0]
        for content in (FILE_DATA, checksums + first_line, checksums.replace(first_line, b""),
                        b"0" * len(checksums)):
            with self.subTest(checksums=content), self.assertRaises(ValueError):
                PACKAGES.validate_templeos_package(original | {"SHA256SUMS.TXT": content})

    def test_templeos_disc_rejects_changed_missing_and_additional_nested_files(self):
        sources = PACKAGES.templeos_disc_sources()
        changed_names = ("INSTALL.HC", "PORT/CARS/CARTERR.RES", "PORT/LOAD.HC",
                         "PORT/TRACKS/README.TXT")
        for name in changed_names:
            for files in (self.templeos_files({name: FILE_DATA}), self.templeos_files(missing=(name,))):
                with self.subTest(changed=name), self.assertRaises(ValueError):
                    PACKAGES.validate_templeos_package(files)
        for name in ("PORT/CARS/MISC.RES", "PRIVATE.TXT", "PORT/EXTRA.HC"):
            with self.subTest(extra=name), self.assertRaises(ValueError):
                PACKAGES.validate_templeos_package(self.templeos_files({name: FILE_DATA}))
        for name in ("PORT/LOAD.HC", "PORT/TRACKS/README.TXT"):
            changed = self.templeos_files({name: FILE_DATA})
            contents = {key: source.read_bytes() for key, source in sources.items()} | {name: FILE_DATA}
            changed["CONTENTS.TXT"] = self.templeos_checksums(contents)
            changed["SHA256SUMS.TXT"] = self.templeos_checksums(
                {key: content for key, content in changed.items() if key != "SHA256SUMS.TXT"})
            with self.subTest(rehashed=name), self.assertRaises(ValueError):
                PACKAGES.validate_templeos_package(changed)

    def test_templeos_disc_rejects_unsafe_duplicates_cycles_and_invalid_extents(self):
        original = self.templeos_iso_data()
        sector_bytes = TEMPLEOS_FORMAT["SECTOR_BYTES"]
        record = PACKAGES.TEMPLEOS["DIRECTORY_RECORD"]
        boot = TEMPLEOS_FORMAT["REDSEA_OFFSET"] * sector_bytes
        _, _, root, _, _ = PACKAGES.TEMPLEOS["BOOT_FIELDS"].unpack_from(
            original, boot + TEMPLEOS_FORMAT["BOOT_FIELDS_OFFSET"])
        first = (root * sector_bytes +
                 record.size * PACKAGES.TEMPLEOS["DIRECTORY_METADATA_RECORDS"])
        second = first + record.size
        attributes, name, cluster, size, date = record.unpack_from(original, first)
        root_attributes, root_name, root_cluster, root_size, root_date = record.unpack_from(
            original, root * sector_bytes)
        replacements = {
            "unsafe name": (first, record.pack(attributes, b"../ESCAPE", cluster, size, date)),
            "duplicate name": (second, original[first:first + record.size]),
            "invalid extent": (first, record.pack(attributes, name, len(original) // sector_bytes,
                                                  size, date)),
            "directory cycle": (first, record.pack(root_attributes, b"LOOP", root_cluster,
                                                    root_size, root_date)),
            "noncontiguous file": (first, record.pack(
                attributes & ~TEMPLEOS_FORMAT["ATTR_CONTIGUOUS"], name, cluster, size, date)),
        }
        for case, (offset, replacement) in replacements.items():
            image = bytearray(original)
            image[offset:offset + len(replacement)] = replacement
            with self.subTest(case=case), self.assertRaises(ValueError):
                PACKAGES.TEMPLEOS["redsea_contents"](image)
        for image in (FILE_DATA, original[:-1]):
            with self.subTest(truncated=len(image)), self.assertRaises(ValueError):
                PACKAGES.TEMPLEOS["redsea_contents"](image)

    def test_appimage_archive_retains_complete_runtime_and_rebuild_kit(self):
        for target, architecture in PACKAGES.APPIMAGE_TARGETS.items():
            with self.subTest(target=target):
                archive = self.create(target)
                files, modes = PACKAGES.archive_contents(archive)
                native_target = "linux-arm32" if architecture == "armv7" else f"linux-{architecture}"
                self.assertEqual(set(files) - {PACKAGES.MANIFEST},
                                 PACKAGES.required_files(native_target) | {PACKAGES.APPIMAGE})
                self.assertEqual(files[PACKAGES.APPIMAGE], self.runtime_data(target, PACKAGES.APPIMAGE))
                self.assertTrue(modes[PACKAGES.APPIMAGE] & stat.S_IXUSR)
                instructions = files[PACKAGES.README].decode("utf-8")
                self.assertIn("bin/restunts.AppImage --data-dir", instructions)
                self.assertIn("--appimage-extract", instructions)
                self.assertIn(PACKAGES.APPIMAGE_BASELINES[architecture], instructions)
                if architecture == "armv7":
                    self.assertIn("Pi 1 and the original Pi Zero use ARMv6", instructions)
                elif architecture == "arm64":
                    self.assertIn("Wheezy had no ARM64 release", instructions)
                if target.endswith("-no-sse2"):
                    self.assertIn("without SSE2", instructions)

    def test_appimage_requires_native_architecture_type2_magic_and_execute_permission(self):
        for target, architecture in PACKAGES.APPIMAGE_TARGETS.items():
            with self.subTest(target=target):
                elf_class, machine = PACKAGES.ELF_ARCHITECTURES[architecture]
                files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
                modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
                PACKAGES.validate_contents(target, files, modes)
                with self.assertRaisesRegex(ValueError, "missing packaged files.*restunts.AppImage"):
                    PACKAGES.validate_contents(target, {name: data for name, data in files.items()
                                                       if name != PACKAGES.APPIMAGE}, modes)
                with self.assertRaisesRegex(ValueError, "Missing executable permission.*restunts.AppImage"):
                    PACKAGES.validate_contents(target, files, {**modes, PACKAGES.APPIMAGE: PACKAGES.FILE_MODE})
                wrong_magic = bytearray(files[PACKAGES.APPIMAGE])
                wrong_magic[PACKAGES.APPIMAGE_MAGIC_OFFSET + 2] = 1
                with self.assertRaisesRegex(ValueError, "Type-2 AppImage"):
                    PACKAGES.validate_contents(target, {**files, PACKAGES.APPIMAGE: wrong_magic}, modes)
                wrong_architectures = set(PACKAGES.ELF_ARCHITECTURES.values()) - {(elf_class, machine)}
                for name in PACKAGES.ELF_FILES | {PACKAGES.APPIMAGE}:
                    for content in (FILE_DATA, *(self.elf_data(*wrong)
                                                for wrong in sorted(wrong_architectures))):
                        with self.subTest(name=name, content=content), self.assertRaisesRegex(ValueError, "ELF"):
                            PACKAGES.validate_contents(target, {**files, name: content}, modes)

    def test_elf_archives_include_native_runtime_and_platform_instructions(self):
        for target, platform in ELF_TARGETS.items():
            with self.subTest(target=target):
                archive = self.create(target)
                self.assertEqual(archive.name, f"restunts-{target}.tar.gz")
                files, modes = PACKAGES.archive_contents(archive)
                for executable in PACKAGES.NATIVE_EXECUTABLES:
                    name = f"bin/{executable}"
                    self.assertEqual(files[name], self.runtime_data(target, name))
                    self.assertTrue(modes[name] & stat.S_IXUSR)
                for required in ("lib/libnuked-opl2.so", "share/restunts/nuked-opl2-lite/opl2.c",
                                 "share/licenses/restunts/Nuked-OPL2-LICENSE",
                                 "bin/opponents/game/opp6.png", "bin/opponents/game/opp7.png",
                                 "bin/skyboxes/sky4-3.png",
                                 "bin/menus/main.png", "bin/menus/showroom.png",
                                 "bin/menus/opponent.png"):
                    self.assertIn(required, files)
                self.assertIn(platform, files[PACKAGES.README].decode("utf-8"))
                if target in BSD32_BASELINES:
                    self.assertIn("Runtime baseline: " + BSD32_BASELINES[target],
                                  files[PACKAGES.README].decode("utf-8"))
                if target.startswith("haiku-"):
                    self.assertIn("share/docs/restunts/haiku.md", files)
                    self.assertIn("share/docs/restunts/haiku.md", files[PACKAGES.README].decode("utf-8"))

    def test_elf_executables_must_have_execute_permission(self):
        for target in ELF_TARGETS:
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.FILE_MODE for name in files}
            for executable in PACKAGES.NATIVE_EXECUTABLES:
                modes[f"bin/{executable}"] = PACKAGES.EXECUTABLE_MODE
            PACKAGES.validate_contents(target, files, modes)
            for executable in PACKAGES.NATIVE_EXECUTABLES:
                name = f"bin/{executable}"
                with self.subTest(target=target, executable=executable), \
                        self.assertRaisesRegex(ValueError, f"Missing executable permission: {name}"):
                    PACKAGES.validate_contents(target, files, {**modes, name: PACKAGES.FILE_MODE})

    def test_bsd_armv7_archives_reject_soft_float_and_wrong_eabi_in_every_binary(self):
        for target in BSD_ARMV7_BASELINES:
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            PACKAGES.validate_contents(target, files, modes)
            for name in PACKAGES.ELF_FILES:
                for flags in (0, ARM_EABI_4_HARD_FLOAT, ARM_EABI_5_UNSPECIFIED_FLOAT,
                              ARM_EABI_5_SOFT_FLOAT, ARM_EABI_5_CONFLICTING_FLOAT):
                    replacement = self.elf_data(PACKAGES.ELF_CLASS_32, PACKAGES.ELF_MACHINE_ARM,
                                                flags=flags)
                    with self.subTest(target=target, file=name, flags=hex(flags)), \
                            self.assertRaisesRegex(ValueError, "ARM EABI or hard-float"):
                        PACKAGES.validate_contents(target, files | {name: replacement}, modes)

    def test_genghost_uses_desktop_executables_and_android_apks(self):
        for target in PACKAGES.TARGETS:
            with self.subTest(target=target):
                files = PACKAGES.required_files(target)
                if target.startswith("dos") or target in PACKAGES.BROWSER_TARGETS | PORTED_TARGETS:
                    self.assertFalse(any("genghost" in name for name in files))
                elif target in PACKAGES.ANDROID_TARGETS:
                    self.assertIn(PACKAGES.ANDROID_GENGHOST_APK, files)
                    self.assertIn("share/docs/restunts/genghost.md", files)
                    self.assertIn("share/docs/restunts/genghost-android.md", files)
                    self.assertNotIn("bin/genghost", files)
                    self.assertNotIn("bin/genghost.exe", files)
                    self.assertNotIn("bin/genghost-gui", files)
                    self.assertNotIn("bin/genghost-gui.exe", files)
                else:
                    generator = "bin/genghost.exe" if target.startswith("windows") else "bin/genghost"
                    self.assertIn(generator, files)
                    generator_gui = generator.replace("genghost", "genghost-gui")
                    self.assertIn(generator_gui, files)
                    self.assertIn(generator_gui, PACKAGES.readme(target, COMMIT).decode("utf-8"))
                    self.assertIn("share/docs/restunts/genghost.md", files)
                    self.assertIn(generator, PACKAGES.readme(target, COMMIT).decode("utf-8"))

    def test_desktop_packages_require_genghost_and_its_guide(self):
        files = {name: self.runtime_data("windows-x64", name) for name in PACKAGES.required_files("windows-x64")}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        for missing in ("bin/genghost.exe", "bin/genghost-gui.exe", "share/docs/restunts/genghost.md",
                        *(f"share/licenses/gcc-runtime/{name}" for name in
                          PACKAGES.GCC_RUNTIME_NOTICES)):
            incomplete = files.copy()
            incomplete.pop(missing)
            with self.subTest(missing=missing), self.assertRaisesRegex(ValueError, "missing packaged"):
                PACKAGES.validate_contents("windows-x64", incomplete, modes)

    def test_windows_gui_audits_reject_stale_failed_or_wrong_policy_results(self):
        for target in ("windows-x86", "windows-x86-no-sse2"):
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.FILE_MODE for name in files}
            for executable in PACKAGES.WINDOWS_AUDITED_EXECUTABLES:
                audit_name = f"share/restunts/{executable}-audit.json"
                audit = json.loads(files[audit_name])
                for replacement in ({"passed": False}, {"problems": ["Vista API"]},
                                    {"sha256": "0" * 64},
                                    {"forbid_simd": not target.endswith("-no-sse2")}):
                    changed = {**files, audit_name: json.dumps({**audit, **replacement}).encode()}
                    with self.subTest(target=target, executable=executable, replacement=replacement), \
                            self.assertRaisesRegex(ValueError, executable):
                        PACKAGES.validate_contents(target, changed, modes)
                with self.subTest(target=target, executable=executable), \
                        self.assertRaisesRegex(ValueError, "differs from its compatibility audit"):
                    PACKAGES.validate_contents(target, {**files, f"bin/{executable}.exe": b"changed"}, modes)

    def test_desktop_generator_entries_and_macos_bundle_are_required(self):
        for target in PACKAGES.TARGETS:
            files = PACKAGES.required_files(target)
            if target.startswith("linux") or target in PACKAGES.BSD_TARGETS:
                self.assertIn("share/applications/genghost.desktop", files)
            if target == "macos-universal":
                self.assertIn(PACKAGES.MACOS_GENGHOST_GUI, files)
                self.assertIn("Genghost.app/Contents/Info.plist", files)
                archive = self.create(target)
                self.assertEqual(archive.name, "restunts-macos-universal.zip")
                _, modes = PACKAGES.archive_contents(archive)
                self.assertTrue(modes[PACKAGES.MACOS_LAUNCHER] & stat.S_IXUSR)
                self.assertTrue(modes[PACKAGES.MACOS_GENGHOST_GUI] & stat.S_IXUSR)

    def test_elf_archives_reject_wrong_or_missing_elf_architecture(self):
        for target in ELF_TARGETS:
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            for name in PACKAGES.ELF_FILES:
                wrong_class = bytearray(files[name])
                elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
                wrong_class[PACKAGES.ELF_CLASS_OFFSET] = (
                    PACKAGES.ELF_CLASS_32 if elf_class == PACKAGES.ELF_CLASS_64 else PACKAGES.ELF_CLASS_64)
                wrong_machine = bytearray(files[name])
                other_machine = (PACKAGES.ELF_MACHINE_X86 if machine != PACKAGES.ELF_MACHINE_X86
                                 else PACKAGES.ELF_MACHINE_X64)
                struct.pack_into("<H", wrong_machine, PACKAGES.ELF_MACHINE_OFFSET, other_machine)
                for content in (FILE_DATA, files[name][:PACKAGES.ELF_MACHINE_OFFSET],
                                wrong_class, wrong_machine):
                    with self.subTest(target=target, name=name, content=content), \
                            self.assertRaisesRegex(ValueError, "ELF"):
                        PACKAGES.validate_contents(target, {**files, name: content}, modes)

    def test_complete_release_requires_every_elf_and_imported_platform_archive(self):
        for target in PACKAGES.TARGETS:
            self.create(target)
        arguments = argparse.Namespace(directory=self.output, commit=COMMIT, all=True,
                                       run_id=RUN_ID, run_attempt=RUN_ATTEMPT)
        for target in ELF_TARGETS.keys() | PORTED_TARGETS:
            archive = self.output / PACKAGES.archive_name(target)
            saved = self.root / archive.name
            archive.rename(saved)
            try:
                with self.subTest(target=target), \
                        self.assertRaisesRegex(ValueError, f"missing=.*{archive.name}"):
                    PACKAGES.verify_directory(arguments)
            finally:
                saved.rename(archive)

    def test_android_archives_include_installable_apk_sources_and_import_instructions(self):
        for target, abi in PACKAGES.ANDROID_TARGETS.items():
            with self.subTest(target=target):
                archive = self.create(target)
                self.assertEqual(archive.name, f"restunts-{target}.zip")
                files, _ = PACKAGES.archive_contents(archive)
                self.assertEqual(files[PACKAGES.ANDROID_APK], self.apk_data(target))
                self.assertEqual(files[PACKAGES.ANDROID_GENGHOST_APK], self.genghost_apk_data(target))
                for name in ("share/docs/restunts/android.md", "share/docs/restunts/genghost.md",
                             "share/docs/restunts/genghost-android.md", "share/licenses/restunts/SDL-LICENSE.txt",
                             "share/licenses/restunts/Nuked-OPL2-LICENSE",
                             "share/restunts/nuked-opl2-lite/opl2.c",
                             "share/restunts/nuked-opl2-lite/nuked-build-info.txt",
                             "share/restunts/nuked-opl2-lite/build-context/CMakeLists.txt"):
                    self.assertIn(name, files)
                self.assertFalse(any(name.startswith(("bin/music/", "bin/menus/", "bin/opponents/"))
                                     for name in files))
                instructions = files[PACKAGES.README].decode("utf-8")
                minimum = "Android 5.0 (API 21)"
                for detail in (abi, minimum, "landscape", "bin/restunts.apk", "bin/genghost.apk",
                               "share/docs/restunts/genghost.md", "share/docs/restunts/genghost-android.md",
                               "Choose game folder",
                               "Import Stunts ZIP", "exact destination folder",
                               "selected public folder", "private working cache",
                               "tracks, replays and screenshots", "persistent release signing key",
                               "PR/local debug APKs use debug keys", "same signing key",
                               "Folders selected through the system picker survive",
                               "TV fallback media folder", "is deleted on uninstall",
                               "Back up those files outside it beforehand",
                               "unexported pending writes", "share/docs/restunts/android.md"):
                    self.assertIn(detail, instructions)
                for obsolete in ("This development APK", "Import Stunts folder",
                                 "removes imported game files and saves"):
                    self.assertNotIn(obsolete, instructions)
                if target == "android-armv7":
                    self.assertIn("Samsung Galaxy S5 SM-G900F running Android 5.0 or newer", instructions)

    def test_android_minimum_sdk_and_launcher_resources_match_each_target(self):
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target):
                self.assertEqual(PACKAGES.android_minimum_sdk(target), 21)
                with self.assertRaisesRegex(ValueError, "missing APK members.*mipmap-anydpi-v21"):
                    PACKAGES.validate_android_apk(target, self.apk_data(
                        target, missing=(PACKAGES.ANDROID_FALLBACK_ICON,)))
                PACKAGES.validate_android_apk(target, self.apk_data(target))
        settings = self.root / "toolchain.properties"
        with mock.patch.object(PACKAGES, "ANDROID_TOOLCHAIN_PROPERTIES", settings):
            for contents in ("ANDROID_MIN_SDK=28\n", "ANDROID_ARMV7_MIN_SDK=invalid\n"):
                settings.write_text(contents, encoding="utf-8")
                with self.subTest(contents=contents), self.assertRaisesRegex(ValueError, "toolchain property"):
                    PACKAGES.android_minimum_sdk("android-armv7")
            settings.write_text("ANDROID_ARMV7_MIN_SDK=19\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Unsupported Android package minimum API"):
                PACKAGES.android_minimum_sdk("android-armv7")

    def test_android_game_apks_accept_the_complete_bundled_asset_inventory(self):
        assets = PACKAGES.ROOT / "assets"
        for target in PACKAGES.ANDROID_TARGETS:
            bundled = {path.relative_to(PACKAGES.ROOT).as_posix(): self.runtime_data(
                target, path.relative_to(PACKAGES.ROOT).as_posix())
                for path in assets.rglob("*")
                if path.is_file() and path.relative_to(assets).parts[0] != "cars"}
            bundled.update({f"assets/cars/{name}": content
                            for name, content in self.bundled_car_archives().items()})
            with self.subTest(target=target):
                PACKAGES.validate_android_apk(target, self.apk_data(target, bundled))

    def test_android_game_track_readme_is_required_and_matches_source(self):
        name = "assets/tracks/README.TXT"
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target, missing=name), \
                    self.assertRaisesRegex(ValueError, "missing APK members"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, missing=(name,)))
            with self.subTest(target=target, changed=name), \
                    self.assertRaisesRegex(ValueError, "tracks README differs from source"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, {name: FILE_DATA}))
            for extra in ("assets/tracks/OTHER.TXT", "assets/tracks/readme.txt",
                          "assets/tracks/DEFAULT.TRK", "assets/tracks/private.CSTRK"):
                with self.subTest(target=target, extra=extra), self.assertRaises(ValueError):
                    PACKAGES.validate_android_apk(target, self.apk_data(target, {extra: FILE_DATA}))

    def test_android_apks_require_exact_abi_and_all_shared_libraries(self):
        for target, abi in PACKAGES.ANDROID_TARGETS.items():
            with self.subTest(target=target):
                PACKAGES.validate_android_apk(target, self.apk_data(target))
            other = next(other for other in PACKAGES.ANDROID_TARGETS if other != target)
            with self.subTest(target=target, error="other ABI"), \
                    self.assertRaisesRegex(ValueError, "Unexpected Android ABI"):
                PACKAGES.validate_android_apk(target, self.apk_data(other))
            for name in PACKAGES.ANDROID_LIBRARIES:
                member = f"lib/{abi}/{name}"
                with self.subTest(target=target, missing=member), \
                        self.assertRaisesRegex(ValueError, "missing APK members"):
                    PACKAGES.validate_android_apk(target, self.apk_data(target, missing=(member,)))
            extra = f"lib/{PACKAGES.ANDROID_TARGETS[other]}/libmain.so"
            with self.subTest(target=target, extra=extra), \
                    self.assertRaisesRegex(ValueError, "Unexpected Android ABI"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, {extra: FILE_DATA}))
            with self.subTest(target=target, error="extra library"), \
                    self.assertRaisesRegex(ValueError, "Unexpected Android ABI or native library"):
                PACKAGES.validate_android_apk(target, self.apk_data(target, {f"lib/{abi}/other.so": FILE_DATA}))

    def test_android_apks_reject_wrong_elf_headers_missing_assets_and_original_game_data(self):
        for target, abi in PACKAGES.ANDROID_TARGETS.items():
            elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
            other_class = PACKAGES.ELF_CLASS_64 if elf_class == PACKAGES.ELF_CLASS_32 else PACKAGES.ELF_CLASS_32
            for library in PACKAGES.ANDROID_LIBRARIES:
                name = f"lib/{abi}/{library}"
                for content in (FILE_DATA, self.elf_data(elf_class, PACKAGES.ELF_MACHINE_X86, shared=True),
                                self.elf_data(other_class, machine, shared=True),
                                self.elf_data(elf_class, machine)):
                    with self.subTest(target=target, library=library, content=content), \
                            self.assertRaisesRegex(ValueError, "ELF"):
                        PACKAGES.validate_android_apk(target, self.apk_data(target, {name: content}))
            for missing in ("AndroidManifest.xml", "classes.dex", "res/drawable/tv_banner.xml",
                            "resources.arsc", "assets/licenses/Nuked-OPL2-LICENSE.txt",
                            "assets/skyboxes/city-sce2.png", "assets/menus/main.png",
                            "assets/opponents/game/opp6.png", "assets/opponents/game/opp7.png"):
                with self.subTest(target=target, missing=missing), \
                        self.assertRaisesRegex(ValueError, "missing APK members"):
                    PACKAGES.validate_android_apk(target, self.apk_data(target, missing=(missing,)))
            for extra in ("assets/MISC.RES", "assets/game/FONTDEF.FNT", "assets/data.zip",
                          "assets/DEFAULT.P3S", "stunts/notice.txt", "assets/private.dat"):
                with self.subTest(target=target, extra=extra), self.assertRaises(ValueError):
                    PACKAGES.validate_android_apk(target, self.apk_data(target, {extra: FILE_DATA}))

    def test_android_generator_apks_require_both_abis_and_exact_assets(self):
        assets = {"assets/genghost.md", "assets/genghost-android.md", "assets/licenses/SDL-LICENSE.txt",
                  "assets/licenses/Android-NDK-NOTICE.txt",
                  "assets/licenses/Android-NDK-NOTICE.toolchain.txt"}
        assets |= PACKAGES.custom_car_files("assets/cars")
        for target, abi in PACKAGES.ANDROID_TARGETS.items():
            content = self.genghost_apk_data(target)
            with self.subTest(target=target):
                PACKAGES.validate_android_genghost_apk(target, content)
                with zipfile.ZipFile(io.BytesIO(content)) as apk:
                    self.assertEqual({name for name in apk.namelist() if name.startswith("assets/")}, assets)
                    self.assertEqual({name for name in apk.namelist() if name.startswith("lib/")},
                                     {f"lib/{abi}/libgenghost_exec.so"})
            for missing in assets | {"AndroidManifest.xml", "classes.dex", "resources.arsc",
                                     "res/drawable/ic_genghost.xml", f"lib/{abi}/libgenghost_exec.so"}:
                with self.subTest(target=target, missing=missing), \
                        self.assertRaisesRegex(ValueError, "missing generator APK members"):
                    PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(
                        target, missing=(missing,)))
            other = next(other for other in PACKAGES.ANDROID_TARGETS if other != target)
            with self.subTest(target=target, wrong_abi=True), \
                    self.assertRaisesRegex(ValueError, "Unexpected Android ABI"):
                PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(other))
            for extra in (f"lib/{abi}/libmain.so", f"lib/{abi}/genghost",
                          f"lib/{PACKAGES.ANDROID_TARGETS[other]}/libgenghost_exec.so",
                          "bin/genghost", "assets/MISC.RES", "assets/game/FONTDEF.FNT",
                          "assets/tracks/README.TXT",
                          "assets/data.zip", "assets/private.dat", "assets/music/titl.ogg",
                          "assets/licenses/Nuked-OPL2-LICENSE.txt", "stunts/notice.txt"):
                with self.subTest(target=target, extra=extra), self.assertRaises(ValueError):
                    PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(
                        target, {extra: FILE_DATA}))

    def test_android_generator_apks_require_complete_pie_executables(self):
        for target, abi in PACKAGES.ANDROID_TARGETS.items():
            elf_class, machine = PACKAGES.ELF_ARCHITECTURES[target.split("-")[1]]
            other_class = PACKAGES.ELF_CLASS_64 if elf_class == PACKAGES.ELF_CLASS_32 else PACKAGES.ELF_CLASS_32
            word = "<I" if elf_class == PACKAGES.ELF_CLASS_32 else "<Q"
            valid = self.pie_data(target)
            nonpie = bytearray(valid)
            struct.pack_into("<H", nonpie, PACKAGES.ELF_TYPE_OFFSET, 2)  # ET_EXEC
            zero_entry = bytearray(valid)
            struct.pack_into(word, zero_entry, 24, 0)
            no_interpreter = bytearray(valid)
            struct.pack_into("<I", no_interpreter, PACKAGES.ELF_HEADER_SIZES[elf_class], 1)  # PT_LOAD
            wrong_table = bytearray(valid)
            struct.pack_into(word, wrong_table, 28 if elf_class == PACKAGES.ELF_CLASS_32 else 32,
                             len(valid))
            wrong_phsize = bytearray(valid)
            struct.pack_into("<H", wrong_phsize, 42 if elf_class == PACKAGES.ELF_CLASS_32 else 54, 1)
            cases = (FILE_DATA, valid[:PACKAGES.ELF_HEADER_SIZES[elf_class] - 1],
                     valid[:PACKAGES.ELF_HEADER_SIZES[elf_class] + 2], valid[:-1],
                     self.elf_data(other_class, machine, shared=True),
                     self.elf_data(elf_class, PACKAGES.ELF_MACHINE_X86, shared=True),
                     self.elf_data(elf_class, machine, shared=True), nonpie, zero_entry,
                     no_interpreter, wrong_table, wrong_phsize,
                     self.pie_data(target, b"/system/bin/wrong-linker\0"),
                     self.pie_data(target, b"/system/bin/linker64\0" if elf_class == PACKAGES.ELF_CLASS_32
                                   else b"/system/bin/linker\0"))
            for index, content in enumerate(cases):
                with self.subTest(target=target, case=index), self.assertRaisesRegex(ValueError, "ELF"):
                    PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(
                        target, {f"lib/{abi}/libgenghost_exec.so": content}))

    def test_android_generator_apks_enforce_member_integrity_and_metadata(self):
        for target in PACKAGES.ANDROID_TARGETS:
            signatures = {"META-INF/MANIFEST.MF": FILE_DATA, "META-INF/CERT.SF": FILE_DATA,
                          "META-INF/CERT.RSA": FILE_DATA,
                          "META-INF/version-control-info.textproto": FILE_DATA,
                          "META-INF/com/android/build/gradle/app-metadata.properties": FILE_DATA}
            PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(target, signatures))
            for name in ("assets/release.jks", "META-INF/signing.properties", "META-INF/other.textproto",
                         "res/drawable/ic_launcher_foreground.xml"):
                with self.subTest(target=target, unexpected=name), self.assertRaisesRegex(ValueError, "Unexpected APK"):
                    PACKAGES.validate_android_genghost_apk(target, self.genghost_apk_data(target, {name: FILE_DATA}))
            for name, mode, message in (("../outside.txt", stat.S_IFREG, "Unsafe"),
                                       ("assets/genghost.md", stat.S_IFREG, "Duplicate APK"),
                                       ("assets/genghost.md", stat.S_IFLNK, "Unsupported APK")):
                missing = (name,) if mode == stat.S_IFLNK else ()
                output = io.BytesIO(self.genghost_apk_data(target, missing=missing))
                with zipfile.ZipFile(output, "a") as apk:
                    entry = zipfile.ZipInfo(name)
                    entry.external_attr = (mode | PACKAGES.FILE_MODE) << 16
                    with contextlib.redirect_stderr(io.StringIO()):
                        apk.writestr(entry, FILE_DATA)
                with self.subTest(target=target, name=name, mode=mode), self.assertRaisesRegex(ValueError, message):
                    PACKAGES.validate_android_genghost_apk(target, output.getvalue())

    def test_android_apks_allow_unit_artwork_provenance(self):
        name = "assets/opponents/game/unit-manifest.json"
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target):
                PACKAGES.validate_android_apk(target, self.apk_data(target, {name: b"{}\n"}))
        self.assertIn("bin/opponent/game/opp7.png", PACKAGES.required_files("dos32"))
        for target in ("dos16", "amiga-m68k", "templeos"):
            with self.subTest(target=target):
                self.assertFalse(any("opp7.png" in name for name in PACKAGES.required_files(target)))

    def test_android_apks_allow_only_named_gradle_version_control_metadata(self):
        metadata = {"META-INF/version-control-info.textproto":
                    b"generate_error_reason: NO_SUPPORTED_VCS_FOUND\n"}
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target):
                content = self.apk_data(target, metadata)
                PACKAGES.validate_android_apk(target, content)
                self.create(target, {PACKAGES.ANDROID_APK: content})
            for name in ("META-INF/version-control-info.txt", "META-INF/other.textproto",
                         "META-INF/version-control-info.textproto.bak",
                         "assets/version-control-info.textproto"):
                with self.subTest(target=target, unexpected=name), \
                        self.assertRaisesRegex(ValueError, "Unexpected APK"):
                    PACKAGES.validate_android_apk(target, self.apk_data(target, {name: FILE_DATA}))

    def test_android_packages_reject_signing_credentials_but_allow_public_signatures(self):
        credentials = ("release.jks", "release.keystore", "release.p12", "signing-key.pem",
                       "keystore.base64", "signing.properties")
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target, public_signatures=True):
                signatures = {"META-INF/MANIFEST.MF": FILE_DATA,
                              "META-INF/RESTUNTS.SF": FILE_DATA,
                              "META-INF/RESTUNTS.RSA": FILE_DATA}
                PACKAGES.validate_android_apk(target, self.apk_data(target, signatures))
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.FILE_MODE for name in files}
            for credential in credentials:
                for prefix in ("", "assets/", "assets/licenses/", "META-INF/", "res/raw/"):
                    name = prefix + credential
                    with self.subTest(target=target, apk_member=name), \
                            self.assertRaisesRegex(ValueError, "Unexpected APK"):
                        PACKAGES.validate_android_apk(target, self.apk_data(target, {name: FILE_DATA}))
                for prefix in ("", "share/licenses/restunts/", "share/restunts/nuked-opl2-lite/"):
                    name = prefix + credential
                    with self.subTest(target=target, package_member=name), \
                            self.assertRaisesRegex(ValueError, "Unexpected package file"):
                        PACKAGES.validate_contents(target, files | {name: FILE_DATA},
                                                   modes | {name: PACKAGES.FILE_MODE})

    def test_android_apks_reject_duplicate_members_symlinks_and_unsafe_paths(self):
        target = "android-armv7"
        for name, mode, message in (("../outside.txt", stat.S_IFREG, "Unsafe"),
                                    ("assets/menus/main.png", stat.S_IFREG, "Duplicate APK"),
                                    ("assets/menus/main.png", stat.S_IFLNK, "Unsupported APK")):
            missing = (name,) if mode == stat.S_IFLNK else ()
            output = io.BytesIO(self.apk_data(target, missing=missing))
            with zipfile.ZipFile(output, "a") as apk:
                entry = zipfile.ZipInfo(name)
                entry.external_attr = (mode | PACKAGES.FILE_MODE) << 16
                with contextlib.redirect_stderr(io.StringIO()):
                    apk.writestr(entry, FILE_DATA)
            with self.subTest(name=name, mode=mode), self.assertRaisesRegex(ValueError, message):
                PACKAGES.validate_android_apk(target, output.getvalue())

    def test_android_optional_source_music_is_required_inside_apk_only(self):
        source = self.root / "android-source"
        self.copy_bundled_sources(source)
        with mock.patch.object(PACKAGES, "ROOT", source):
            baseline = {target: self.apk_data(target) for target in PACKAGES.ANDROID_TARGETS}
            for track in PACKAGES.MUSIC_TRACKS:
                path = source / "assets/music" / f"{track}.ogg"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"OggS Android music fixture " + track.encode("ascii"))
            audio = {f"assets/music/{track}.ogg":
                     (source / "assets/music" / f"{track}.ogg").read_bytes()
                     for track in PACKAGES.MUSIC_TRACKS}
            for target in PACKAGES.ANDROID_TARGETS:
                with self.subTest(target=target):
                    self.assertEqual(PACKAGES.optional_music_files(target), set())
                    with self.assertRaisesRegex(ValueError, "missing APK members.*assets/music"):
                        PACKAGES.validate_android_apk(target, baseline[target])
                    content = self.apk_data(target, audio)
                    PACKAGES.validate_android_apk(target, content)
                    archive = self.create(target, {PACKAGES.ANDROID_APK: content})
                    files, _ = PACKAGES.archive_contents(archive)
                    with zipfile.ZipFile(io.BytesIO(files[PACKAGES.ANDROID_APK])) as apk:
                        for name, music in audio.items():
                            self.assertEqual(apk.read(name), music)

    def test_android_docs_sources_licenses_and_apk_manifest_are_required(self):
        target = "android-armv7"
        files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        for missing in (PACKAGES.ANDROID_APK, PACKAGES.ANDROID_GENGHOST_APK,
                        "share/docs/restunts/android.md", "share/docs/restunts/genghost.md",
                        "share/docs/restunts/genghost-android.md",
                        "share/restunts/nuked-opl2-lite/opl2.c",
                        "share/restunts/nuked-opl2-lite/build-context/CMakeLists.txt",
                        "share/licenses/restunts/SDL-LICENSE.txt",
                        "share/licenses/restunts/Nuked-OPL2-LICENSE"):
            incomplete = files.copy()
            incomplete.pop(missing)
            with self.subTest(missing=missing), self.assertRaisesRegex(ValueError, "missing packaged files"):
                PACKAGES.validate_contents(target, incomplete, modes)
        archive = self.create(target)
        packaged, permissions = PACKAGES.archive_contents(archive)
        packaged[PACKAGES.ANDROID_APK] = self.apk_data(target, {"classes.dex": b"changed application"})
        with zipfile.ZipFile(archive, "w") as output:
            for name, content in packaged.items():
                entry = zipfile.ZipInfo(name)
                entry.external_attr = (stat.S_IFREG | permissions[name]) << 16
                output.writestr(entry, content)
        self.checksum(archive)
        with self.assertRaisesRegex(ValueError, "File differs from manifest: bin/restunts.apk"):
            PACKAGES.verify_package(archive, target, COMMIT)

    def test_complete_release_requires_both_android_archives(self):
        for target in PACKAGES.TARGETS:
            self.create(target)
        arguments = argparse.Namespace(directory=self.output, commit=COMMIT, all=True,
                                       run_id=RUN_ID, run_attempt=RUN_ATTEMPT)
        for target in PACKAGES.ANDROID_TARGETS:
            archive = self.output / PACKAGES.archive_name(target)
            saved = self.root / archive.name
            archive.rename(saved)
            try:
                with self.subTest(target=target), \
                        self.assertRaisesRegex(ValueError, f"missing=.*{archive.name}"):
                    PACKAGES.verify_directory(arguments)
            finally:
                saved.rename(archive)

    def test_modified_archive_fails_checksum(self):
        archive = self.create("dos16", run_attempt="1")
        with archive.open("ab") as output:
            output.write(b"modified after upload")
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, RUN_ATTEMPT)

    def test_repackaged_binary_fails_file_manifest_even_with_new_archive_checksum(self):
        archive = self.create("linux-x64", run_attempt="1")
        files, modes = PACKAGES.archive_contents(archive)
        files["bin/restunts"] = b"substituted executable"
        with tarfile.open(archive, "w:gz") as output:
            for name, data in files.items():
                info = tarfile.TarInfo(name)
                info.size = len(data)
                info.mode = modes[name]
                output.addfile(info, io.BytesIO(data))
        self.checksum(archive)
        with self.assertRaisesRegex(ValueError, "File differs from manifest"):
            PACKAGES.verify_package(archive, "linux-x64", COMMIT, RUN_ID, RUN_ATTEMPT)

    def test_wrong_source_run_and_attempt_are_rejected(self):
        archive = self.create("dos16")
        with self.assertRaisesRegex(ValueError, "Wrong source commit"):
            PACKAGES.verify_package(archive, "dos16", OTHER_COMMIT)
        with self.assertRaisesRegex(ValueError, "Wrong workflow run"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, "unrelated-run", RUN_ATTEMPT)
        with self.assertRaisesRegex(ValueError, "Wrong run attempt"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, "1")

    def test_earlier_attempt_still_requires_the_same_commit_and_workflow_run(self):
        archive = self.create("dos16", run_attempt="1")
        with self.assertRaisesRegex(ValueError, "Wrong source commit"):
            PACKAGES.verify_package(archive, "dos16", OTHER_COMMIT, RUN_ID, RUN_ATTEMPT)
        with self.assertRaisesRegex(ValueError, "Wrong workflow run"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, "unrelated-run", RUN_ATTEMPT)

    def test_attempts_are_compared_numerically_and_producer_provenance_is_preserved(self):
        archive = self.create("dos16", run_attempt="9")
        PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, "10")
        files, _ = PACKAGES.archive_contents(archive)
        self.assertEqual(json.loads(files[PACKAGES.MANIFEST])["github_run_attempt"], "9")
        with self.assertRaisesRegex(ValueError, "Wrong run attempt"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, "8")

    def test_attempt_without_workflow_run_requires_an_exact_match(self):
        archive = self.create("dos16")
        PACKAGES.verify_package(archive, "dos16", COMMIT, run_attempt=RUN_ATTEMPT)
        with self.assertRaisesRegex(ValueError, "Wrong run attempt"):
            PACKAGES.verify_package(archive, "dos16", COMMIT, run_attempt="3")

    def test_empty_workflow_run_cannot_authorize_earlier_attempts(self):
        archive = self.create("dos16", run_attempt="1", run_id="")
        for run_id in ("", RUN_ID):
            with self.subTest(run_id=run_id), \
                    self.assertRaisesRegex(ValueError, "Wrong workflow run"):
                PACKAGES.verify_package(archive, "dos16", COMMIT, run_id, RUN_ATTEMPT)

    def test_missing_and_malformed_producer_attempts_are_rejected(self):
        archive = self.create("dos16")
        files, modes = PACKAGES.archive_contents(archive)
        original = json.loads(files[PACKAGES.MANIFEST])
        missing = object()
        attempts = (missing, None, "", "0", "-1", "+1", "01", "1.0", "1e0", " 1", "1\n",
                    "one", "\u0661", 1, 1.0, True, [], {})
        for attempt in attempts:
            manifest = original.copy()
            if attempt is missing:
                manifest.pop("github_run_attempt")
            else:
                manifest["github_run_attempt"] = attempt
            files[PACKAGES.MANIFEST] = json.dumps(manifest).encode()
            with zipfile.ZipFile(archive, "w") as output:
                for name, content in files.items():
                    entry = zipfile.ZipInfo(name, FIXTURE_ZIP_TIMESTAMP)
                    entry.external_attr = (stat.S_IFREG | modes[name]) << 16
                    output.writestr(entry, content)
            self.checksum(archive)
            with self.subTest(attempt=attempt), \
                    self.assertRaisesRegex(ValueError, "Invalid producer run attempt"):
                PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, RUN_ATTEMPT)

    def test_malformed_current_attempts_are_rejected(self):
        archive = self.create("dos16")
        for attempt in ("", "0", "-1", "+2", "02", "2.0", "2e0", " 2", "2\n",
                        "two", "\u0662", 2, 2.0, True, [], {}):
            with self.subTest(attempt=attempt), \
                    self.assertRaisesRegex(ValueError, "Run attempt must be a positive decimal integer"):
                PACKAGES.verify_package(archive, "dos16", COMMIT, RUN_ID, attempt)

    def test_verify_cli_accepts_mixed_attempts_and_rejects_future_attempts(self):
        for target, producer in (("dos16", "1"), ("dos32", RUN_ATTEMPT)):
            self.create(target, run_attempt=producer)
            command = [sys.executable, str(SCRIPT), "verify", "--target", target,
                       "--directory", str(self.output), "--commit", COMMIT,
                       "--run-id", RUN_ID, "--run-attempt", RUN_ATTEMPT]
            result = subprocess.run(command, capture_output=True, text=True)
            with self.subTest(target=target, producer=producer):
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        command[-1] = "1"
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Wrong run attempt", result.stderr)

    def test_original_data_unknown_suffixes_and_other_extra_files_are_rejected(self):
        files = {name: self.runtime_data("dos32", name) for name in PACKAGES.required_files("dos32")}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        for extra in ("bin/MISC.RES", "bin/DEFAULT.P3S", "assets.zip", "unrelated.exe"):
            with self.subTest(extra=extra), self.assertRaises(ValueError):
                PACKAGES.validate_contents("dos32", dict(files, **{extra: FILE_DATA}), modes)

    def test_missing_artwork_library_source_and_license_are_rejected(self):
        files = {name: self.runtime_data("windows-arm64", name) for name in PACKAGES.required_files("windows-arm64")}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        for missing in ("bin/opponents/game/opp6.png", "bin/opponents/game/opp7.png",
                        "bin/skyboxes/sky4-3.png",
                        "bin/menus/main.png", "bin/menus/showroom.png", "bin/menus/opponent.png",
                        "share/docs/restunts/genghost-state-planner.md",
                        "bin/nuked-opl2.dll", "share/restunts/nuked-opl2-lite/opl2.c",
                        "share/licenses/restunts/Nuked-OPL2-LICENSE",
                        "share/licenses/restunts/puff-LICENSE",
                        *(f"share/licenses/llvm-runtime/{name}" for name in
                          PACKAGES.LLVM_RUNTIME_NOTICES)):
            incomplete = files.copy()
            incomplete.pop(missing)
            with self.subTest(missing=missing), self.assertRaisesRegex(ValueError, "missing packaged"):
                PACKAGES.validate_contents("windows-arm64", incomplete, modes)

    def test_dos_runtime_8_3_rule_exempts_only_bundled_tracks(self):
        files = {name: self.runtime_data("dos32", name) for name in PACKAGES.required_files("dos32")}
        modes = {name: PACKAGES.FILE_MODE for name in files}
        PACKAGES.validate_contents("dos32", files, modes)
        for extra in ("bin/opponents/game/opp1.png", "bin/skyboxes/image.long", "bin/with space/a.png",
                      "bin/tracks/unlisted.cstrk", "bin/glacier.cstrk"):
            with self.subTest(extra=extra), self.assertRaisesRegex(ValueError, "8.3 names"):
                PACKAGES.validate_contents("dos32", dict(files, **{extra: FILE_DATA}), modes)

    def test_unsafe_paths_and_links_are_rejected_without_extraction(self):
        for path in ("../outside", "/absolute", "C:/windows.exe", "file:stream",
                     "folder\\file", "a/./b", ".", "bad\nname"):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "Unsafe"):
                PACKAGES.checked_path(path)
        archive = self.root / "link.zip"
        with zipfile.ZipFile(archive, "w") as output:
            entry = zipfile.ZipInfo("symlink")
            entry.external_attr = (stat.S_IFLNK | PACKAGES.EXECUTABLE_MODE) << 16
            output.writestr(entry, "outside")
        with self.assertRaisesRegex(ValueError, "Unsupported ZIP member"):
            PACKAGES.archive_contents(archive)

    def test_browser_requires_relink_objects_and_dos_omits_nuked(self):
        files = {name: self.runtime_data("browser", name) for name in PACKAGES.required_files("browser")}
        for missing in ("share/restunts/wasm-relink/objects/main.c.o",
                        "share/restunts/wasm-relink/data/assets/menus/main.png",
                        "share/restunts/wasm-relink/data/assets/menus/showroom.png",
                        "share/restunts/wasm-relink/data/assets/menus/opponent.png",
                        "share/restunts/wasm-relink/data/assets/opponents/game/opp7.png"):
            incomplete = files.copy()
            incomplete.pop(missing)
            with self.subTest(missing=missing), self.assertRaisesRegex(ValueError, "missing packaged"):
                PACKAGES.validate_contents("browser", incomplete, {})
        for target in ("dos16", "dos32"):
            self.assertFalse(any("nuked" in name for name in PACKAGES.required_files(target)))
            self.assertFalse(any("mt32emu" in name for name in PACKAGES.required_files(target)))

    def test_browser_audio_relink_inputs_are_required_for_each_thread_mode(self):
        prefix = "share/restunts/wasm-relink/audio"
        # Keep this independent of required_files so a missing inventory entry
        # cannot disappear from both the fixture and its validation assertions.
        audio_inputs = {f"{prefix}/{name}" for name in (
            "CMakeLists.txt", "browser_audio.js", "browser_audio_worker.js", "browser_audio_worklet.js",
            "generate-audio-sources.py", "objects/browser_audio_runtime.c.o", "objects/audio_commands.c.o",
            "objects/audio_completions.c.o", "source/browser_audio_runtime.c", "source/audio_commands.c",
            "source/audio_completions.c")}
        serial_archives = {f"{prefix}/lib/{name}" for name in
                           ("librestunts_game.a", "librestunts_webm.a", "libSDL3.a")}
        configuration = "share/restunts/wasm-relink/CMakeLists.txt"
        for threads in ("OFF", "ON"):
            files = {name: self.runtime_data("browser", name) for name in PACKAGES.required_files("browser")}
            files.update({name: FILE_DATA for name in audio_inputs})
            files[configuration] = f"set(RESTUNTS_WASM_THREADS {threads})\n".encode()
            if threads == "ON":
                files.update({name: FILE_DATA for name in serial_archives})
            with self.subTest(threads=threads, complete=True):
                PACKAGES.validate_contents("browser", files, {})
            required = audio_inputs | (serial_archives if threads == "ON" else set())
            for missing in required:
                with self.subTest(threads=threads, missing=missing), \
                        self.assertRaisesRegex(ValueError, "missing packaged files"):
                    PACKAGES.validate_contents("browser", {name: data for name, data in files.items()
                                                          if name != missing}, {})
            if threads == "ON":
                with self.subTest(threads=threads, missing="all serial archives"), \
                        self.assertRaisesRegex(ValueError, "missing packaged files"):
                    PACKAGES.validate_contents("browser", {name: data for name, data in files.items()
                                                          if name not in serial_archives}, {})
            else:
                with self.subTest(threads=threads, unexpected="serial archives"), \
                        self.assertRaisesRegex(ValueError, "Unexpected package file"):
                    PACKAGES.validate_contents("browser", files | {name: FILE_DATA for name in serial_archives}, {})
            for extra in ("objects/unrelated.c.o", "source/unrelated.c", "lib/libunrelated.a",
                          "restunts_audio_runtime.wasm"):
                with self.subTest(threads=threads, unexpected=extra), \
                        self.assertRaisesRegex(ValueError, "Unexpected package file"):
                    PACKAGES.validate_contents("browser", files | {f"{prefix}/{extra}": FILE_DATA}, {})

    def test_browser_audio_relink_thread_setting_cannot_be_missing_or_ambiguous(self):
        files = {name: self.runtime_data("browser", name) for name in PACKAGES.required_files("browser")}
        configuration = "share/restunts/wasm-relink/CMakeLists.txt"
        for content in (b"", b"# no thread setting\n",
                        b"set(RESTUNTS_WASM_THREADS OFF)\nset(RESTUNTS_WASM_THREADS ON)\n"):
            with self.subTest(content=content), self.assertRaisesRegex(ValueError, "thread setting"):
                PACKAGES.validate_contents("browser", files | {configuration: content}, {})

    def test_browser_audio_relink_inputs_survive_archiving_in_both_thread_modes(self):
        configuration = "share/restunts/wasm-relink/CMakeLists.txt"
        for threads in ("OFF", "ON"):
            self.output = self.root / f"archives-{threads}"
            extras = {configuration: f"set(RESTUNTS_WASM_THREADS {threads})\n".encode()}
            if threads == "ON":
                extras |= {f"share/restunts/wasm-relink/audio/lib/{name}": FILE_DATA
                           for name in ("librestunts_game.a", "librestunts_webm.a", "libSDL3.a")}
            with self.subTest(threads=threads):
                archive = self.create("browser", extras)
                PACKAGES.verify_package(archive, "browser", COMMIT)
                files, _ = PACKAGES.archive_contents(archive)
                for name in PACKAGES.WASM_AUDIO_RELINK_FILES:
                    self.assertIn(f"share/restunts/wasm-relink/audio/{name}", files)
                for name, content in extras.items():
                    self.assertEqual(files[name], content)

    def test_threaded_browser_archive_includes_launcher_and_unmodified_python_runtime(self):
        target = "browser-threaded"
        archive = self.create(target)
        self.assertEqual(archive.name, "restunts-browser-threaded.zip")
        files, modes = PACKAGES.archive_contents(archive)
        files.pop(PACKAGES.MANIFEST)
        launchers = {"Play-In-Browser.bat", "Play-In-Browser.sh", "Play-In-Browser.command"}
        self.assertTrue(launchers | {"serve-browser-game.py", "python/LICENSE.txt",
                         "python/python.exe", "python/python314.dll", "python/python314.zip",
                         "python/python314._pth"} <= files.keys())
        self.assertEqual({name: data for name, data in files.items() if name.startswith("python/")},
                         self.browser_python_data)
        for name in launchers:
            self.assertIn(name, files[PACKAGES.README].decode())
        for name in ("Play-In-Browser.sh", "Play-In-Browser.command"):
            self.assertEqual(modes[name], PACKAGES.EXECUTABLE_MODE)
            with self.subTest(launcher=name), \
                    self.assertRaisesRegex(ValueError, "Missing executable permission"):
                PACKAGES.validate_contents(target, files, {**modes, name: PACKAGES.FILE_MODE})

    def test_threaded_browser_archive_rejects_serial_build_and_wrong_python_files(self):
        target = "browser-threaded"
        files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
        configuration = "share/restunts/wasm-relink/CMakeLists.txt"
        with self.assertRaisesRegex(ValueError, "requires RESTUNTS_WASM_THREADS ON"):
            PACKAGES.validate_contents(target, files | {configuration: b"set(RESTUNTS_WASM_THREADS OFF)\n"}, {})
        for name in ("Play-In-Browser.bat", "Play-In-Browser.sh", "Play-In-Browser.command",
                     "serve-browser-game.py", "python/python.exe", "python/LICENSE.txt",
                     "share/restunts/wasm-relink/audio/lib/librestunts_game.a"):
            with self.subTest(missing=name), self.assertRaisesRegex(ValueError, "missing packaged files"):
                PACKAGES.validate_contents(target, {key: data for key, data in files.items() if key != name}, {})
        with self.assertRaisesRegex(ValueError, "Embedded Python file differs from upstream"):
            PACKAGES.validate_contents(target, files | {"python/python.exe": FILE_DATA}, {})
        with self.assertRaisesRegex(ValueError, "Unexpected package file"):
            PACKAGES.validate_contents(target, files | {"python/unrelated.dll": FILE_DATA}, {})

    def test_mt32emu_runtime_license_and_corresponding_source_are_required(self):
        runtimes = {"linux-x64": "lib/libmt32emu.so", "windows-x64": "bin/mt32emu.dll",
                    "macos-universal": "lib/libmt32emu.dylib"}
        for target in (*runtimes, "browser", "android-arm64"):
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            required = ["share/licenses/restunts/MT32EMU-COPYING.LESSER.txt",
                        "share/licenses/restunts/MT32EMU-COPYING.txt",
                        "share/restunts/mt32emu/src/Synth.cpp",
                        "share/restunts/mt32emu/src/c_interface/c_interface.h",
                        "share/restunts/mt32emu/rebuild/CMakeLists.txt",
                        "share/restunts/mt32emu/mt32emu-build-info.txt"]
            if target in runtimes:
                required.append(runtimes[target])
            for missing in required:
                with self.subTest(target=target, missing=missing), \
                        self.assertRaisesRegex(ValueError, "missing packaged"):
                    PACKAGES.validate_contents(target, {name: data for name, data in files.items()
                                                       if name != missing}, {})

    def test_synthesizer_rom_names_and_renamed_content_are_rejected(self):
        for name in ("MT32_CONTROL.ROM", "roms/cm32l_pcm.rom", "assets/MT32_PCM.ROM"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "synthesizer ROM"):
                PACKAGES.checked_path(name)
        # Synthetic bytes exercise content checking without distributing or reading a ROM.
        payload = b"synthetic proprietary ROM fixture"
        digest = PACKAGES.hashlib.sha1(payload).hexdigest()
        with mock.patch.object(PACKAGES, "MT32_ROM_SHA1S", {digest}):
            files = {name: self.runtime_data("browser", name) for name in
                     PACKAGES.required_files("browser")}
            files["share/restunts/mt32emu/NEWS.txt"] = payload
            with self.assertRaisesRegex(ValueError, "synthesizer ROM content"):
                PACKAGES.validate_contents("browser", files, {})
            apk = self.apk_data("android-arm64", {
                "assets/licenses/MT32EMU-COPYING.LESSER.txt": payload})
            with self.assertRaisesRegex(ValueError, "synthesizer ROM content"):
                PACKAGES.validate_android_apk("android-arm64", apk)

    def test_source_music_is_required_and_survives_archiving(self):
        source = self.root / "source"
        tracks = ("titl", "slct", "over", "vict")
        targets = {"linux-x64": "bin/music", "dos32": "bin/music",
                   "browser": "share/restunts/wasm-relink/data/assets/music"}
        self.copy_bundled_sources(source)
        with mock.patch.object(PACKAGES, "ROOT", source):
            baseline = {target: PACKAGES.required_files(target) for target in targets}
            for track in tracks:
                path = source / "assets/music" / f"{track}.ogg"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"OggS archive payload " + track.encode("ascii"))
            for target, directory in targets.items():
                audio = {f"{directory}/{track}.ogg":
                         (source / "assets/music" / f"{track}.ogg").read_bytes() for track in tracks}
                files = {name: self.runtime_data(target, name) for name in baseline[target]} | audio
                modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
                with self.subTest(target=target):
                    PACKAGES.validate_contents(target, files, modes)
                    for missing in audio:
                        incomplete = files.copy()
                        incomplete.pop(missing)
                        with self.assertRaisesRegex(ValueError, "missing packaged files"):
                            PACKAGES.validate_contents(target, incomplete, modes)
                    for wrong in ("menu.ogg", "SLCT.ogg", "slct.wav"):
                        with self.assertRaisesRegex(ValueError, "Unexpected package file"):
                            PACKAGES.validate_contents(
                                target, files | {f"{directory}/{wrong}": FILE_DATA}, modes)
                    archive = self.create(target, audio)
                    archived, _ = PACKAGES.archive_contents(archive)
                    for name, content in audio.items():
                        self.assertEqual(archived[name], content)
            self.assertFalse(any("/music/" in name for name in PACKAGES.required_files("dos16")))

    def test_absent_music_is_optional(self):
        source = self.root / "empty-source"
        self.copy_bundled_sources(source)
        with mock.patch.object(PACKAGES, "ROOT", source):
            for target in ("linux-x64", "dos32", "browser"):
                with self.subTest(target=target):
                    self.assertEqual(PACKAGES.optional_music_files(target), set())
                    files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
                    modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
                    PACKAGES.validate_contents(target, files, modes)

    def test_tandy_license_and_source_follow_sdl3_install_paths(self):
        expected = {"share/licenses/restunts/MAME-PSG-LICENSE",
                    "share/restunts/mame-psg/mame_psg.c", "share/restunts/mame-psg/mame_psg.h",
                    "share/restunts/mame-psg/README.md"}
        for target in sorted(PACKAGES.SDL3_TARGETS - {"dos32"}):
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            with self.subTest(target=target):
                self.assertTrue(expected <= files.keys())
                PACKAGES.validate_contents(target, files, modes)
                for missing in expected:
                    incomplete = files.copy()
                    incomplete.pop(missing)
                    with self.assertRaisesRegex(ValueError, "missing packaged files"):
                        PACKAGES.validate_contents(target, incomplete, modes)
        for target in (PACKAGES.TARGETS.keys() - PACKAGES.SDL3_TARGETS) | {"dos32"}:
            with self.subTest(target=target):
                self.assertFalse(any("mame-psg" in name.lower()
                                     for name in PACKAGES.required_files(target)))
        for target in PACKAGES.ANDROID_TARGETS:
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, "missing APK members"):
                PACKAGES.validate_android_apk(target, self.apk_data(
                    target, missing=("assets/licenses/MAME-PSG-LICENSE.txt",)))

    def test_decoder_files_follow_install_paths(self):
        decoder_files = {"THIRD-PARTY-NOTICES.txt", "share/licenses/restunts/stb-LICENSE",
                         "share/licenses/restunts/libvpx-LICENSE",
                         "share/licenses/restunts/libvpx-PATENTS",
                         "share/licenses/restunts/nestegg-LICENSE",
                         "share/licenses/restunts/puff-LICENSE"}
        for target in sorted(PACKAGES.SDL3_TARGETS):
            expected = decoder_files.copy()
            if target in PACKAGES.BROWSER_TARGETS:
                expected.add("share/restunts/wasm-relink/lib/librestunts_webm.a")
            files = {name: self.runtime_data(target, name) for name in PACKAGES.required_files(target)}
            modes = {name: PACKAGES.EXECUTABLE_MODE for name in files}
            with self.subTest(target=target):
                self.assertTrue(expected <= files.keys())
                PACKAGES.validate_contents(target, files, modes)
                for missing in expected:
                    incomplete = files.copy()
                    incomplete.pop(missing)
                    with self.assertRaisesRegex(ValueError, "missing packaged files"):
                        PACKAGES.validate_contents(target, incomplete, modes)
        for target in PACKAGES.TARGETS.keys() - PACKAGES.SDL3_TARGETS:
            with self.subTest(target=target):
                self.assertNotIn("share/licenses/restunts/puff-LICENSE", PACKAGES.required_files(target))


if __name__ == "__main__":
    unittest.main()
