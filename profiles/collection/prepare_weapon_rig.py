"""Generate a metadata-only weapon rig recipe from local Rebirth archives."""

import argparse
from contextlib import closing
import hashlib
from pathlib import Path
import sys


SKELETAL_MESH_CLASS = 0x42D93E6ACFCE1861


def read_mesh(toc, path, zen, skm):
    matches = [index for index, name in toc.paths.items() if name.casefold() == path.casefold()]
    if len(matches) != 1:
        raise ValueError(f"Expected one mesh at {path!r}")
    index = matches[0]
    data = toc.read(index)
    package = zen.ZenPackage(data)
    export = package.find_export_payload(SKELETAL_MESH_CLASS)
    if export is None:
        raise ValueError(f"No skeletal mesh export in {path!r}")
    start, end = export
    lod, rig = skm.parse_head(data, start, end, package, False)
    if not rig or not rig["n_bones"] == rig["n_pose"] == rig["n_namemap"]:
        raise ValueError(f"Inconsistent reference skeleton in {path!r}")
    return index, data, start, end, lod, rig


def bone_permutation(bones, reference):
    source_indices = {name: index for index, (name, _) in enumerate(bones)}
    reference_names = {name for name, _ in reference}
    if len(source_indices) != len(bones) or len(reference_names) != len(reference):
        raise ValueError("Each skeleton must have unique bone names")
    if not reference_names <= source_indices.keys():
        raise ValueError("The source mesh is missing reference bones")
    order = [source_indices[name] for name, _ in reference]
    order.extend(index for index, (name, _) in enumerate(bones) if name not in reference_names)
    destinations = [0] * len(order)
    for new, old in enumerate(order):
        destinations[old] = new
    for new, old in enumerate(order):
        parent = bones[old][1]
        if new == 0:
            if old != 0 or parent != -1:
                raise ValueError("The source and reference must share a root bone")
            remapped_parent = -1
        else:
            if not 0 <= parent < old or destinations[parent] >= new:
                raise ValueError("Remapped parents must precede their children")
            remapped_parent = destinations[parent]
        if new < len(reference) and remapped_parent != reference[new][1]:
            raise ValueError(f"Reference hierarchy differs at {bones[old][0]}")
    return destinations


def make_record(toc, path, reference, zen, skm, meshfix):
    index, data, start, end, lod_offset, rig = read_mesh(toc, path, zen, skm)
    destinations = bone_permutation(rig["bones"], reference)
    mesh = data[start:end]
    lod = skm.parse_lod_header(mesh, lod_offset - start)
    if lod["n_lods"] != 1:
        raise ValueError(f"Expected exactly one render LOD in {path!r}")
    duplicates, sections_end = meshfix.detect_dup_verts(mesh, lod["sections_at"], lod["n_sections"])
    sections = []
    section = lod["sections_at"]
    for _ in range(lod["n_sections"]):
        info, layout = meshfix.parse_section_bounds(mesh, section, duplicates)
        if info["cloth_asset"] != -1:
            raise ValueError(f"Cloth bone maps are unsupported in {path!r}")
        sections.append((start + section + 37, info["n_bonemap"]))
        section = layout["end"]

    # Offsets address the original Zen package. Rebirth's bone entries,
    # transforms, and name map entries are 12, 40, and 12 bytes respectively.
    bone_info = rig["bounds"] + 34 + rig["n_materials"] * 40 + 4
    bind_pose = bone_info + len(destinations) * 12 + 4
    name_map = bind_pose + len(destinations) * 40 + 4
    package_id = int.from_bytes(toc.chunk_ids[index][:8], "little")
    lines = [
        f"{package_id:016x} {len(data)} {hashlib.sha256(data).hexdigest()}",
        f"{len(destinations)} {bone_info} {bind_pose} {name_map}",
        f"{lod_offset + 22} {lod['n_required_bones']} {start + sections_end + 4} {meshfix.u32(mesh, sections_end)}",
        f"{len(sections)} " + " ".join(f"{offset} {count}" for offset, count in sections),
    ]
    lines.extend(" ".join(map(str, destinations[i:i + 16])) for i in range(0, len(destinations), 16))
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Mod archive .utoc")
    parser.add_argument("reference", type=Path, help="Archive .utoc containing the compatible reference rig")
    parser.add_argument("output", type=Path, help="Output .rfrig file")
    parser.add_argument("--mesh", required=True, action="append", help="Source asset path inside the mod archive")
    parser.add_argument("--reference-mesh", required=True, help="Reference asset path inside its archive")
    parser.add_argument("--mesh-patcher", type=Path, required=True, help="FFVII Rebirth Mesh Patcher root")
    parser.add_argument("--oodle", type=Path, required=True, help="Path to a local Oodle DLL")
    args = parser.parse_args()
    sys.path.insert(0, str(args.mesh_patcher.resolve() / "lib"))
    import iostore
    import zen
    from meshedit import meshfix, skm

    try:
        iostore.config.OODLE_DLL = str(args.oodle.resolve(strict=True))
        paths = list(dict.fromkeys(path.casefold() for path in args.mesh))
        if len(paths) > 256:
            raise ValueError("A rig recipe can contain at most 256 meshes")
        with closing(iostore.Toc(args.reference)) as reference_toc, closing(iostore.Toc(args.source)) as source_toc:
            reference = read_mesh(reference_toc, args.reference_mesh, zen, skm)[-1]["bones"]
            records = [make_record(source_toc, path, reference, zen, skm, meshfix) for path in paths]
        recipe = f"RFRIG1 {len(records)}\n\n" + "\n\n".join(records) + "\n"
        if len(recipe) > 1024 * 1024:
            raise ValueError("The generated rig recipe exceeds the runtime size limit")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(recipe, encoding="ascii", newline="\n")
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"Could not generate the weapon rig recipe: {error}\n")


if __name__ == "__main__":
    main()
