use std::{io, path::PathBuf};
pub fn app_data_dir() -> io::Result<PathBuf> {
    let root = std::env::var_os("LOCALAPPDATA")
        .ok_or_else(|| io::Error::other("LOCALAPPDATA is unavailable"))?;
    Ok(PathBuf::from(root).join("retroFITS/Portraits"))
}
