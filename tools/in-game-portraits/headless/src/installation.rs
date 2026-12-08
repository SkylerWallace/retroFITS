use crate::desktop;
use std::{io, path::Path};
pub const BIN: &str = "End/Binaries/Win64";
pub fn attach_running(home: &Path, root: &Path) -> io::Result<crate::bridge::Bridge> {
    use crate::standalone;
    use std::time::{Duration, Instant};
    let deadline = Instant::now() + Duration::from_secs(60);
    desktop::wait_for_game_window(root, deadline)?;
    if standalone::existing_mods(home, root)?.is_some() {
        if !standalone::has_existing_bridge(home, root)? {
            return Err(io::Error::other(
                "Choose Install and restart to add the bridge to the existing UE4SS installation.",
            ));
        }
        standalone::wait_for_existing_loader(home, root, deadline)?;
    }
    standalone::attach(home, root)
}
