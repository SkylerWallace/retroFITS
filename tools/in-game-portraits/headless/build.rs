use std::{env, fs, io, path::PathBuf};

fn main() -> io::Result<()> {
    let root = PathBuf::from(env::var_os("CARGO_MANIFEST_DIR").unwrap()).join("data/poses");
    println!("cargo:rerun-if-changed=data/poses");
    let mut poses = Vec::new();
    for character in fs::read_dir(root)? {
        let character = character?;
        if !character.file_type()?.is_dir() {
            continue;
        }
        for file in fs::read_dir(character.path())? {
            let file = file?;
            let path = file.path();
            let name = file.file_name();
            let name = name.to_string_lossy();
            if file.file_type()?.is_file()
                && name.ends_with(".tsv")
                && !name.ends_with(".scene.tsv")
            {
                let key = format!("{}/{name}", character.file_name().to_string_lossy());
                poses.push((key, path));
            }
        }
    }
    poses.sort_by(|left, right| left.0.cmp(&right.0));
    let mut source = String::from("const DEFAULT_POSES: &[(&str, &[u8])] = &[\n");
    for (key, path) in poses {
        source.push_str(&format!("    ({key:?}, include_bytes!({path:?})),\n"));
    }
    source.push_str("];\n");
    fs::write(
        PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("default_poses.rs"),
        source,
    )
}
