"""Build a separate local UE workspace using already-fetched, licensed content."""

import hashlib
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REVISION = "ae0be6b6f3b054dc9658516d9e0992637bea1114"
MAP = "Content/Aociety/Maps/Aociety_ForestSnowTown.umap"
OVERLAYS = (MAP, "Content/TripoModels", "Content/Modular_Rural_Cabin", "Plugins/DynamicSkySystem")
DEST = ROOT / "artifacts/grove-town-local/ue5_project"


def git(*args: str) -> bytes:
    return subprocess.check_output(["git", *args], cwd=ROOT)


def main() -> None:
    if DEST.exists():
        raise SystemExit(f"Destination exists. Preserve or rename the previous workspace first: {DEST}")
    source = ROOT / "ue5_project"
    tree = git("ls-tree", "-rz", REVISION, "--", *("ue5_project/" + name for name in OVERLAYS))
    files = {}
    for entry in tree.split(b"\0"):
        if not entry:
            continue
        metadata, path = entry.split(b"\t", 1)
        name = path.decode()
        if not metadata.startswith(b"100") or ".." in Path(name).parts:
            raise ValueError(f"Unexpected entry {name}")
        files[name] = metadata.split()[-1].decode()
    objects = ROOT / git("rev-parse", "--git-common-dir").decode().strip() / "lfs/objects"
    pointers = {row["name"]: row for row in json.loads(
        git("lfs", "ls-files", "--json", REVISION)
    )["files"] if row["name"] in files}
    missing = [name for name, row in pointers.items() if not row["downloaded"]]
    if missing:
        raise SystemExit(f"Missing {len(missing)} LFS objects. See docs/grove-town.md.")
    DEST.mkdir(parents=True)
    for folder in ("Source", "Config", "Content"):
        shutil.copytree(source / folder, DEST / folder, ignore=shutil.ignore_patterns(
            "__pycache__", "Developers", "Collections", "TripoModels", "Modular_Rural_Cabin"
        ))
    for name, blob in files.items():
        output = DEST / Path(name).relative_to("ue5_project")
        output.parent.mkdir(parents=True, exist_ok=True)
        if name in pointers:
            row = pointers[name]
            oid = row["oid"]
            shutil.copyfile(objects / oid[:2] / oid[2:4] / oid, output)
            with output.open("rb") as stream:
                if output.stat().st_size != row["size"] or hashlib.file_digest(stream, "sha256").hexdigest() != oid:
                    raise ValueError(f"Invalid LFS object {name}")
        else:
            output.write_bytes(git("cat-file", "blob", blob))
    project = json.loads((source / "Aociety.uproject").read_text(encoding="utf-8-sig"))
    project["Plugins"].append({"Name": "DynamicSkySystem", "Enabled": True})
    config = DEST / "Config/DefaultGame.ini"
    settings = "[/Script/UnrealEd.ProjectPackagingSettings]"
    config.write_text(config.read_text(encoding="utf-8").replace(
        settings, settings + '\n+DirectoriesToAlwaysCook=(Path="/DynamicSkySystem/Niagara/Rain")'
    ), encoding="utf-8")
    project_file = DEST / "Aociety.uproject"
    project_file.write_text(json.dumps(project, indent=2), encoding="utf-8")
    print(f"Verified {len(pointers)} LFS objects, {len(files)} overlay files. {project_file}")


if __name__ == "__main__":
    main()
