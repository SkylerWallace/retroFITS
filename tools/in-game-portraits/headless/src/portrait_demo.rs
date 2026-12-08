use crate::{
    bridge::{Bridge, Lease, StudioInstance},
    capture::{self, Capture},
    desktop::{self, Desktop},
    frame::Frame,
    installation, setup, valid_object,
};
use serde_json::{Value, json};
use std::{
    collections::VecDeque,
    fs,
    hash::{BuildHasher, RandomState},
    io::Write,
    num::NonZeroUsize,
    os::windows::process::CommandExt,
    path::{Path, PathBuf},
    process::{ChildStdin, Command, Stdio},
    sync::mpsc,
    thread,
    time::{Duration, Instant},
};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const CAPTURE_SCALE: u32 = 2;
const DEFAULT_BATCH_SIZE: usize = 8;

struct Staging {
    size: usize,
    conveyor: bool,
    half_refill: bool,
    show_models: bool,
    bake_templates: bool,
    wait_for_startup: bool,
}

type ExportWorker = thread::JoinHandle<std::result::Result<(String, f64), String>>;

fn finish_export(
    report: &mut Value,
    pending: &mut Option<(usize, ExportWorker)>,
    bake_input: &mut Option<ChildStdin>,
) {
    if let Some((index, worker)) = pending.take() {
        let row = &mut report["outfits"][index];
        match worker.join() {
            Ok(Ok((file, elapsed))) => {
                row["portrait"] = json!(file);
                row["pngExportSeconds"] = json!(elapsed);
                if bake_input.is_some() {
                    let usable = image::open(&file).is_ok_and(|image| {
                        crate::portrait_bank::has_visible_color(&image.into_rgba8())
                    });
                    if !usable {
                        row["error"] = json!("Capture contains an unlit silhouette");
                    }
                }
                if row["error"].is_null() {
                    if let Some(input) = bake_input {
                        let result = serde_json::to_writer(&mut *input, row)
                            .map_err(std::io::Error::other)
                            .and_then(|()| input.write_all(b"\n"));
                        if let Err(error) = result {
                            row["bakeError"] = json!(error.to_string());
                        }
                    }
                }
            }
            Ok(Err(error)) => row["error"] = json!(error),
            Err(_) => row["error"] = json!("The PNG export worker stopped unexpectedly."),
        }
    }
}

pub fn replay(args: &[PathBuf]) -> Result<()> {
    let [color, depth, output] = args else {
        return Err(
            "Usage: retrofits-portraits --portrait-demo-replay COLOR_PNG DEPTH_HDR OUTPUT_DIRECTORY".into(),
        );
    };
    fs::create_dir_all(output)?;
    let capture = Capture {
        portrait: true,
        transparent: true,
        ..Capture::default()
    };
    let mut seconds = Vec::new();
    for index in 1..=5 {
        let start = Instant::now();
        capture::save(
            color,
            depth,
            None,
            &output.join(format!("replay-{index}.png")),
            &capture,
            false,
        )?;
        seconds.push(start.elapsed().as_secs_f64());
    }
    fs::write(
        output.join("benchmark.json"),
        serde_json::to_vec_pretty(&json!({
            "mode": "recorded color and depth, composite and PNG write only",
            "color": color,
            "depth": depth,
            "seconds": seconds,
        }))?,
    )?;
    Ok(())
}

fn request(
    bridge: &Bridge,
    lease: &Lease,
    action: &str,
    shot: bool,
    pose: Option<&Path>,
) -> Result<String> {
    request_with_reply(bridge, lease, action, shot, pose).map(|(id, _)| id)
}

fn request_with_reply(
    bridge: &Bridge,
    lease: &Lease,
    action: &str,
    shot: bool,
    pose: Option<&Path>,
) -> Result<(String, String)> {
    let id = bridge.send_with(action, Some(lease), |folder, id| {
        if let Some(path) = pose {
            desktop::stage_pose(path, &folder.join(format!("studio-pose-{id}.tsv")))?;
        }
        Ok(if shot || pose.is_some() {
            format!(" {id}")
        } else {
            String::new()
        })
    })?;
    let deadline = Instant::now() + Duration::from_secs(15);
    while Instant::now() < deadline {
        if let Some(reply) = bridge.reply(&id) {
            return Ok((id, reply?));
        }
        thread::sleep(Duration::from_millis(20));
    }
    bridge.withdraw(&id);
    Err(format!("Rebirth timed out on {action}.").into())
}

pub fn run(args: &[PathBuf]) -> Result<()> {
    let [game, manifest, poses, output, flags @ ..] = args else {
        return Err(
            "Usage: retrofits-portraits --portrait-demo GAME_ROOT CATALOG_JSON POSES_DIRECTORY OUTPUT_DIRECTORY [--full-frame] [--conveyor | --half-refill] [--batch-size=N] [--show-models] [--bake-templates]".into(),
        );
    };
    let mut crop_region = true;
    let mut staging = Staging {
        size: DEFAULT_BATCH_SIZE,
        conveyor: false,
        half_refill: false,
        show_models: false,
        bake_templates: false,
        wait_for_startup: false,
    };
    for flag in flags {
        match flag.to_str() {
            Some("--full-frame") => crop_region = false,
            Some("--crop-region") => crop_region = true,
            Some("--conveyor") => staging.conveyor = true,
            Some("--half-refill") => staging.half_refill = true,
            Some("--show-models") => staging.show_models = true,
            Some("--bake-templates") => staging.bake_templates = true,
            Some("--wait-for-startup") => staging.wait_for_startup = true,
            Some(flag) if flag.starts_with("--batch-size=") => {
                staging.size = flag["--batch-size=".len()..]
                    .parse::<NonZeroUsize>()
                    .map_err(|_| "Batch size must be a positive integer.")?
                    .get();
            }
            _ => return Err(format!("Unknown portrait demo option {}", flag.display()).into()),
        }
    }
    if staging.half_refill && (staging.conveyor || staging.size != 8) {
        return Err(
            "--half-refill requires eight slots and cannot be combined with --conveyor.".into(),
        );
    }
    fs::create_dir_all(output)?;
    let started = Instant::now();
    let mods = game.join("End").join("Mods");
    let regenerate = mods.join(".retrofits-regenerate-portraits");
    let consume_regenerate =
        staging.wait_for_startup && staging.bake_templates && regenerate.is_file();
    let mut report =
        json!({ "outfits": [], "skipped": [], "captureScale": CAPTURE_SCALE, "maxQuality": false });
    report["engineColorCrop"] = json!(crop_region);
    report["stagingMode"] = json!(if staging.half_refill {
        "half-refill"
    } else if staging.conveyor {
        "conveyor"
    } else {
        "batch"
    });
    report["residentModelTarget"] = json!(staging.size);
    report["coverEnabled"] = json!(!staging.show_models);
    let result = generate(
        game,
        manifest,
        poses,
        output,
        crop_region,
        staging,
        &mut report,
    );
    report["totalSeconds"] = json!(started.elapsed().as_secs_f64());
    if let Err(error) = &result {
        report["error"] = json!(error.to_string());
    }
    fs::write(
        output.join("benchmark.json"),
        serde_json::to_vec_pretty(&report)?,
    )?;
    if result.is_ok() && consume_regenerate && report["queued"].as_u64().unwrap_or(0) > 0 {
        fs::remove_file(regenerate)?;
    }
    result
}

fn generate(
    game: &Path,
    manifest: &Path,
    poses: &Path,
    output: &Path,
    crop_region: bool,
    staging: Staging,
    report: &mut Value,
) -> Result<()> {
    let catalog: Value = serde_json::from_slice(&fs::read(manifest)?)?;
    let outfits = catalog["outfits"]
        .as_array()
        .ok_or("Missing outfits array.")?;
    report["unsupported"] = catalog["unsupported"].clone();
    report["queued"] = json!(outfits.len());
    if outfits.is_empty() {
        return Ok(());
    }
    let settings_path = game
        .join("End")
        .join("Mods")
        .join("retroFITS-portraits.json");
    let settings: Value = match fs::read(&settings_path) {
        Ok(bytes) => {
            let bytes = bytes.strip_prefix(&[0xef, 0xbb, 0xbf]).unwrap_or(&bytes);
            serde_json::from_slice(bytes)?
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
    let lighting = settings
        .get("lighting")
        .map_or(Some("vanilla"), Value::as_str)
        .filter(|lighting| {
            matches!(
                *lighting,
                "vanilla"
                    | "soft"
                    | "neutral"
                    | "gold"
                    | "gold_bright"
                    | "blue_daylight"
                    | "amber_softbox"
                    | "cool_rim"
                    | "side"
            )
        })
        .ok_or("Unknown lighting preset in retroFITS-portraits.json.")?;
    report["lighting"] = json!(lighting);
    let characters = [
        ("cloud", "cloud", "PC0000"),
        ("barret", "barret", "PC0001"),
        ("tifa", "tifa", "PC0002"),
        ("aerith", "aerith", "PC0003"),
        ("redXIII", "red", "PC0004"),
        ("yuffie", "yuffie", "PC0005"),
        ("caitSith", "cait", "PC0007"),
    ];
    let poses = match settings.get("poseDirectory") {
        None => poses,
        Some(value) => {
            let path = Path::new(value.as_str().ok_or("poseDirectory must be a string.")?);
            if !path.is_absolute() || !path.is_dir() {
                return Err("poseDirectory must be an existing absolute directory.".into());
            }
            path
        }
    };
    let choices: Vec<_> = characters
        .iter()
        .map(|(character, folder, mesh)| {
            (*character, desktop::saved_poses(&poses.join(folder), mesh))
        })
        .collect();
    let random = RandomState::new();
    let jobs: Vec<_> = outfits
        .iter()
        .enumerate()
        .map(|(index, outfit)| {
            let candidates = choices
                .iter()
                .find(|(character, _)| outfit["character"] == *character)
                .map(|(_, poses)| poses.as_slice())
                .unwrap_or_default();
            let character = outfit["character"].as_str().unwrap_or_default();
            let selection = settings["poses"].get(character).map_or(Some("random"), Value::as_str)
                .ok_or_else(|| format!("Invalid portrait pose for {character}. Use random, reference, or a saved pose filename."))?;
            let pose = match selection {
                "reference" => None,
                "random" if candidates.is_empty() => None,
                "random" => Some(&candidates[random.hash_one(index) as usize % candidates.len()].path),
                filename => Some(&candidates.iter().find(|pose| {
                    pose.path.file_name().and_then(|name| name.to_str())
                        .is_some_and(|name| name.eq_ignore_ascii_case(filename))
                }).ok_or_else(|| format!("Saved portrait pose {filename} was not found for {character}."))?.path),
            };
            Ok::<_, Box<dyn std::error::Error>>((index, outfit, pose))
        })
        .collect::<Result<_>>()?;
    if jobs.is_empty() {
        return Ok(());
    }
    if staging.bake_templates
        && jobs.iter().any(|(_, outfit, _)| {
            outfit["name"].as_str().is_none()
                || ["profile", "character", "asset"]
                    .iter()
                    .any(|key| outfit[*key].as_str().is_none_or(str::is_empty))
        })
    {
        return Err(
            "Baking requires outfit identities from the retroFITS portrait catalog.".into(),
        );
    }
    let _instance = StudioInstance::acquire()?;
    let home = setup::app_data_dir()?;
    let start = Instant::now();
    let bridge = installation::attach_running(&home, game)?;
    report["attachSeconds"] = json!(start.elapsed().as_secs_f64());
    let lease = Lease::start(bridge.folder())?;
    if staging.wait_for_startup {
        let start = Instant::now();
        loop {
            let (_, status) =
                request_with_reply(&bridge, &lease, "portrait_startup_ready", false, None)?;
            if status.trim() == "ready" {
                break;
            }
            if start.elapsed() > Duration::from_secs(600) {
                return Err("Rebirth did not reach the title menu or a playable world.".into());
            }
            thread::sleep(Duration::from_millis(500));
        }
        report["startupWaitSeconds"] = json!(start.elapsed().as_secs_f64());
    }
    let cover = Frame::for_game(Some(game.to_owned()))?;
    if !staging.show_models {
        cover.begin_progress(jobs.len());
    }
    let viewport_geometry = || {
        if staging.show_models {
            cover.geometry()
        } else {
            cover.cover()
        }
    };
    let deadline = Instant::now() + Duration::from_secs(5);
    while viewport_geometry().is_none() {
        if Instant::now() >= deadline {
            return Err("Could not prepare the Rebirth viewport.".into());
        }
        thread::sleep(Duration::from_millis(50));
    }
    let covered = Instant::now();
    let desktop = Desktop;
    let mut pending = None;
    let mut baker = if staging.bake_templates {
        let log = fs::File::create(output.join("bake.log"))?;
        Some(
            Command::new(std::env::current_exe()?)
                .arg("--portrait-template-worker")
                .arg(game)
                .stdin(Stdio::piped())
                .stdout(log.try_clone()?)
                .stderr(log)
                .creation_flags(0x0800_0000)
                .spawn()?,
        )
    } else {
        None
    };
    let mut bake_input = baker.as_mut().and_then(|child| child.stdin.take());
    let update_progress = |report: &Value, pending: &Option<(usize, ExportWorker)>| {
        if !staging.show_models {
            let outfits = report["outfits"].as_array().unwrap();
            let finished = outfits.len() - usize::from(pending.is_some());
            let failed = outfits[..finished]
                .iter()
                .filter(|row| row["error"].is_string())
                .count();
            cover.update_progress(finished, failed);
        }
    };
    let stage = |ordinal: usize, refill: bool| {
        let (index, outfit, pose) = jobs[ordinal];
        let mesh = outfit["mesh"]
            .as_str()
            .filter(|mesh| valid_object(mesh))
            .ok_or("Invalid skeletal mesh path.")?;
        viewport_geometry().ok_or("Rebirth viewport is no longer available.")?;
        let start = Instant::now();
        let action = if staging.half_refill {
            if refill {
                "batch_append_frozen"
            } else {
                "batch_stage_frozen"
            }
        } else if refill {
            "batch_refill"
        } else {
            "batch_stage"
        };
        let (_, status) = request_with_reply(
            &bridge,
            &lease,
            &format!(
                "{action} {} {mesh}{}",
                index + 1,
                if pose.is_none() { " reference" } else { "" }
            ),
            false,
            pose.map(PathBuf::as_path),
        )?;
        let used_reference = status.trim() == "reference_fallback";
        let prepared = Instant::now();
        Ok::<_, Box<dyn std::error::Error>>((
            index,
            outfit,
            pose,
            used_reference,
            prepared.duration_since(start).as_secs_f64(),
            prepared,
        ))
    };
    let batch = (|| -> Result<()> {
        let mut remaining = 0..jobs.len();
        let mut staged = VecDeque::with_capacity(staging.size.min(jobs.len()));
        let mut group = 0;
        while !remaining.is_empty() {
            request(
                &bridge,
                &lease,
                &format!("lighting {lighting}"),
                false,
                None,
            )?;
            let loading_start = Instant::now();
            for job in remaining.by_ref().take(staging.size) {
                staged.push_back(stage(job, false)?);
            }
            if staged.is_empty() {
                break;
            }
            group += 1;
            if group == 1 {
                report["initialLoadSeconds"] = json!(loading_start.elapsed().as_secs_f64());
                report["initialModels"] = json!(staged.len());
            }
            let mut completed = Vec::new();
            while let Some((index, outfit, pose, used_reference, load_seconds, prepared)) =
                staged.pop_front()
            {
                let start = Instant::now();
                let mut row = json!({ "name": outfit["name"], "mesh": outfit["mesh"],
                        "pose": if used_reference { None } else { pose },
                        "profile": outfit["profile"], "character": outfit["character"], "asset": outfit["asset"],
                        "group": group, "stagedBeforeSelectionSeconds": prepared.elapsed().as_secs_f64() });
                if used_reference {
                    row["incompatiblePose"] = json!(pose);
                }
                let shot = (|| -> Result<()> {
                    let geometry =
                        viewport_geometry().ok_or("Rebirth viewport is no longer available.")?;
                    let mut viewport = geometry.split(',').take(2).collect::<Vec<_>>().join(",");
                    let mut full_depth_size = None;
                    if crop_region {
                        let (width, height) =
                            viewport.split_once(',').ok_or("Invalid viewport size")?;
                        let width = width.parse::<u32>()? * CAPTURE_SCALE;
                        let height = height.parse::<u32>()? * CAPTURE_SCALE;
                        let (left, top, side) = capture::portrait_crop(width, height);
                        viewport.push_str(&format!(":crop,{left},{top},{side}"));
                        full_depth_size = Some((width, height));
                        row["requestedColorSize"] = json!([side, side]);
                    }
                    let select = format!("batch_select {}", index + 1);
                    let deadline = Instant::now() + Duration::from_secs(8);
                    loop {
                        let (_, reply) = request_with_reply(&bridge, &lease, &select, false, None)?;
                        if reply.trim() != "waiting" {
                            break;
                        }
                        if Instant::now() >= deadline {
                            return Err(
                                "The staged portrait did not finish turning and settling.".into()
                            );
                        }
                        thread::sleep(Duration::from_millis(40));
                    }
                    row["loadSeconds"] = json!(load_seconds);
                    row["rigHandoffSeconds"] = json!(start.elapsed().as_secs_f64());
                    if viewport_geometry().as_deref() != Some(&geometry) {
                        return Err("The viewport changed during outfit loading.".into());
                    }
                    let shot_start = Instant::now();
                    let capture = Capture {
                        started: desktop::now_ms(),
                        name: format!("outfit-{:03}", index + 1),
                        folder: output.to_owned(),
                        portrait: true,
                        transparent: true,
                        full_depth_size,
                        signal_color_ready: true,
                        ..Capture::default()
                    };
                    let id = request(
                        &bridge,
                        &lease,
                        &format!("screenshot {CAPTURE_SCALE}:ready {viewport}"),
                        true,
                        None,
                    )?;
                    row["captureRequestSeconds"] = json!(shot_start.elapsed().as_secs_f64());
                    let wait_start = Instant::now();
                    finish_export(report, &mut pending, &mut bake_input);
                    update_progress(report, &pending);
                    let (matched, ready) = mpsc::channel();
                    let scripts = bridge.folder().to_owned();
                    let desktop = desktop.clone();
                    let shot_id = id.clone();
                    let worker = thread::Builder::new()
                        .name("portrait-export".into())
                        .spawn(move || {
                            let mut export_start = None;
                            let result = desktop.export_with(
                                &scripts,
                                &shot_id,
                                &capture,
                                None,
                                Duration::from_millis(40),
                                |color_wait| {
                                    export_start = Some(Instant::now());
                                    let _ = matched.send(color_wait);
                                },
                            );
                            result.map(|file| (file, export_start.unwrap().elapsed().as_secs_f64()))
                        })?;
                    pending = Some((report["outfits"].as_array().unwrap().len(), worker));
                    let matched = ready.recv();
                    row["captureFileWaitSeconds"] = json!(wait_start.elapsed().as_secs_f64());
                    if let Ok(Some(color_wait)) = matched {
                        row["colorReadyWaitSeconds"] = json!(color_wait.as_secs_f64());
                        row["depthAfterColorSeconds"] = json!(
                            wait_start
                                .elapsed()
                                .saturating_sub(color_wait)
                                .as_secs_f64()
                        );
                    }
                    let acknowledge_start = Instant::now();
                    request(
                        &bridge,
                        &lease,
                        &format!("screenshot_done {id}"),
                        false,
                        None,
                    )?;
                    row["captureAcknowledgeSeconds"] =
                        json!(acknowledge_start.elapsed().as_secs_f64());
                    let measurement = bridge
                        .folder()
                        .join(format!("studio-portrait-angle-{id}.txt"));
                    if let Ok(value) = fs::read_to_string(&measurement) {
                        let _ = fs::remove_file(measurement);
                        let mut fields = value.split_whitespace();
                        row["facingErrorDegrees"] = json!(
                            fields
                                .next()
                                .ok_or("Missing facing measurement")?
                                .parse::<f64>()?
                        );
                        if let Some(frozen) = fields.next() {
                            row["physicsFrozen"] = json!(frozen.parse::<bool>()?);
                            row["parkedPhysicsMotionSamples"] = json!(
                                fields
                                    .next()
                                    .ok_or("Missing physics sample count")?
                                    .parse::<u32>()?
                            );
                            row["physicsFrozenBeforeSelection"] = json!(
                                fields
                                    .next()
                                    .ok_or("Missing staged freeze status")?
                                    .parse::<bool>()?
                            );
                            if let Some(oriented) = fields.next() {
                                row["orientedBeforeSelection"] = json!(oriented.parse::<bool>()?);
                            }
                        }
                    } else if matched.is_ok() {
                        return Err(
                            "The bridge did not verify the model's capture orientation.".into()
                        );
                    }
                    row["captureSeconds"] = json!(shot_start.elapsed().as_secs_f64());
                    Ok(())
                })();
                if let Err(error) = shot {
                    row["error"] = json!(error.to_string());
                }
                row["totalSeconds"] = json!(start.elapsed().as_secs_f64());
                report["outfits"].as_array_mut().unwrap().push(row);
                update_progress(report, &pending);
                if staging.half_refill {
                    completed.push((index + 1).to_string());
                    if completed.len() == 4 && !staged.is_empty() {
                        request(
                            &bridge,
                            &lease,
                            &format!("batch_release {}", completed.join(",")),
                            false,
                            None,
                        )?;
                        completed.clear();
                        for job in remaining.by_ref().take(4) {
                            staged.push_back(stage(job, true)?);
                        }
                    }
                } else if staging.conveyor {
                    if let Some(job) = remaining.next() {
                        staged.push_back(stage(job, true)?);
                    } else if !staged.is_empty() {
                        request(&bridge, &lease, "batch_retire", false, None)?;
                    }
                }
            }
            request(&bridge, &lease, "end_studio", false, None)?;
        }
        Ok(())
    })();
    if batch.is_err() {
        let _ = request(&bridge, &lease, "end_studio", false, None);
    }
    drop(lease);
    if batch.is_err() {
        // Give the bridge watchdog time to restore the preview if cleanup failed.
        thread::sleep(Duration::from_secs(8));
    }
    report["activeSeconds"] = json!(covered.elapsed().as_secs_f64());
    let drain = Instant::now();
    finish_export(report, &mut pending, &mut bake_input);
    update_progress(report, &pending);
    report["exportDrainSeconds"] = json!(drain.elapsed().as_secs_f64());
    if !staging.show_models {
        report["coveredSeconds"] = json!(covered.elapsed().as_secs_f64());
    }
    drop(cover);
    drop(bake_input);
    if let Some(mut baker) = baker {
        let drain = Instant::now();
        let status = baker.wait()?;
        report["bakeDrainSeconds"] = json!(drain.elapsed().as_secs_f64());
        if !status.success()
            || report["outfits"]
                .as_array()
                .unwrap()
                .iter()
                .any(|row| row["bakeError"].is_string())
        {
            return Err(
                "One or more portrait bakes failed. See bake.log and benchmark.json.".into(),
            );
        }
    }
    batch?;
    if report["outfits"]
        .as_array()
        .unwrap()
        .iter()
        .any(|row| row["error"].is_string())
    {
        return Err("One or more captures failed. See benchmark.json.".into());
    }
    Ok(())
}
