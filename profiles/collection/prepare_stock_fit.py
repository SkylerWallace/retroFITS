"""Prepare one locally downloaded stock replacement as a retroFITS plugin."""

import argparse
from contextlib import closing
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path


STOCK_FITS = {398, 444, 568, 588, 605, 738, 747, 889, 921, 1041, 1148, 1275, 1651, 2062}
CHARACTERS = {
    "Cloud": ("cloud", 0), "Barret": ("barret", 1), "Tifa": ("tifa", 2),
    "Aerith": ("aerith", 3), "Red XIII": ("redXIII", 4), "Yuffie": ("yuffie", 5),
    "Cait Sith": ("caitSith", 7),
}


def prepare(args):
    plan = json.loads(args.plan.read_text(encoding="utf-8"))
    outfit, = (item for item in plan["outfits"] if item["nexusModId"] == args.mod_id)
    acquisition = outfit.get("knownAcquisition")
    if args.private_test:
        acquisition = None
    elif not acquisition or not any(acquisition.values()):
        raise ValueError("The release acquisition is unresolved. Use --private-test to preview.")

    sys.path.insert(0, str(args.mesh_patcher.resolve() / "lib"))
    import iostore
    import pakfile
    import rename

    iostore.config.OODLE_DLL = str(args.oodle.resolve(strict=True))
    character, index = CHARACTERS[outfit["character"]]
    plugin = f"RetroFITS_{args.mod_id}"
    destination = args.output / plugin
    if destination.exists():
        raise ValueError(f"Plugin already exists: {destination}")
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".retrofits-", dir=args.output) as temporary:
        working = Path(temporary)
        source = working / "source"
        subprocess.run([
            str(args.seven_zip.resolve(strict=True)), "e", "-y", "-r", f"-o{source}",
            "--", str(args.archive.resolve(strict=True)), "*.utoc", "*.ucas", "*.uplugin",
        ], check=True, capture_output=True)
        containers = list(source.glob("*.utoc"))
        if len(containers) != 1 or list(source.glob("*.uplugin")):
            raise ValueError("Expected one loose stock replacement container.")
        mesh_name = f"PC{index:04d}_00"
        namespace = f"/Game/RetroFITS/{plugin}/"
        staged = working / plugin
        output = staged / "Content" / "Paks" / "WindowsNoEditor"
        base = f"{plugin}End-WindowsNoEditor"
        with closing(iostore.Toc(containers[0])) as toc:
            packages = rename.read_packages(toc)
            meshes = [
                item["name"] for item in packages.values()
                if item["name"].startswith("/Game/Character/Player/")
                and item["name"].endswith(f"/Model/{mesh_name}")
            ]
            if len(meshes) != 1:
                raise ValueError("The archive does not contain exactly one expected stock body mesh.")
            names = {
                item["name"].lower(): namespace + item["name"].lstrip("/").partition("/")[2]
                for item in packages.values()
            }
            if len(set(names.values())) != len(packages):
                raise ValueError("Package namespace collision.")
            result = rename.rename_container(
                toc, names, "../../../End/Content/", lambda name: name.removeprefix("/Game/"),
                output, base, container_name=base, fix_arcs=True, quiet=True,
            )
        issues = rename.verify(result)
        if issues:
            raise ValueError(f"Rebuilt container failed validation: {issues}")
        with closing(iostore.Toc(result)) as rebuilt:
            if {item["name"] for item in rename.read_packages(rebuilt).values()} != set(names.values()):
                raise ValueError("Rebuilt package names did not round-trip.")
        for extension in (".utoc", ".ucas"):
            source_file = output / f"{base}{extension}"
            source_file.rename(source_file.with_suffix(f".rf{extension[1:]}"))
        (output / f"{base}.rfpak").write_bytes(pakfile.build(pakfile.LOOSE_MOUNT))
        (staged / f"{plugin}.rfplugin").write_text(json.dumps({
            "FileVersion": 3, "Version": 1, "FriendlyName": outfit["outfit"], "CanContainContent": True,
        }), encoding="utf-8")
        entry = {
            "registration": {
                "character": character, "name": outfit["outfit"],
                "mesh": names[meshes[0].lower()] + "." + mesh_name,
            },
            **outfit["effects"],
            "acquisition": acquisition,
        }
        (staged / "retroFITS.json").write_text(
            json.dumps({"schemaVersion": 1, "outfits": [entry]}, indent=2) + "\n",
            encoding="utf-8",
        )
        staged.rename(destination)
    return destination


def archive_digest(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def prepare_downloads(args):
    manifest = json.loads(Path(__file__).with_name("StockArchives.json").read_text(encoding="utf-8"))
    plan = json.loads(args.plan.read_text(encoding="utf-8"))
    planned = {outfit["nexusModId"]: outfit for outfit in plan["outfits"]}
    jobs = []
    problems = []
    for item in manifest:
        mod_id = item["modId"]
        if mod_id not in planned:
            continue
        archive = args.downloads / item["archive"]
        if not archive.is_file() or archive_digest(archive) != item["sha256"]:
            problems.append(f"Missing or different archive: {item['archive']}")
        elif not args.private_test and not any((planned[mod_id].get("knownAcquisition") or {}).values()):
            problems.append(f"Unresolved release acquisition: {planned[mod_id]['outfit']}")
        elif (args.output / f"RetroFITS_{mod_id}").exists():
            problems.append(f"Plugin already exists: RetroFITS_{mod_id}")
        jobs.append((mod_id, archive))
    if problems:
        raise ValueError("\n".join(problems))
    for mod_id, archive in jobs:
        args.mod_id, args.archive = mod_id, archive
        print(prepare(args), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mod_id", type=int, nargs="?", choices=sorted(STOCK_FITS))
    parser.add_argument("archive", type=Path, nargs="?")
    parser.add_argument("--downloads", type=Path, help="Vortex Rebirth downloads folder for batch preparation")
    parser.add_argument("--output", type=Path, required=True, help="End/Mods or a staging folder")
    parser.add_argument("--mesh-patcher", type=Path, required=True, help="Root of FFVII Rebirth Mesh Patcher")
    parser.add_argument("--oodle", type=Path, required=True, help="Path to a local Oodle DLL")
    parser.add_argument("--seven-zip", type=Path, required=True, help="Path to 7z.exe")
    parser.add_argument("--plan", type=Path,
                        default=Path(__file__).resolve().parents[2] / "private/profiles/collection/ReleasePlan.json")
    parser.add_argument("--private-test", action="store_true", help="Generate an immediately available FIT")
    try:
        args = parser.parse_args()
        if args.downloads is not None:
            if args.mod_id is not None or args.archive is not None:
                parser.error("use either --downloads or a mod ID and archive")
            prepare_downloads(args)
        else:
            if args.mod_id is None or args.archive is None:
                parser.error("provide --downloads or a mod ID and archive")
            print(prepare(args))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Could not prepare FIT: {error}\n")


if __name__ == "__main__":
    main()
