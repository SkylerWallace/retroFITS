"""Developer tool for writing the DLL's metadata-only stock FIT recipe."""

import argparse
from contextlib import closing
import hashlib
from pathlib import Path
from shutil import copyfile
import struct
import sys
from tempfile import TemporaryDirectory


def emit(source, reference, output, iostore):
    toc = reference.read_bytes()
    count, blocks, entry_size, methods, width, _, directory_size = struct.unpack_from(
        "<7I", toc, 24
    )
    ids_end = 144 + count * 12
    directory_start = ids_end + count * 10 + blocks * entry_size + methods * width
    if source.read_bytes()[:28] != toc[:28] or entry_size != 12:
        raise ValueError("Source and reference must have the same supported TOC layout.")
    with source.open("rb") as stream:
        toc_hash = hashlib.file_digest(stream, "sha256").digest()
    with source.with_suffix(".ucas").open("rb") as stream:
        cas_hash = hashlib.file_digest(stream, "sha256").digest()
    metadata = bytearray(b"RFSTOCK1" + toc_hash + cas_hash + toc[:ids_end])
    metadata += toc[directory_start:directory_start + directory_size]
    stub = reference.with_suffix(".pak").read_bytes()
    if not 0 < len(stub) <= 4096:
        raise ValueError("Reference PAK must be a small mount stub.")
    metadata += struct.pack("<I", len(stub)) + stub
    edits = []
    with closing(iostore.Toc(source)) as original, closing(iostore.Toc(reference)) as rebuilt:
        if original.n != count or rebuilt.n != count:
            raise ValueError("Source and reference must have the same chunk count.")
        for index, chunk in enumerate(original.chunk_ids):
            kind = chunk[11]
            if kind != rebuilt.chunk_ids[index][11]:
                raise ValueError(f"Chunk type changed at index {index}.")
            if kind not in (2, 10):
                continue
            old, new = original.read(index), rebuilt.read(index)
            if old == new:
                continue
            if kind == 2:
                before = sum(struct.unpack_from("<II", old, 52))
                after = sum(struct.unpack_from("<II", new, 52))
                if old[before:] != new[after:]:
                    raise ValueError(f"Reference rewrote object data at chunk {index}.")
            else:
                before, after = len(old), len(new)
            edits.append(struct.pack("<III", index, before, after) + new[:after])
    metadata += struct.pack("<I", len(edits)) + b"".join(edits)
    output.write_bytes(metadata)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("reference", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mesh-patcher", type=Path, required=True)
    parser.add_argument("--oodle", type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.mesh_patcher.resolve() / "lib"))
    import iostore
    iostore.config.OODLE_DLL = str(args.oodle.resolve(strict=True))
    if args.reference.suffix == ".rfutoc":
        with TemporaryDirectory() as temporary:
            reference = Path(temporary) / args.reference.with_suffix(".utoc").name
            for extension in (".utoc", ".ucas", ".pak"):
                copyfile(args.reference.with_suffix(f".rf{extension[1:]}"),
                         reference.with_suffix(extension))
            emit(args.source, reference, args.output, iostore)
    else:
        emit(args.source, args.reference, args.output, iostore)


if __name__ == "__main__":
    main()
