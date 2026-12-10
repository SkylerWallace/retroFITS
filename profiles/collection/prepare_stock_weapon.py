"""Prepare additive weapon recipes from loose Rebirth IoStore replacements."""

import argparse
from contextlib import closing
import hashlib
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory

from emit_stock_fit_recipe import emit


CHARACTERS = {
    "0000": "cloud", "0001": "barret", "0002": "tifa", "0003": "aerith",
    "0004": "redXIII", "0005": "yuffie", "0007": "caitSith",
}
STOCK_WEAPON = re.compile(
    r"/Game/(?:BluePrint/)?Character/Weapon/(WE(\d{4})_\d{2})_[^/]+/Model/\1$",
    re.IGNORECASE,
)
SKELETAL_MESH = 0x42D93E6ACFCE1861
NO_OUTER = 0xFFFFFFFFFFFFFFFF


def prepare(source, recipes, iostore, rename, pakfile, zen):
    if not source.with_suffix(".pak").is_file() or not source.with_suffix(".ucas").is_file():
        return None

    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    plugin = f"RetroFITS_Weapon_{digest[:16]}"
    destination = recipes / digest
    if destination.exists():
        return destination

    with closing(iostore.Toc(source)) as toc:
        candidates = []
        for index, path in toc.paths.items():
            if not re.fullmatch(r"WE\d{4}_\d{2}\.uasset", Path(path).name, re.IGNORECASE):
                continue
            pkg = zen.ZenPackage(toc.read(index))
            path = rename.pkgedit.package_name_of(pkg)
            match = STOCK_WEAPON.fullmatch(path)
            if match is None or match[2] not in CHARACTERS:
                continue
            if any(export["cls"] == SKELETAL_MESH and export["outer"] == NO_OUTER
                   and export["name"].casefold() == match[1].casefold() for export in pkg.exports):
                candidates.append((path, match[1], CHARACTERS[match[2]]))
        if not candidates:
            return None

        packages = rename.read_packages(toc)
        names = {item["name"].lower(): f"/Game/RetroFITS/{plugin}/{item['name'].split('/', 2)[2]}"
                 for item in packages.values()}
        if len(set(name.lower() for name in names.values())) != len(packages):
            raise ValueError("Package namespace collision")

        vortex_name = re.fullmatch(r"(?:[A-Z]{3}-)?(.+?)-\d+-[\d-]+-\d{10}", source.parent.name)
        label = vortex_name[1] if vortex_name else source.stem.removesuffix("_P")
        skins = [{
            "id": name.lower(),
            "character": character,
            "name": f"{label[:220]} ({name})",
            "mesh": f"{names[path.lower()]}.{name}",
            "baseMeshes": [name],
        } for path, name, character in sorted(candidates)]

        recipes.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(prefix=".work-", dir=recipes) as temporary:
            work = Path(temporary)
            result = Path(rename.rename_container(
                toc, names, "../../../End/Content/", lambda name: name.removeprefix("/Game/"),
                work, plugin, container_name=plugin, fix_arcs=True, quiet=True,
            ))
            issues = rename.verify(result)
            if issues:
                raise ValueError(f"Rebuilt container failed validation: {issues}")
            result.with_suffix(".pak").write_bytes(pakfile.build(pakfile.LOOSE_MOUNT))
            staged = work / "recipe"
            staged.mkdir()
            emit(source, result, staged / "stockfit.rfmap", iostore)
            (staged / "retroFITS.json").write_text(
                json.dumps({"schemaVersion": 1, "weaponSkins": skins}, indent=2) + "\n",
                encoding="utf-8",
            )
            staged.rename(destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", type=Path, nargs="+", help="Loose .utoc files or mod folders")
    parser.add_argument("--output", type=Path, required=True, help="Rebirth End/Mods/.stockweapons")
    parser.add_argument("--mesh-patcher", type=Path, required=True, help="FFVII Rebirth Mesh Patcher root")
    parser.add_argument("--oodle", type=Path, required=True, help="Path to a local Oodle DLL")
    args = parser.parse_args()
    sys.path.insert(0, str(args.mesh_patcher.resolve() / "lib"))
    import iostore
    import pakfile
    import rename
    import zen

    iostore.config.OODLE_DLL = str(args.oodle.resolve(strict=True))
    sources = {path for source in args.sources
               for path in (source.rglob("*.utoc") if source.is_dir() else [source])}
    for source in sorted(sources):
        try:
            result = prepare(source, args.output, iostore, rename, pakfile, zen)
            if result:
                print(f"{source.name} -> {result}", flush=True)
        except (OSError, ValueError, RuntimeError) as error:
            parser.exit(1, f"Could not prepare {source}: {error}\n")


if __name__ == "__main__":
    main()
