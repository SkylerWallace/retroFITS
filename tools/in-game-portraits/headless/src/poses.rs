use serde_json::{Value, json};
use std::hash::{BuildHasher, RandomState};
type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
use std::{
    fs,
    io::{self, BufRead},
    path::{Path, PathBuf},
};
include!(concat!(env!("OUT_DIR"), "/default_poses.rs"));

fn canonical_pose_filename(filename: &str) -> &str {
    include_str!("../data/legacy-pose-filenames.tsv")
        .lines()
        .filter_map(|line| line.split_once('\t'))
        .find(|(legacy, _)| legacy.eq_ignore_ascii_case(filename))
        .map_or(filename, |(_, canonical)| canonical)
}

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

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SavedPose {
    pub name: String,
    pub path: PathBuf,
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
            if super::uuu_pose::is_uuu(&path) {
                return super::uuu_pose::has_header(&header).then_some(SavedPose { name, path });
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
            Some(SavedPose { name, path })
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

pub(crate) struct PortraitJob<'a> {
    pub index: usize,
    pub outfit: &'a Value,
    pub pose: Option<&'a Path>,
    pub pose_warning: Option<String>,
}

pub(crate) fn portrait_jobs<'a>(
    outfits: &'a [Value],
    settings: &Value,
    choices: &'a [(&str, Vec<SavedPose>)],
) -> Result<Vec<PortraitJob<'a>>> {
    let mut rotations: Vec<_> = choices
        .iter()
        .map(|(_, poses)| poses.iter().cycle())
        .collect();
    outfits
        .iter()
        .enumerate()
        .map(|(index, outfit)| {
            let character = outfit["character"].as_str().unwrap_or_default();
            let pool = choices.iter().position(|(owner, _)| *owner == character);
            let mut select = |selection: &str| match selection {
                "reference" => Some(None),
                "random" => Some(pool.and_then(|pool| rotations[pool].next()).map(|pose| pose.path.as_path())),
                filename => {
                    let filename = canonical_pose_filename(filename);
                    choices[pool?]
                        .1
                        .iter()
                        .find(|pose| {
                            pose.path
                                .file_name()
                                .and_then(|name| name.to_str())
                                .is_some_and(|name| name.eq_ignore_ascii_case(filename))
                        })
                        .map(|pose| Some(pose.path.as_path()))
                }
            };
            let mut job = PortraitJob { index, outfit, pose: None, pose_warning: None };
            let outfit_pose = outfit["portraitPose"].as_str();
            if let Some(pose) = outfit_pose.and_then(&mut select) {
                job.pose = pose;
                return Ok(job);
            }
            job.pose_warning = outfit_pose.map(|filename| {
                format!("Bundled portrait pose {filename} was not found for {character}. Using the character setting.")
            });
            let selection = settings["poses"]
                .get(character)
                .map_or(Some("random"), Value::as_str)
                .ok_or_else(|| format!("Invalid portrait pose for {character}. Use random, reference, or a saved pose filename."))?;
            job.pose = select(selection)
                .ok_or_else(|| format!("Saved portrait pose {selection} was not found for {character}."))?;
            Ok(job)
        })
        .collect()
}

pub(crate) fn read_settings(game: &Path) -> Result<Value> {
    let settings: Value = match fs::read(game.join("End/Mods/retroFITS-portraits.json")) {
        Ok(bytes) => {
            serde_json::from_slice(bytes.strip_prefix(&[0xef, 0xbb, 0xbf]).unwrap_or(&bytes))?
        }
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => json!({}),
        Err(error) => return Err(error.into()),
    };
    if !settings.is_object()
        || settings
            .get("poses")
            .is_some_and(|poses| !poses.is_object())
    {
        return Err(
            "retroFITS-portraits.json must contain an object, with an optional poses object."
                .into(),
        );
    }
    Ok(settings)
}

pub(crate) fn bundled_pose_choices(poses: &Path) -> Vec<(&'static str, Vec<SavedPose>)> {
    let characters = [
        ("cloud", "cloud", "PC0000"),
        ("barret", "barret", "PC0001"),
        ("tifa", "tifa", "PC0002"),
        ("aerith", "aerith", "PC0003"),
        ("redXIII", "red", "PC0004"),
        ("yuffie", "yuffie", "PC0005"),
        ("caitSith", "cait", "PC0007"),
        ("zack", "zack", "PC0009"),
        ("sephiroth", "sephiroth", "PC0010"),
        ("vincent", "vincent", "PC0011"),
        ("cid", "cid", "PC0012"),
    ];
    let random = RandomState::new();
    characters
        .iter()
        .map(|(character, folder, mesh)| {
            let mut candidates = saved_poses(&poses.join(folder), mesh);
            for index in (1..candidates.len()).rev() {
                let swap = random.hash_one((character, index)) % (index as u64 + 1);
                candidates.swap(index, swap as usize);
            }
            (*character, candidates)
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn outfit_pose_overrides_character_setting() {
        let choices = [(
            "tifa",
            vec![
                SavedPose {
                    name: "Tifa-ArmsCrossed-1".into(),
                    path: "tifa/Tifa-ArmsCrossed-1.tsv".into(),
                },
                SavedPose {
                    name: "Tifa-ThumbsUp-1".into(),
                    path: "tifa/Tifa-ThumbsUp-1.tsv".into(),
                },
            ],
        )];
        let outfits = [
            json!({"character": "tifa", "portraitPose": "TIFA-ARMSCROSSED-1.TSV"}),
            json!({"character": "tifa", "portraitPose": "POSE-TIFA-CROSSED-ARMS.TSV"}),
            json!({"character": "tifa", "portraitPose": "reference"}),
            json!({"character": "tifa", "portraitPose": "random"}),
            json!({"character": "tifa", "portraitPose": "pose-cloud-side-look.tsv"}),
            json!({"character": "tifa"}),
        ];
        let settings = json!({"poses": {"tifa": "pose-tifa-thumbs-up.tsv"}});
        let jobs = portrait_jobs(&outfits, &settings, &choices).unwrap();
        let crossed_arms = Some(choices[0].1[0].path.as_path());
        let thumbs_up = Some(choices[0].1[1].path.as_path());

        assert_eq!(jobs[0].pose, crossed_arms);
        assert_eq!(jobs[1].pose, crossed_arms);
        assert_eq!(jobs[2].pose, None);
        assert_eq!(jobs[3].pose, crossed_arms);
        assert_eq!(jobs[4].pose, thumbs_up);
        assert!(
            jobs[4]
                .pose_warning
                .as_deref()
                .unwrap()
                .contains("pose-cloud-side-look.tsv")
        );
        assert_eq!(jobs[5].pose, thumbs_up);
        assert!(
            jobs.iter()
                .enumerate()
                .all(|(i, job)| job.pose_warning.is_some() == (i == 4))
        );
    }

    #[test]
    fn bundled_poses_can_be_selected_and_staged() {
        let output = tempfile::tempdir().unwrap();
        let library = unpack_default_poses(output.path()).unwrap();
        let choices = bundled_pose_choices(library.path());
        for (folder, character) in [
            ("cloud", "cloud"),
            ("barret", "barret"),
            ("tifa", "tifa"),
            ("aerith", "aerith"),
            ("red", "redXIII"),
            ("yuffie", "yuffie"),
            ("cait", "caitSith"),
            ("zack", "zack"),
            ("sephiroth", "sephiroth"),
            ("vincent", "vincent"),
            ("cid", "cid"),
        ] {
            let (_, poses) = choices
                .iter()
                .find(|(owner, _)| *owner == character)
                .unwrap();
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
                let filename = pose.path.file_name().unwrap().to_str().unwrap();
                let outfits = [json!({ "character": character, "portraitPose": filename })];
                let jobs = portrait_jobs(&outfits, &json!({}), &choices).unwrap();
                assert_eq!(jobs[0].pose, Some(pose.path.as_path()));
                assert!(jobs[0].pose_warning.is_none());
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
