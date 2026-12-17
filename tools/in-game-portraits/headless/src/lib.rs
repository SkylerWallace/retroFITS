mod capture;
mod lighting;
mod native_capture;
mod portrait_bank;
mod poses;
mod uuu_pose;
use std::{ffi::OsString, os::windows::ffi::OsStringExt, path::PathBuf, slice};

// UE4 uses CityHash64 for IoStore package, export, and name IDs.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn retrofits_cityhash64(data: *const u8, len: usize) -> u64 {
    let bytes = if len == 0 {
        &[]
    } else {
        unsafe { slice::from_raw_parts(data, len) }
    };
    cityhasher::hash::<u64>(bytes)
}

// The caller keeps both UTF-16 buffers alive until this function returns.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn retrofits_generate_portraits(
    game: *const u16,
    game_len: usize,
    output: *const u16,
    output_len: usize,
    stage: native_capture::Stage,
    render: native_capture::Render,
    resident_limit: u32,
    progress: native_capture::Progress,
    publish_png: u32,
    cache: *const u16,
    cache_len: usize,
) -> u32 {
    let cache = PathBuf::from(OsString::from_wide(unsafe {
        slice::from_raw_parts(cache, cache_len)
    }));
    let game = PathBuf::from(OsString::from_wide(unsafe {
        slice::from_raw_parts(game, game_len)
    }));
    let output = PathBuf::from(OsString::from_wide(unsafe {
        slice::from_raw_parts(output, output_len)
    }));
    match std::panic::catch_unwind(|| {
        let capture = native_capture::Capture {
            stage,
            render,
            resident_limit,
        };
        native_capture::run(&game, &cache, &output, capture, progress, publish_png != 0)
    }) {
        Ok(Ok(())) => 0,
        result => {
            let error = match result {
                Ok(Err(error)) => error.to_string(),
                _ => "Portrait generation panicked.".into(),
            };
            let _ = std::fs::write(output.join("worker-error.txt"), error);
            1
        }
    }
}
fn valid_object(path: &str) -> bool {
    path.starts_with('/')
        && path.rsplit_once('.').is_some_and(|(package, name)| {
            package.len() > 1
                && !name.is_empty()
                && package
                    .bytes()
                    .all(|b| b.is_ascii_alphanumeric() || b"/_.-".contains(&b))
                && name
                    .bytes()
                    .all(|b| b.is_ascii_alphanumeric() || b"_-".contains(&b))
        })
}
