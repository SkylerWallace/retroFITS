use std::{
    fs,
    io::{self, BufRead},
    path::{Path, PathBuf},
    time::{SystemTime, UNIX_EPOCH},
};
#[path = "desktop_windows.rs"]
mod windows;
pub use windows::*;
include!(concat!(env!("OUT_DIR"), "/default_poses.rs"));

pub fn unpack_default_poses(output: &Path) -> io::Result<tempfile::TempDir> {
    let directory = tempfile::Builder::new()
        .prefix("bundled-poses-")
        .tempdir_in(output)?;
    for (name, data) in DEFAULT_POSES {
        let path = directory.path().join(name);
        fs::create_dir_all(path.parent().unwrap())?;
        fs::write(path, data)?;
    }
    Ok(directory)
}

#[derive(Clone)]
pub struct Desktop;
pub fn now_ms() -> u128 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis()
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SavedPose {
    pub name: String,
    pub path: PathBuf,
    pub thumbnail: Option<PathBuf>,
    pub modified: Option<std::time::SystemTime>,
}

pub fn saved_poses(folder: &Path, character: &str) -> Vec<SavedPose> {
    let Ok(files) = fs::read_dir(folder) else {
        return Vec::new();
    };
    let mut poses: Vec<_> = files
        .flatten()
        .filter_map(|file| {
            let path = file.path();
            if !super::uuu_pose::is_uuu(&path) && path.extension()?.to_str()? != "tsv" {
                return None;
            }
            let name = path
                .file_stem()?
                .to_str()?
                .trim_start_matches("pose-")
                .to_owned();
            let mut rows = io::BufReader::new(fs::File::open(&path).ok()?).lines();
            let header = rows.next()?.ok()?;
            let thumbnail = pose_thumbnail_path(&path);
            let thumbnail = thumbnail.is_file().then_some(thumbnail);
            let modified = file
                .metadata()
                .and_then(|metadata| metadata.modified())
                .ok();
            if super::uuu_pose::is_uuu(&path) {
                return super::uuu_pose::has_header(&header).then_some(SavedPose {
                    name,
                    path,
                    thumbnail,
                    modified,
                });
            }
            if header != super::uuu_pose::TSV_HEADER || rows.next()?.ok()?.is_empty() {
                return None;
            }
            if let Ok(metadata) = fs::read_to_string(sidecar(&path, ".metadata.tsv")) {
                if let Some(owner) = metadata.as_bytes().windows(6).find(|window| {
                    window[..2].eq_ignore_ascii_case(b"PC")
                        && window[2..].iter().all(u8::is_ascii_digit)
                }) {
                    if !owner.eq_ignore_ascii_case(character.as_bytes()) {
                        return None;
                    }
                } else if metadata.to_ascii_lowercase().contains("/beachbabes/")
                    && character != "PC0002"
                {
                    return None;
                }
            }
            Some(SavedPose {
                name,
                path,
                thumbnail,
                modified,
            })
        })
        .collect();
    poses.sort_by_key(|pose| pose.name.to_lowercase());
    poses
}

fn sidecar(p: &Path, suffix: &str) -> PathBuf {
    let mut path = p.as_os_str().to_os_string();
    path.push(suffix);
    path.into()
}

pub fn pose_thumbnail_path(pose: &Path) -> PathBuf {
    sidecar(pose, ".png")
}
pub fn stage_pose(source: &Path, target: &Path) -> io::Result<()> {
    if super::uuu_pose::is_uuu(source) {
        fs::write(
            target,
            super::uuu_pose::convert(&fs::read_to_string(source)?)?,
        )?;
    } else {
        fs::copy(source, target)?;
    }
    let metadata = sidecar(source, ".metadata.tsv");
    if metadata.is_file() {
        if let Err(error) = fs::copy(metadata, sidecar(target, ".metadata.tsv")) {
            let _ = fs::remove_file(target);
            return Err(error);
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn bundled_poses_can_be_selected_and_staged() {
        let output = tempfile::tempdir().unwrap();
        let library = unpack_default_poses(output.path()).unwrap();
        for (folder, character) in [
            ("cloud", "PC0000"),
            ("barret", "PC0001"),
            ("tifa", "PC0002"),
            ("aerith", "PC0003"),
            ("red", "PC0004"),
            ("yuffie", "PC0005"),
            ("cait", "PC0007"),
            ("zack", "PC0009"),
            ("sephiroth", "PC0010"),
            ("vincent", "PC0011"),
            ("cid", "PC0012"),
        ] {
            let poses = saved_poses(&library.path().join(folder), character);
            let bundled_count = DEFAULT_POSES
                .iter()
                .filter(|(name, _)| {
                    name.split_once('/').is_some_and(|(owner, file)| {
                        owner == folder && !file.ends_with(".metadata.tsv")
                    })
                })
                .count();
            assert_eq!(
                poses.len(),
                bundled_count,
                "Unusable bundled poses for {folder}"
            );
            assert!(
                !poses.is_empty(),
                "Missing default pose choices for {folder}"
            );
            for pose in poses {
                let staged = tempfile::tempdir_in(output.path()).unwrap();
                let target = staged.path().join("pose.tsv");
                stage_pose(&pose.path, &target).unwrap();
                let text = fs::read_to_string(&target).unwrap();
                assert_eq!(text.lines().next(), Some(crate::uuu_pose::TSV_HEADER));
                assert!(text.lines().count() > 1);
                let metadata = sidecar(&pose.path, ".metadata.tsv");
                if metadata.is_file() {
                    assert_eq!(
                        fs::read(sidecar(&target, ".metadata.tsv")).unwrap(),
                        fs::read(metadata).unwrap()
                    );
                }
            }
        }
    }
}
