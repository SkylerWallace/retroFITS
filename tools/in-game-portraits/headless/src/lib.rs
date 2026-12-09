mod bridge;
mod capture;
mod desktop;
mod frame;
mod installation;
mod portrait_bank;
mod portrait_demo;
mod setup;
mod standalone;
mod uuu_pose;
use std::{ffi::OsString, os::windows::ffi::OsStringExt, path::PathBuf, slice};

// The caller keeps both UTF-16 buffers alive until this function returns.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn retrofits_generate_portraits(
    game: *const u16,
    game_len: usize,
    output: *const u16,
    output_len: usize,
) -> u32 {
    let game = PathBuf::from(OsString::from_wide(unsafe {
        slice::from_raw_parts(game, game_len)
    }));
    let output = PathBuf::from(OsString::from_wide(unsafe {
        slice::from_raw_parts(output, output_len)
    }));
    match std::panic::catch_unwind(|| portrait_demo::run(&game, &output)) {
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
