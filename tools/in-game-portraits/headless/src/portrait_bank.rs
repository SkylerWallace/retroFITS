use serde_json::{Value, json};
use sha1::{Digest, Sha1};
use std::{fs, io, path::Path};
use windows_sys::Win32::Storage::FileSystem::{MOVEFILE_REPLACE_EXISTING, MoveFileExW};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const PIXELS: usize = 1024 * 1024 * 4;
const BLOCK_SIZE: usize = 65536;

const TEMPLATE_NAME: &str = "RetroFITSPortraits_351909bc98ef";
const OBJECT: &str = "Portrait_001";
const TOC: &[u8] = include_bytes!(
    "../data/portrait-template/RetroFITSPortraits_351909bc98efEnd-WindowsNoEditor.utoc"
);
const HEADER: &[u8] = include_bytes!("../data/portrait-template/0.bin");
const METADATA: &[u8] = include_bytes!("../data/portrait-template/1.bin");

fn le32(bytes: &[u8], offset: usize) -> usize {
    u32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap()) as usize
}

fn replace(bytes: &mut [u8], from: &[u8], to: &[u8]) -> Result<()> {
    if from.len() != to.len() {
        return Err("Template replacement changes field length".into());
    }
    let pos = bytes
        .windows(from.len())
        .position(|part| part == from)
        .ok_or("Expected field is missing from the portrait template")?;
    bytes[pos..pos + to.len()].copy_from_slice(to);
    Ok(())
}

fn package_id(name: &str) -> [u8; 8] {
    cityhasher::hash::<u64>(
        name.to_ascii_lowercase()
            .encode_utf16()
            .flat_map(u16::to_le_bytes)
            .collect::<Vec<_>>(),
    )
    .to_le_bytes()
}

fn mount_stub(name: &str) -> Result<Vec<u8>> {
    const PAK: &[u8] = include_bytes!(
        "../data/portrait-template/RetroFITSPortraits_351909bc98efEnd-WindowsNoEditor.pak"
    );
    // Preserve the known-good V11 mount stub and its indices. Only the
    // primary index mount path and its footer hash change.
    let mut pak = PAK.to_vec();
    let footer = pak.len() - 204;
    let offset = le32(&pak, footer + 8);
    let size = le32(&pak, footer + 16);
    let index = &mut pak[offset..offset + size];
    replace(index, TEMPLATE_NAME.as_bytes(), name.as_bytes())?;
    let hash = Sha1::digest(index);
    pak[footer + 24..footer + 44].copy_from_slice(&hash);
    Ok(pak)
}
fn has_visible_color(image: &image::RgbaImage) -> bool {
    let mut foreground = 0;
    let mut lit = 0;
    for pixel in image.pixels().step_by(17) {
        if pixel[3] >= 128 {
            foreground += 1;
            if pixel.0[..3].iter().any(|&channel| channel > 16) {
                lit += 1;
            }
        }
    }
    foreground > 0 && lit * 10 >= foreground
}

fn write_pack(name: &str, image: image::RgbaImage, target: &Path) -> Result<()> {
    let old_package = format!("/{TEMPLATE_NAME}/Portraits/{OBJECT}");
    let new_package = format!("/{name}/Portraits/{OBJECT}");
    let old_id = package_id(&old_package);
    let new_id = package_id(&new_package);
    let old_container = &TOC[56..64];
    let new_container = package_id(&format!("{name}End-WindowsNoEditor"));
    let mut source_toc = TOC.to_vec();
    // Change both the container ID in the TOC header and its header chunk ID.
    replace(&mut source_toc[..144], old_container, &new_container)?;
    replace(&mut source_toc[144..156], old_container, &new_container)?;
    replace(&mut source_toc[156..168], &old_id, &new_id)?;
    replace(
        &mut source_toc[168..],
        TEMPLATE_NAME.as_bytes(),
        name.as_bytes(),
    )?;
    let mut header = HEADER.to_vec();
    replace(&mut header[..8], old_container, &new_container)?;
    replace(&mut header[8..], &old_id, &new_id)?;
    let mut metadata = METADATA.to_vec();
    replace(
        &mut metadata,
        old_package.as_bytes(),
        new_package.as_bytes(),
    )?;
    let old_name_hash = cityhasher::hash::<u64>(old_package.to_ascii_lowercase()).to_le_bytes();
    let new_name_hash = cityhasher::hash::<u64>(new_package.to_ascii_lowercase()).to_le_bytes();
    replace(&mut metadata, &old_name_hash, &new_name_hash)?;
    if image.dimensions() != (1024, 1024) {
        return Err("Template portraits must be 1024 × 1024".into());
    }
    let split = metadata.len() - 24;
    let mut texture = Vec::with_capacity(metadata.len() + PIXELS);
    texture.extend_from_slice(&metadata[..split]);
    for pixel in image.into_raw().chunks_exact(4) {
        texture.extend_from_slice(&[pixel[2], pixel[1], pixel[0], pixel[3]]);
    }
    texture.extend_from_slice(&metadata[split..]);
    let chunks = [header, texture];
    let spans = 144 + 12 * chunks.len();
    let blocks_start = spans + 10 * chunks.len();
    let old_end =
        blocks_start + 12 * le32(&source_toc, 28) + le32(&source_toc, 36) * le32(&source_toc, 40);
    let mut toc = source_toc[..blocks_start].to_vec();
    toc[80] &= !1;
    toc[36..40].fill(0);
    let mut data = Vec::new();
    let mut block_count = 0_u32;
    for (i, chunk) in chunks.iter().enumerate() {
        let span = spans + 10 * i;
        let virtual_offset = (u64::from(block_count) * BLOCK_SIZE as u64).to_be_bytes();
        toc[span..span + 5].copy_from_slice(&virtual_offset[3..]);
        let length = (chunk.len() as u64).to_be_bytes();
        toc[span + 5..span + 10].copy_from_slice(&length[3..]);
        for block in chunk.chunks(BLOCK_SIZE) {
            let offset = (data.len() as u64).to_le_bytes();
            let size = (block.len() as u32).to_le_bytes();
            toc.extend_from_slice(&offset[..5]);
            toc.extend_from_slice(&size[..3]);
            toc.extend_from_slice(&size[..3]);
            toc.push(0);
            data.extend_from_slice(block);
            data.resize(data.len().next_multiple_of(16), 0);
            block_count += 1;
        }
    }
    toc[28..32].copy_from_slice(&block_count.to_le_bytes());
    toc.extend_from_slice(&source_toc[old_end..]);
    let meta = toc.len() - 33 * chunks.len();
    for (i, chunk) in chunks.iter().enumerate() {
        let at = meta + 33 * i;
        toc[at..at + 20].copy_from_slice(&Sha1::digest(chunk));
        toc[at + 32] &= !1;
    }

    fs::create_dir(target)?;
    let paks = target.join("Content/Paks/WindowsNoEditor");
    fs::create_dir_all(&paks)?;
    let stem = paks.join(format!("{name}End-WindowsNoEditor"));
    fs::write(
        target.join(format!("{name}.uplugin")),
        serde_json::to_vec(&json!({
            "FileVersion": 3, "Version": 1, "FriendlyName": name, "CanContainContent": true
        }))?,
    )?;
    fs::write(stem.with_extension("pak"), mount_stub(name)?)?;
    fs::write(stem.with_extension("ucas"), data)?;
    fs::write(stem.with_extension("utoc"), toc)?;
    Ok(())
}

fn publish_profile(profiles: &Path, job: &Value, portrait: &str) -> Result<()> {
    let profile = job["profile"].as_str().ok_or("Missing outfit profile")?;
    if profile.is_empty()
        || profile.ends_with([' ', '.'])
        || profile
            .chars()
            .any(|c| !(c.is_alphanumeric() || " _-.()".contains(c)))
    {
        return Err("Invalid outfit profile name".into());
    }
    let path = profiles.join(format!("{profile}.json"));
    let mut data = if path.is_file() {
        let bytes = fs::read(&path)?;
        serde_json::from_slice(bytes.strip_prefix(b"\xef\xbb\xbf").unwrap_or(&bytes))?
    } else {
        json!({"schemaVersion": 1, "outfits": []})
    };
    let outfits = data["outfits"]
        .as_array_mut()
        .ok_or("Invalid outfit profile")?;
    let mut matches = outfits.iter_mut().filter(|entry| {
        let identity = &entry["match"];
        identity["name"] == job["name"]
            && identity["character"] == job["character"]
            && (identity["asset"].is_null() || identity["asset"] == job["asset"])
    });
    if let Some(entry) = matches.next() {
        if matches.next().is_some() {
            return Err("Ambiguous outfit profile entry".into());
        }
        entry["generatedPortrait"] = json!(portrait);
    } else {
        outfits.push(json!({
            "match": {"character": job["character"], "name": job["name"], "asset": job["asset"]},
            "generatedPortrait": portrait,
        }));
    }
    let bytes = serde_json::to_vec_pretty(&data)?;
    if bytes.len() > 256 * 1024 {
        return Err("Outfit profile exceeds the runtime size limit".into());
    }
    let temp = tempfile::NamedTempFile::new_in(profiles)?;
    fs::write(temp.path(), bytes)?;
    use std::os::windows::ffi::OsStrExt;
    let from: Vec<_> = temp
        .path()
        .as_os_str()
        .encode_wide()
        .chain(Some(0))
        .collect();
    let to: Vec<_> = path.as_os_str().encode_wide().chain(Some(0)).collect();
    if unsafe { MoveFileExW(from.as_ptr(), to.as_ptr(), MOVEFILE_REPLACE_EXISTING) } == 0 {
        return Err(io::Error::last_os_error().into());
    }
    Ok(())
}

fn portrait_digest(job: &Value, image: &image::RgbaImage) -> Result<String> {
    if !has_visible_color(image) {
        return Err(format!("Capture contains an unlit silhouette: {}", job["portrait"]).into());
    }
    let mut hash = Sha1::new();
    hash.update(b"portrait-package-v3");
    for key in ["profile", "character", "name", "asset"] {
        let field = job[key]
            .as_str()
            .filter(|s| key == "name" || !s.is_empty())
            .ok_or("Missing outfit identity")?;
        hash.update(field.len().to_le_bytes());
        hash.update(field);
    }
    hash.update(image.as_raw());
    Ok(format!("{:x}", hash.finalize()))
}

pub fn publish_png(game: &Path, root: &Path, job: &Value, image: &image::RgbaImage) -> Result<String> {
    let digest = portrait_digest(job, image)?;
    let cache = root.join("native-portraits");
    let profiles = game.join("End/Mods/.retroprofiles");
    fs::create_dir_all(&cache)?;
    fs::create_dir_all(&profiles)?;
    let png = cache.join(format!("{digest}.png"));
    if !png.is_file() {
        let mut file = tempfile::NamedTempFile::new_in(&cache)?;
        image.write_to(file.as_file_mut(), image::ImageFormat::Png)?;
        file.persist_noclobber(&png)?;
    }
    if cache.parent().unwrap().join(".clear-screenshots").is_file() {
        fs::OpenOptions::new().write(true).open(&png)?.set_modified(std::time::SystemTime::now())?;
    }
    let path = format!("/RetroFITSNative/{digest}.{digest}");
    publish_profile(&profiles, job, &path)?;
    Ok(path)
}

pub fn bake(game: &Path, root: &Path, job: &Value, image: image::RgbaImage) -> Result<String> {
    let cache = root.join("portraits");
    let profiles = game.join("End/Mods/.retroprofiles");
    fs::create_dir_all(&cache)?;
    fs::create_dir_all(&profiles)?;
    let digest = portrait_digest(job, &image)?;
    let name = format!("RetroFITSGenerated_{}", &digest[..12]);
    let destination = cache.join(&name);
    let path = format!("/{name}/Portraits/{OBJECT}.{OBJECT}");
    if !destination.join("ready").is_file() {
        if destination.exists() {
            return Err(format!(
                "An incomplete portrait pack exists at {}",
                destination.display()
            )
            .into());
        }
        let staging = tempfile::tempdir_in(&cache)?;
        let pack = staging.path().join(&name);
        write_pack(&name, image, &pack)?;
        fs::write(pack.join("ready"), [])?;
        if let Err(error) = fs::rename(&pack, &destination) {
            if !destination.join("ready").is_file() {
                return Err(error.into());
            }
        }
    }
    if cache.parent().unwrap().join(".clear-screenshots").is_file() {
        fs::write(destination.join("ready"), [])?;
    }
    publish_profile(&profiles, job, &path)?;
    Ok(path)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn retries_profile_publication_with_the_completed_pack() {
        let game = tempfile::tempdir().unwrap();
        let profile = game.path().join("End/Mods/.retroprofiles/outfit.json");
        fs::create_dir_all(profile.parent().unwrap()).unwrap();
        fs::write(&profile, "invalid JSON").unwrap();
        let job = json!({
            "profile": "outfit",
            "character": "tifa",
            "name": "Test Outfit",
            "asset": "/Test/Outfit.Outfit",
        });
        let image = image::RgbaImage::from_pixel(1024, 1024, image::Rgba([64, 64, 64, 255]));
        let digest = portrait_digest(&job, &image).unwrap();
        let name = format!("RetroFITSGenerated_{}", &digest[..12]);
        let pack = game.path().join("End/.retrocache/portraits").join(&name);

        assert!(bake(game.path(), &game.path().join("End/.retrocache"), &job, image.clone()).is_err());
        assert!(pack.join("ready").is_file());
        let paks = pack.join("Content/Paks/WindowsNoEditor");
        for extension in ["pak", "ucas", "utoc"] {
            assert!(
                paks.join(format!("{name}End-WindowsNoEditor.{extension}"))
                    .is_file()
            );
        }

        fs::write(&profile, br#"{"schemaVersion":1,"outfits":[]}"#).unwrap();
        let path = bake(game.path(), &game.path().join("End/.retrocache"), &job, image).unwrap();
        let data: Value = serde_json::from_slice(&fs::read(profile).unwrap()).unwrap();
        assert_eq!(data["outfits"][0]["generatedPortrait"], path);
    }
}
