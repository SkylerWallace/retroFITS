use std::{
    fs,
    io::{self, BufRead},
    path::{Path, PathBuf},
    time::{SystemTime, UNIX_EPOCH},
};
#[path = "desktop_windows.rs"]
mod windows;
pub use windows::*;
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
