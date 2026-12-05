"""Materialize the pinned legacy build inputs without overwriting local files."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[2]
REFERENCE = "2ec7377b397f6851c614090c8a3c3c736428fab7"


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def main():
    try:
        paths = git("ls-tree", "-rz", "--name-only", REFERENCE, "--", "legacy").decode("utf-8").split("\0")
    except subprocess.CalledProcessError:
        raise SystemExit("The pinned legacy commit is unavailable. Fetch the full repository history and rerun this command.")
    missing = {name for name in paths if name and not (ROOT / name).is_file()}
    if not missing:
        return

    with tempfile.TemporaryDirectory(prefix="legacy-reference-", dir=ROOT / "native" / ".cache") as temp:
        archive = Path(temp) / "reference.zip"
        git("archive", "--format=zip", f"--output={archive}", REFERENCE, "legacy")
        with zipfile.ZipFile(archive) as source:
            for name in sorted(missing):
                target = ROOT / name
                target.parent.mkdir(parents=True, exist_ok=True)
                with source.open(name) as data:
                    try:
                        with target.open("xb") as output:
                            shutil.copyfileobj(data, output)
                    except FileExistsError:
                        if not target.is_file():
                            raise


if __name__ == "__main__":
    (ROOT / "native" / ".cache").mkdir(exist_ok=True)
    main()
