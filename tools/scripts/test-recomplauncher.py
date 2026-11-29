"""Exercise the packaged Easy Setup arguments without an installed launcher."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def main(executable, repository):
    profile = json.loads((repository / "recomplauncher.json").read_text(encoding="utf-8"))
    with tempfile.TemporaryDirectory(prefix="restunts-recomplauncher-") as directory:
        work = Path(directory)
        original = work / "Original Stunts é"
        original.mkdir()
        for name in ("MAIN.RES", "FONTDEF.FNT", "FONTN.FNT", "MISC.PRE", "DEFAULT.TRK"):
            shutil.copyfile(repository / "stunts" / name, original / name)
        (original / "STUNTS.EXE").write_bytes(b"DOS executable")
        (original / "RACER.HIG").write_bytes(b"original scores")

        data = work / "Managed data"
        temp = work / "Setup temp"
        temp.mkdir()
        environment = dict(os.environ, RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(data),
                           TMPDIR=str(temp), TEMP=str(temp), SDL_VIDEODRIVER="restunts-invalid-driver",
                           SDL_AUDIODRIVER="restunts-invalid-driver")
        ready = Path(profile["prepare"]["done"][0].replace("{data}", str(data)))

        def prepare(folder=None):
            arguments = [arg.replace("{input:game}", str(folder)) for arg in profile["prepare"]["args"]
                         if folder is not None or "{input:game}" not in arg]
            return subprocess.run([executable, *arguments], cwd=work, env=environment,
                                  capture_output=True, text=True, encoding="utf-8")

        def require(condition, result):
            if not condition:
                raise AssertionError(f"Exit {result.returncode}\n{result.stdout}{result.stderr}")

        bad_copy = work / "Incomplete Stunts"
        bad_copy.mkdir()
        shutil.copyfile(original / "FONTDEF.FNT", bad_copy / "FONTDEF.FNT")
        invalid = prepare(bad_copy)
        require(invalid.returncode != 0 and "Stunts 1.1" in invalid.stderr and not ready.exists(), invalid)

        imported = prepare(original)
        require(imported.returncode == 0 and "progress 1 " in imported.stdout and ready.is_file(), imported)
        game = ready.parent
        assert (game / "DEFAULT.TRK").read_bytes() == (original / "DEFAULT.TRK").read_bytes()
        assert not (game / "STUNTS.EXE").exists()
        assert (game / "RACER.HIG").read_bytes() == b"original scores"

        saved = game / "RACER.HIG"
        saved.write_bytes(b"managed scores")
        for folder in (original, None):
            repeated = prepare(folder)
            require(repeated.returncode == 0 and "progress 1 Already built" in repeated.stdout, repeated)
            assert saved.read_bytes() == b"managed scores"
        assert (original / "RACER.HIG").read_bytes() == b"original scores"

        restored_data = work / "Restored data"
        restored_ready = Path(profile["prepare"]["done"][0].replace("{data}", str(restored_data)))
        restored_game = restored_ready.parent
        restored_game.mkdir(parents=True)
        (restored_game / "RACER.HIG").write_bytes(b"restored scores")
        environment["RECOMPLAUNCHER_DATA"] = str(restored_data)
        restored_setup = prepare(original)
        require(restored_setup.returncode == 0 and restored_ready.is_file(), restored_setup)
        assert (restored_game / "RACER.HIG").read_bytes() == b"restored scores"
        assert (restored_game / "DEFAULT.TRK").is_file()


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
