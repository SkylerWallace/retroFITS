use crate::{
    lighting::{self, Light, Preset},
    poses::{bundled_pose_choices, portrait_jobs, read_settings, stage_pose, unpack_default_poses},
};
use serde_json::{Value, json};
use std::{
    collections::VecDeque,
    ffi::{CString, c_char},
    fs,
    io::{self, Write},
    os::windows::ffi::OsStrExt,
    path::{Path, PathBuf},
    sync::mpsc,
    thread,
    time::Instant,
};

pub type Stage =
    extern "C" fn(u32, *const c_char, *const c_char, *const u16, usize, u32, *mut f64) -> u32;
pub type Render = extern "C" fn(u32, *const Light, usize, i32, u32, u32) -> u32;
pub type Progress = extern "C" fn(usize, usize, usize);
pub struct Capture {
    pub stage: Stage,
    pub render: Render,
    pub resident_limit: u32,
}

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const PORTRAIT_SIZE: u32 = 1024;
const CAPTURE_SCALE: u32 = 2;
const RENDER_SIZE: u32 = PORTRAIT_SIZE * CAPTURE_SCALE;

struct Portrait {
    directory: PathBuf,
    row: Value,
}

pub fn run(
    game: &Path,
    cache: &Path,
    output: &Path,
    capture: Capture,
    progress: Progress,
    publish_png: bool,
) -> Result<()> {
    let started = Instant::now();
    let mut report = json!({
        "backend": "native", "tracking": "face_chest", "captureScale": CAPTURE_SCALE,
        "poseSource": "bundled", "residentModelTarget": capture.resident_limit,
    });
    let regenerate = game.join("End/Mods/.retrofits-regenerate-portraits");
    let consume_regenerate = regenerate.is_file();
    let result = generate(game, cache, output, capture, progress, publish_png, &mut report);
    report["totalSeconds"] = json!(started.elapsed().as_secs_f64());
    if let Err(error) = &result {
        report["error"] = json!(error.to_string());
    }
    fs::write(
        output.join("benchmark.json"),
        serde_json::to_vec_pretty(&report)?,
    )?;
    result?;
    if consume_regenerate && report["queued"].as_u64().unwrap_or_default() > 0 {
        if let Err(error) = fs::remove_file(regenerate) {
            if error.kind() != io::ErrorKind::NotFound {
                return Err(error.into());
            }
        }
    }
    Ok(())
}

fn generate(
    game: &Path,
    cache: &Path,
    output: &Path,
    capture: Capture,
    progress: Progress,
    publish_png: bool,
    report: &mut Value,
) -> Result<()> {
    let catalog: Value = serde_json::from_slice(&fs::read(
        game.join("End/Mods/.retrofits-portrait-demo.json"),
    )?)?;
    let outfits = catalog["outfits"]
        .as_array()
        .ok_or("Missing portrait jobs")?;
    report["queued"] = json!(outfits.len());
    report["unsupported"] = catalog["unsupported"].clone();
    if outfits.is_empty() {
        report["outfits"] = json!([]);
        return Ok(());
    }
    let settings = read_settings(game)?;
    let lighting = lighting::preset(&settings)?;
    report["lighting"] = json!(lighting.name);
    let library = unpack_default_poses(output)?;
    let choices = bundled_pose_choices(library.path());
    let jobs = portrait_jobs(outfits, &settings, &choices)?;
    let total = jobs.len();
    let mut jobs = jobs.into_iter();
    let mut bake_log = fs::File::create(output.join("bake.log"))?;
    let light_rig = &lighting;
    let (rendered, baking) = mpsc::sync_channel::<Portrait>(2);
    progress(total, 0, 0);
    let rows = thread::scope(|scope| {
        let baker = scope.spawn(move || {
            let mut rows = Vec::with_capacity(total);
            let mut failed = 0;
            for mut portrait in baking {
                if portrait.row["error"].is_null() {
                    match export_portrait(&mut portrait, light_rig) {
                        Ok(image) => {
                            let started = Instant::now();
                            match publish_portrait(game, cache, &portrait.row, image, publish_png) {
                                Ok(path) => {
                                    let _ = writeln!(
                                        bake_log,
                                        "Installed {}: {path}",
                                        portrait.row["asset"]
                                    );
                                    portrait.row["publishedAsset"] = json!(path);
                                    if light_rig.name == "default" {
                                        let raw = portrait.directory.join("studio.png");
                                        match fs::remove_file(&raw) {
                                            Ok(()) => {
                                                let _ = writeln!(
                                                    bake_log,
                                                    "Removed raw PNG: {}",
                                                    raw.display()
                                                );
                                            }
                                            Err(error) => {
                                                let _ = writeln!(
                                                    bake_log,
                                                    "Could not remove raw PNG {}: {error}",
                                                    raw.display()
                                                );
                                            }
                                        }
                                    }
                                }
                                Err(error) => {
                                    let _ = writeln!(
                                        bake_log,
                                        "Failed to publish {}: {error}",
                                        portrait.row["asset"]
                                    );
                                    portrait.row["bakeError"] = json!(error.to_string());
                                }
                            }
                            portrait.row["bakeSeconds"] = json!(started.elapsed().as_secs_f64());
                        }
                        Err(error) => {
                            portrait.row["error"] = json!(error.to_string());
                        }
                    }
                }
                if portrait.row["publishedAsset"].is_null() {
                    failed += 1;
                }
                rows.push(portrait.row);
                progress(total, rows.len(), failed);
            }
            rows
        });
        let mut slots: VecDeque<_> = (0..capture.resident_limit).collect();
        let mut staged = VecDeque::new();
        let refill = (capture.resident_limit as usize / 2).max(1);
        let mut load_count = slots.len();
        let mut startup_wait = 0.;
        loop {
            let load_start = Instant::now();
            for job in jobs.by_ref().take(load_count) {
                let slot = slots.pop_front().expect("portrait slot available");
                let mut portrait = Portrait {
                    directory: output.join((job.index + 1).to_string()),
                    row: job.outfit.clone(),
                };
                if let Some(warning) = job.pose_warning {
                    portrait.row["poseWarning"] = json!(warning);
                }
                let started = Instant::now();
                let mut title_wait = 0.;
                if let Err(error) = stage_portrait(
                    &mut portrait,
                    job.pose,
                    slot,
                    capture.stage,
                    lighting.name == "default",
                    &mut title_wait,
                ) {
                    portrait.row["error"] = json!(error.to_string());
                }
                startup_wait += title_wait;
                portrait.row["stageSeconds"] =
                    json!((started.elapsed().as_secs_f64() - title_wait).max(0.));
                staged.push_back((slot, portrait));
            }
            if load_count == capture.resident_limit as usize {
                report["initialModels"] = json!(staged.len());
                report["initialLoadSeconds"] =
                    json!((load_start.elapsed().as_secs_f64() - startup_wait).max(0.));
            }
            if staged.is_empty() {
                break;
            }
            for _ in 0..refill {
                let Some((slot, mut portrait)) = staged.pop_front() else {
                    break;
                };
                if portrait.row["error"].is_null() {
                    let started = Instant::now();
                    if let Err(error) = render_portrait(slot, capture.render, &lighting) {
                        portrait.row["error"] = json!(error.to_string());
                    }
                    portrait.row["captureSeconds"] = json!(started.elapsed().as_secs_f64());
                }
                slots.push_back(slot);
                rendered
                    .send(portrait)
                    .map_err(|_| "The portrait export worker stopped unexpectedly.")?;
            }
            load_count = refill;
        }
        report["startupWaitSeconds"] = json!(startup_wait);
        drop(rendered);
        baker
            .join()
            .map_err(|_| "The portrait export worker panicked.")
    })?;
    let failed = rows.iter().any(|row| row["publishedAsset"].is_null());
    report["outfits"] = json!(rows);
    if failed {
        return Err(
            "Native portrait generation failed. See benchmark.json, bake.log, and retroFITS.log."
                .into(),
        );
    }
    Ok(())
}

fn stage_portrait(
    portrait: &mut Portrait,
    pose: Option<&Path>,
    slot: u32,
    stage: Stage,
    studio_lighting: bool,
    title_wait: &mut f64,
) -> Result<()> {
    fs::create_dir_all(&portrait.directory)?;
    let staged_pose = portrait.directory.join("pose.tsv");
    if let Some(pose) = pose {
        stage_pose(pose, &staged_pose)?;
        portrait.row["pose"] = json!(pose.file_name().and_then(|name| name.to_str()));
    }
    let mesh = portrait.row["mesh"]
        .as_str()
        .filter(|name| crate::valid_object(name))
        .ok_or("Missing or invalid portrait mesh")?;
    let mesh = CString::new(mesh)?;
    let character = CString::new(portrait.row["character"].as_str().unwrap_or_default())?;
    let wide: Vec<_> = portrait.directory.as_os_str().encode_wide().collect();
    let prepare = |wait: &mut f64| {
        stage(
            slot,
            mesh.as_ptr(),
            character.as_ptr(),
            wide.as_ptr(),
            wide.len(),
            u32::from(studio_lighting),
            wait,
        )
    };
    let mut result = prepare(title_wait);
    if result == 3 && !portrait.row["pose"].is_null() {
        portrait.row["incompatiblePose"] = portrait.row["pose"].take();
        fs::remove_file(staged_pose)?;
        result = prepare(&mut 0.);
    }
    match result {
        0 => Ok(()),
        2 => Err("Timed out waiting for the visible title menu on the game thread.".into()),
        _ => Err("The game could not stage the portrait. See retroFITS.log.".into()),
    }
}

fn render_portrait(slot: u32, render: Render, lighting: &Preset<'_>) -> Result<()> {
    let result = render(
        slot,
        lighting.lights.as_ptr(),
        lighting.lights.len(),
        RENDER_SIZE as i32,
        lighting.night_grade,
        u32::from(lighting.name == "default"),
    );
    if result != 0 {
        return Err("The game could not render the portrait. See retroFITS.log.".into());
    }
    Ok(())
}

fn export_portrait(portrait: &mut Portrait, lighting: &Preset<'_>) -> Result<image::RgbaImage> {
    let started = Instant::now();
    let image = if lighting.name == "default" {
        export_studio_image(&portrait.directory)?
    } else {
        export_offscreen_image(&portrait.directory, lighting.night_grade != 0)?
    };
    let foreground = image.pixels().filter(|pixel| pixel[3] >= 128).count();
    if foreground < (PORTRAIT_SIZE * PORTRAIT_SIZE / 50) as usize {
        return Err("The staged outfit is too small or cropped out of the portrait.".into());
    }
    let file = portrait.directory.join("portrait.png");
    image.save(&file)?;
    portrait.row["portrait"] = json!(file);
    portrait.row["pngExportSeconds"] = json!(started.elapsed().as_secs_f64());
    Ok(image)
}

fn export_studio_image(directory: &Path) -> Result<image::RgbaImage> {
    let color = image::open(directory.join("studio.png"))?.into_rgba8();
    let depth = image::open(directory.join("studio-depth.hdr"))?.into_rgb32f();
    // The game crops screenshot color at source. Use the same crop on the depth target.
    const FULL_SIZE: (u32, u32) = (5120, 2880);
    const CROP_TOP: u32 = 220;
    if color.dimensions() != (RENDER_SIZE, RENDER_SIZE) || depth.dimensions() != FULL_SIZE {
        return Err("The studio viewport returned the wrong resolution.".into());
    }
    let crop_left = (FULL_SIZE.0 - RENDER_SIZE) / 2;
    let image =
        crate::capture::resample_with_coverage(&color, PORTRAIT_SIZE, PORTRAIT_SIZE, |x, y| {
            let distance = depth.get_pixel(x + crop_left, y + CROP_TOP)[0];
            let visible = distance > 0. && distance < 4096.;
            if visible { 1. } else { 0. }
        });
    if image.pixels().all(|pixel| pixel[3] == 255) {
        return Err(
            "The studio depth pass did not separate the outfit from its background.".into(),
        );
    }
    Ok(image)
}

fn export_offscreen_image(directory: &Path, graded: bool) -> Result<image::RgbaImage> {
    let mask = image::open(directory.join("scene.png"))?.into_rgba8();
    let depth = if graded {
        Some(image::open(directory.join("depth.hdr"))?.into_rgb32f())
    } else {
        None
    };
    let color = if graded {
        image::open(directory.join("graded.png"))?.into_rgba8()
    } else {
        let hdr = image::open(directory.join("color.hdr"))?.into_rgb32f();
        let exposure = portrait_exposure(&hdr, &mask);
        image::RgbaImage::from_fn(hdr.width(), hdr.height(), |x, y| {
            let [r, g, b] = hdr
                .get_pixel(x, y)
                .0
                .map(|sample| tone_map(sample * exposure));
            image::Rgba([r, g, b, 255])
        })
    };
    if mask.dimensions() != (RENDER_SIZE, RENDER_SIZE)
        || color.dimensions() != mask.dimensions()
        || depth
            .as_ref()
            .is_some_and(|depth| depth.dimensions() != mask.dimensions())
    {
        return Err("The portrait render target returned the wrong resolution.".into());
    }
    // SceneColor HDR stores inverse opacity in the render target alpha.
    Ok(crate::capture::resample_with_coverage(
        &color,
        PORTRAIT_SIZE,
        PORTRAIT_SIZE,
        |x, y| {
            if let Some(depth) = &depth {
                let distance = depth.get_pixel(x, y)[0];
                if distance > 0. && distance < 65_000. {
                    return 1.;
                }
            }
            f64::from(255 - mask.get_pixel(x, y)[3]) / 255.
        },
    ))
}

fn publish_portrait(
    game: &Path,
    cache: &Path,
    row: &Value,
    image: image::RgbaImage,
    publish_png: bool,
) -> Result<String> {
    if publish_png {
        crate::portrait_bank::publish_png(game, cache, row, &image)
    } else {
        crate::portrait_bank::bake(game, cache, row, image)
    }
}

fn tone_map(linear: f32) -> u8 {
    let linear = linear.max(0.);
    let mapped = linear / (1. + linear);
    let srgb = if mapped <= 0.0031308 {
        mapped * 12.92
    } else {
        1.055 * mapped.powf(1. / 2.4) - 0.055
    };
    (srgb * 255.).round() as u8
}

fn portrait_exposure(hdr: &image::Rgb32FImage, mask: &image::RgbaImage) -> f32 {
    let mut highlights: Vec<_> = hdr
        .pixels()
        .zip(mask.pixels())
        .step_by(29)
        .filter_map(|(color, alpha)| {
            let brightest = color.0.into_iter().fold(0., f32::max);
            (alpha[3] < 128 && brightest.is_finite()).then_some(brightest)
        })
        .collect();
    if highlights.is_empty() {
        return 1.;
    }
    let percentile = (highlights.len() - 1) * 9 / 10;
    let (_, high, _) = highlights.select_nth_unstable_by(percentile, f32::total_cmp);
    (2. / high.max(0.01)).clamp(0.00005, 4.)
}
