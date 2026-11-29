"""Check that Pages assembly preserves browser distribution boundaries."""

import argparse
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import stat
import tempfile
import unittest
from unittest import mock
import zipfile


SCRIPT = Path(__file__).resolve().parents[1] / "build-pages.py"
SPEC = importlib.util.spec_from_file_location("build_pages", SCRIPT)
PAGES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PAGES)
PACKAGES = PAGES.PACKAGES
COMMIT = "a" * 40
OTHER_COMMIT = "b" * 40
FIXTURE_DATA = b"Pages fixture\n"
GAME_ENTRY_DATA = b"Browser launcher fixture\n"


class BuildPagesTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.site = self.root / "site"
        (self.site / "assets").mkdir(parents=True)
        for name in PAGES.WEBSITE_FILES:
            path = self.site / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(FIXTURE_DATA)
        (self.site / "browser-game.html").write_bytes(GAME_ENTRY_DATA)
        (self.site / "assets/icon.svg").write_bytes(b"<svg/>")
        downloads = self.site / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        downloads.mkdir(parents=True)
        for name in PAGES.TEMPLEOS_DOWNLOAD_FILES:
            (downloads / name).write_bytes(FIXTURE_DATA)
        (downloads / PAGES.TEMPLEOS_CHECKSUM_FILE).write_text(
            "".join(f"{PACKAGES.sha256(FIXTURE_DATA)}  {name}\n"
                    for name in PAGES.TEMPLEOS_DOWNLOAD_FILES), encoding="ascii")
        self.browser_python_data = {name: name.encode() for name in PACKAGES.BROWSER_PYTHON_FILES}
        fixture_hashes = {name: PACKAGES.sha256(data) for name, data in self.browser_python_data.items()}
        patch = mock.patch.object(PACKAGES, "BROWSER_PYTHON_FILES", fixture_hashes)
        patch.start()
        self.addCleanup(patch.stop)
        self.archive = self.create_package("browser-threaded")
        self.output = self.root / "published"

    def create_package(self, target):
        runtime = self.root / target
        if not hasattr(type(self), "car_archives"):
            type(self).car_archives = PACKAGES.build_custom_car_archives()
        for name in PACKAGES.required_files(target) - PACKAGES.GENERATED_PACKAGE_FILES:
            path = runtime / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if name in self.browser_python_data:
                content = self.browser_python_data[name]
            elif PACKAGES.custom_car_archive_members(name) is not None:
                content = self.car_archives[path.name]
            else:
                source = (PACKAGES.custom_car_source(name) or PACKAGES.custom_horizon_source(name)
                          or PACKAGES.custom_track_source(name))
                content = source.read_bytes() if source is not None else FIXTURE_DATA
            path.write_bytes(content)
            if name in PACKAGES.BROWSER_UNIX_LAUNCHERS:
                path.chmod(PACKAGES.EXECUTABLE_MODE)
        mode = "ON" if target == "browser-threaded" else "OFF"
        (runtime / "share/restunts/wasm-relink/CMakeLists.txt").write_bytes(
            f"set(RESTUNTS_WASM_THREADS {mode})\n".encode())
        args = argparse.Namespace(target=target, runtime=runtime,
                                  directory=self.root / "packages", commit=COMMIT)
        with mock.patch.object(PACKAGES.subprocess, "check_output", return_value=COMMIT + "\n"), \
                contextlib.redirect_stdout(io.StringIO()):
            PACKAGES.create_package(args)
        return args.directory / PACKAGES.archive_name(target)

    def build(self, commit=COMMIT):
        with contextlib.redirect_stdout(io.StringIO()):
            PAGES.build_pages(self.archive, self.output, commit, source=self.site)

    def rewrite_archive(self, files, modes):
        with zipfile.ZipFile(self.archive, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, data in files.items():
                info = zipfile.ZipInfo(name)
                info.create_system = 3
                info.external_attr = (stat.S_IFREG | modes.get(name, PACKAGES.FILE_MODE)) << 16
                archive.writestr(info, data)
        self.archive.with_name(self.archive.name + ".sha256").write_text(
            f"{PACKAGES.sha256(self.archive.read_bytes())}  {self.archive.name}\n", encoding="ascii")

    def test_complete_browser_distribution_and_only_landing_assets_are_published(self):
        (self.site / "MISC.RES").write_bytes(b"must not be published")
        downloads = self.site / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        (downloads / "STUNTSDATA.ISO").write_bytes(b"private game data must not be published")
        screenshots = self.site / "assets/templeos"
        screenshots.mkdir()
        (screenshots / "cockpit.png").write_bytes(FIXTURE_DATA)
        self.build()
        published_archive = self.output / "game" / PAGES.DOWNLOAD_NAME
        self.assertEqual(published_archive.read_bytes(), self.archive.read_bytes())
        PACKAGES.verify_package(published_archive, "browser-threaded", COMMIT)
        game_files, _ = PACKAGES.archive_contents(self.archive)
        self.assertEqual((self.output / "game/restunts.html").read_bytes(), GAME_ENTRY_DATA)
        self.assertEqual((self.output / "game/runtime.html").read_bytes(), game_files["restunts.html"])
        self.assertFalse((self.output / "browser-game.html").exists())
        for name in PAGES.WEBSITE_FILES:
            self.assertEqual((self.output / name).read_bytes(), FIXTURE_DATA)
        for name in PAGES.HOSTED_GAME_FILES:
            if name != "restunts.html":
                self.assertEqual((self.output / "game" / name).read_bytes(), game_files[name])
        self.assertEqual((self.output / "game/share/licenses/restunts/MAME-PSG-LICENSE").read_bytes(),
                         FIXTURE_DATA)
        self.assertTrue((self.output / ".nojekyll").is_file())
        self.assertEqual((self.output / "assets/icon.svg").read_bytes(), b"<svg/>")
        self.assertFalse((self.output / "MISC.RES").exists())
        self.assertEqual((self.output / "assets/templeos/cockpit.png").read_bytes(), FIXTURE_DATA)
        published_downloads = self.output / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        self.assertEqual({path.name for path in published_downloads.iterdir()},
                         {*PAGES.TEMPLEOS_DOWNLOAD_FILES, PAGES.TEMPLEOS_CHECKSUM_FILE})
        for name in PAGES.TEMPLEOS_DOWNLOAD_FILES:
            self.assertEqual((published_downloads / name).read_bytes(), FIXTURE_DATA)

    def test_missing_tandy_license_fails_before_writing_output(self):
        files, modes = PACKAGES.archive_contents(self.archive)
        del files["share/licenses/restunts/MAME-PSG-LICENSE"]
        self.rewrite_archive(files, modes)
        with self.assertRaisesRegex(ValueError, "MAME-PSG-LICENSE"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_modified_templeos_download_fails_before_writing_output(self):
        downloads = self.site / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        (downloads / PAGES.TEMPLEOS_DOWNLOAD_FILES[0]).write_bytes(b"corrupt download")
        with self.assertRaisesRegex(ValueError, "TempleOS download SHA256 mismatch"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_missing_templeos_downloads_fail_before_writing_output(self):
        downloads = self.site / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        for name in (*PAGES.TEMPLEOS_DOWNLOAD_FILES, PAGES.TEMPLEOS_CHECKSUM_FILE):
            with self.subTest(name=name):
                path = downloads / name
                content = path.read_bytes()
                path.unlink()
                try:
                    with self.assertRaisesRegex(ValueError, "Missing regular website file"):
                        self.build()
                    self.assertFalse(self.output.exists())
                finally:
                    path.write_bytes(content)

    def test_templeos_download_symlinks_fail_before_writing_output(self):
        downloads = self.site / PAGES.TEMPLEOS_DOWNLOAD_DIRECTORY
        for name in (*PAGES.TEMPLEOS_DOWNLOAD_FILES, PAGES.TEMPLEOS_CHECKSUM_FILE):
            with self.subTest(name=name):
                path = downloads / name
                external = self.root / name
                path.rename(external)
                path.symlink_to(external)
                try:
                    with self.assertRaisesRegex(ValueError, "Missing regular website file"):
                        self.build()
                    self.assertFalse(self.output.exists())
                finally:
                    path.unlink()
                    external.rename(path)

    def test_nested_website_directory_symlink_is_rejected(self):
        subsite = self.site / "templeos"
        relocated = self.root / "external-subsite"
        subsite.rename(relocated)
        subsite.symlink_to(relocated, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, "symlink"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_wrong_source_revision_fails_before_writing_output(self):
        with self.assertRaisesRegex(ValueError, "Wrong source commit"):
            self.build(OTHER_COMMIT)
        self.assertFalse(self.output.exists())

    def test_serial_browser_package_fails_before_writing_output(self):
        self.archive = self.create_package("browser")
        with self.assertRaisesRegex(ValueError, "Wrong target"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_modified_package_fails_before_writing_output(self):
        with self.archive.open("ab") as archive:
            archive.write(b"unexpected change")
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_missing_relink_material_fails_even_with_updated_inventory_and_checksum(self):
        files, modes = PACKAGES.archive_contents(self.archive)
        omitted = "share/restunts/wasm-relink/objects/main.c.o"
        del files[omitted]
        manifest = json.loads(files[PACKAGES.MANIFEST])
        manifest["files"] = [entry for entry in manifest["files"] if entry["path"] != omitted]
        files[PACKAGES.MANIFEST] = json.dumps(manifest).encode()
        self.rewrite_archive(files, modes)
        with self.assertRaisesRegex(ValueError, "missing packaged files"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_invalid_car_archives_fail_even_with_updated_inventory_and_checksum(self):
        files, modes = PACKAGES.archive_contents(self.archive)
        car_archives = sorted(name for name in files
                              if PACKAGES.custom_car_archive_members(name) is not None)
        self.assertTrue(car_archives)
        for name in car_archives:
            with self.subTest(name=name):
                modified = {**files, name: FIXTURE_DATA}
                manifest = json.loads(modified[PACKAGES.MANIFEST])
                for entry in manifest["files"]:
                    if entry["path"] == name:
                        entry["sha256"] = PACKAGES.sha256(FIXTURE_DATA)
                        entry["size"] = len(FIXTURE_DATA)
                modified[PACKAGES.MANIFEST] = json.dumps(manifest).encode()
                self.rewrite_archive(modified, modes)
                with self.assertRaisesRegex(ValueError, "Invalid custom car archive"):
                    self.build()
                self.assertFalse(self.output.exists())

    def test_original_resources_and_traversal_fail_before_writing_output(self):
        files, modes = PACKAGES.archive_contents(self.archive)
        for name in ("MISC.RES", "../outside.txt"):
            with self.subTest(name=name):
                self.rewrite_archive({**files, name: FIXTURE_DATA}, modes)
                with self.assertRaises(ValueError):
                    self.build()
                self.assertFalse(self.output.exists())
                self.assertFalse((self.root / "outside.txt").exists())

    def test_asset_symlinks_and_original_data_are_rejected(self):
        link = self.site / "assets/outside.svg"
        link.symlink_to(self.archive)
        with self.assertRaisesRegex(ValueError, "symlink"):
            self.build()
        self.assertFalse(self.output.exists())
        link.unlink()
        (self.site / "assets/MISC.RES").write_bytes(FIXTURE_DATA)
        with self.assertRaisesRegex(ValueError, "Original game content"):
            self.build()
        self.assertFalse(self.output.exists())

    def test_existing_output_is_preserved(self):
        self.output.mkdir()
        previous = self.output / "keep.txt"
        previous.write_bytes(FIXTURE_DATA)
        with self.assertRaisesRegex(ValueError, "must be empty"):
            self.build()
        self.assertEqual(previous.read_bytes(), FIXTURE_DATA)
        self.assertEqual(list(self.output.iterdir()), [previous])


if __name__ == "__main__":
    unittest.main()
