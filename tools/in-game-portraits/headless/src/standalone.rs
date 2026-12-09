use crate::{bridge::Bridge, desktop, installation::BIN};
use std::{
    ffi::OsString,
    fs, io,
    os::windows::ffi::OsStringExt,
    path::{Path, PathBuf},
    ptr::null,
    thread,
    time::{Duration, Instant},
};
use windows_sys::Win32::{
    Foundation::{
        CloseHandle, FILETIME, HANDLE, INVALID_HANDLE_VALUE, WAIT_ABANDONED, WAIT_OBJECT_0,
        WAIT_TIMEOUT,
    },
    System::{
        Diagnostics::ToolHelp::{
            CreateToolhelp32Snapshot, MODULEENTRY32W, Module32FirstW, Module32NextW,
            TH32CS_SNAPMODULE,
        },
        LibraryLoader::LoadLibraryW,
        Threading::{
            CreateMutexW, GetCurrentProcess, GetCurrentProcessId, GetProcessTimes, ReleaseMutex,
            WaitForSingleObject,
        },
    },
};

const BUNDLE: &[u8] = include_bytes!(env!("RETROFITS_UE4SS_BUNDLE"));
const SCRIPT: &[u8] = include_bytes!("../RetroFitsPortraitPose/Scripts/main.lua");
const SCRIPTS: &str = "Mods/RetroFitsPortraitPose/Scripts";

pub fn available() -> bool {
    !BUNDLE.is_empty()
}

struct Handle(HANDLE);

impl Handle {
    fn new(raw: HANDLE) -> io::Result<Self> {
        if raw.is_null() || raw == INVALID_HANDLE_VALUE {
            Err(io::Error::last_os_error())
        } else {
            Ok(Self(raw))
        }
    }
}

impl Drop for Handle {
    fn drop(&mut self) {
        unsafe { CloseHandle(self.0) };
    }
}

struct AttachLock(Handle);

impl AttachLock {
    fn acquire(pid: u32) -> io::Result<Self> {
        let name = desktop::wide(format!(r"Local\rePoser-Attach-{pid}"));
        let mutex = Handle::new(unsafe { CreateMutexW(null(), 0, name.as_ptr()) })?;
        match unsafe { WaitForSingleObject(mutex.0, 0) } {
            WAIT_OBJECT_0 | WAIT_ABANDONED => Ok(Self(mutex)),
            WAIT_TIMEOUT => Err(io::Error::other(
                "Another rePoser window is attaching to Rebirth.",
            )),
            _ => Err(io::Error::last_os_error()),
        }
    }
}

impl Drop for AttachLock {
    fn drop(&mut self) {
        unsafe { ReleaseMutex(self.0.0) };
    }
}

struct Session {
    pid: u32,
    runtime: PathBuf,
}

impl Session {
    fn find(home: &Path, root: &Path) -> io::Result<Option<Self>> {
        let executable = root.join(BIN).join("ff7rebirth_.exe");
        if !same_file(&std::env::current_exe()?, &executable) {
            return Ok(None);
        }
        let pid = unsafe { GetCurrentProcessId() };
        let mut created = FILETIME::default();
        let mut exited = FILETIME::default();
        let mut kernel = FILETIME::default();
        let mut user = FILETIME::default();
        if unsafe {
            GetProcessTimes(
                GetCurrentProcess(),
                &mut created,
                &mut exited,
                &mut kernel,
                &mut user,
            )
        } == 0
        {
            return Err(io::Error::last_os_error());
        }
        let runtime = home.join("runtime").join(format!(
            "{pid}-{:08x}{:08x}",
            created.dwHighDateTime, created.dwLowDateTime
        ));
        Ok(Some(Self { pid, runtime }))
    }

    fn bridge(&self) -> Bridge {
        Bridge::new(self.runtime.join(SCRIPTS))
    }

    fn dll(&self) -> PathBuf {
        self.runtime.join("UE4SS.dll")
    }
}

fn same_file(left: &Path, right: &Path) -> bool {
    match (left.canonicalize(), right.canonicalize()) {
        (Ok(left), Ok(right)) => left
            .to_string_lossy()
            .eq_ignore_ascii_case(&right.to_string_lossy()),
        _ => false,
    }
}

pub fn connected(home: &Path, root: &Path) -> io::Result<Option<Bridge>> {
    let Some(session) = Session::find(home, root)? else {
        return Ok(None);
    };
    if !session.runtime.join("bridge-ready").is_file() {
        return Ok(None);
    }
    Ok(loaded_runtime(&session)?.then(|| session.bridge()))
}

pub fn wait_for_existing_loader(home: &Path, root: &Path, deadline: Instant) -> io::Result<()> {
    loop {
        let session = Session::find(home, root)?
            .ok_or_else(|| io::Error::other("Rebirth closed before UE4SS started."))?;
        if ue4ss_module(session.pid)?.is_some() {
            return Ok(());
        }
        if Instant::now() >= deadline {
            return Err(io::Error::new(
                io::ErrorKind::TimedOut,
                "The existing UE4SS loader did not start in Rebirth.",
            ));
        }
        thread::sleep(Duration::from_millis(250));
    }
}

pub fn attach(home: &Path, root: &Path) -> io::Result<Bridge> {
    let session = Session::find(home, root)?
        .ok_or_else(|| io::Error::other("Start Rebirth and load a save before attaching."))?;
    let _lock = AttachLock::acquire(session.pid)?;
    if let Some(module) = ue4ss_module(session.pid)? {
        if !same_file(&module.path, &session.dll()) {
            let folder = shared_bridge_folder(home, root)?;
            let bridge = Bridge::new(folder);
            if !bridge.installed() {
                return Err(io::Error::other(
                    "Rebirth is already running UE4SS. Choose Add bridge to existing UE4SS, then restart Rebirth.",
                ));
            }
            wait_for_bridge(&bridge, Duration::from_secs(60)).map_err(|error| {
                if error.kind() == io::ErrorKind::TimedOut {
                    io::Error::other("The installed UE4SS has not started the rePoser bridge. Restart Rebirth and check that RetroFitsPortraitPose is enabled.")
                } else { error }
            })?;
            return Ok(bridge);
        }
    } else {
        if !available() {
            return Err(io::Error::other("This build has no bundled UE4SS runtime."));
        }
        if session.runtime.exists() {
            return Err(io::Error::other(
                "UE4SS could not finish attaching in this session. Restart Rebirth before trying again.",
            ));
        }
        stage_runtime(&session.runtime)?;
        load_runtime(&session)?;
    }
    let bridge = session.bridge();
    if !session.runtime.join("bridge-ready").is_file() {
        wait_for_bridge(&bridge, Duration::from_secs(30)).map_err(|error| {
            io::Error::other(format!(
                "{error} See {}.",
                session.runtime.join("UE4SS.log").display()
            ))
        })?;
        fs::write(session.runtime.join("bridge-ready"), [])?;
    }
    Ok(bridge)
}

pub fn existing_mods(home: &Path, root: &Path) -> io::Result<Option<PathBuf>> {
    if let Some(session) = Session::find(home, root)?
        && let Some(module) = ue4ss_module(session.pid)?
    {
        if same_file(&module.path, &session.dll()) {
            return Ok(None);
        }
        return Ok(module.path.parent().map(mods_path));
    }
    let bin = root.join(BIN);
    Ok([bin.join("ue4ss"), bin]
        .into_iter()
        .find(|folder| folder.join("UE4SS.dll").is_file())
        .map(|folder| mods_path(&folder)))
}

fn mods_path(runtime: &Path) -> PathBuf {
    // Older Rebirth builds accept a single ModsFolderPath override.
    if let Ok(settings) = fs::read_to_string(runtime.join("UE4SS-settings.ini")) {
        for line in settings.lines() {
            if let Some((name, value)) = line.split_once('=')
                && name.trim().eq_ignore_ascii_case("ModsFolderPath")
            {
                let value = value
                    .split(';')
                    .next()
                    .unwrap_or("")
                    .trim()
                    .trim_matches('"');
                if !value.is_empty() {
                    return runtime.join(value);
                }
            }
        }
    }
    runtime.join("Mods")
}

fn shared_bridge_folder(home: &Path, root: &Path) -> io::Result<PathBuf> {
    // Keep separate installations from consuming one another's requests.
    let canonical = root.canonicalize()?.to_string_lossy().to_lowercase();
    let key = canonical.bytes().fold(0xcbf29ce484222325u64, |hash, byte| {
        (hash ^ u64::from(byte)).wrapping_mul(0x100000001b3)
    });
    Ok(home
        .join("existing-ue4ss")
        .join(format!("{key:016x}"))
        .join("Scripts"))
}

fn bootstrap(folder: &Path) -> String {
    use std::fmt::Write;
    let path = folder.join("main.lua");
    let mut script = String::from("-- rePoser bridge loader\nassert(loadfile(\"");
    for &byte in path.to_string_lossy().as_bytes() {
        write!(script, "\\{byte:03}").unwrap();
    }
    script.push_str("\"))()\n");
    script
}

pub fn has_existing_bridge(home: &Path, root: &Path) -> io::Result<bool> {
    let Some(mods) = existing_mods(home, root)? else {
        return Ok(false);
    };
    let folder = shared_bridge_folder(home, root)?;
    Ok(
        fs::read(folder.join("main.lua")).as_deref().ok() == Some(SCRIPT)
            && fs::read(mods.join("RetroFitsPortraitPose/Scripts/main.lua"))
                .as_deref()
                .ok()
                == Some(bootstrap(&folder).as_bytes()),
    )
}

pub fn install_existing_bridge_at(home: &Path, root: &Path, mods: &Path) -> io::Result<()> {
    let folder = shared_bridge_folder(home, root)?;
    fs::create_dir_all(&folder)?;
    write_atomic(&folder.join("main.lua"), SCRIPT)?;
    write_launcher(&folder)?;

    let scripts = mods.join("RetroFitsPortraitPose/Scripts");
    let target = scripts.join("main.lua");
    let loader = bootstrap(&folder);
    fs::create_dir_all(&scripts)?;
    match fs::read(&target) {
        Ok(previous) if previous == loader.as_bytes() => {}
        Ok(previous) => {
            if !previous.starts_with(b"-- rePoser bridge loader\n") {
                let mut backup = tempfile::Builder::new()
                    .prefix("previous-bridge-")
                    .suffix(".lua")
                    .tempfile_in(&folder)?;
                std::io::Write::write_all(&mut backup, &previous)?;
                backup.keep().map_err(|error| error.error)?;
            }
            write_atomic(&target, loader.as_bytes())?;
        }
        Err(error) if error.kind() == io::ErrorKind::NotFound => {
            write_atomic(&target, loader.as_bytes())?
        }
        Err(error) => return Err(error),
    }
    fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(scripts.parent().unwrap().join("enabled.txt"))?;
    Ok(())
}

fn write_launcher(folder: &Path) -> io::Result<()> {
    let launcher = format!("{}\n", std::env::current_exe()?.display());
    write_atomic(
        &folder.join("portrait-studio-native-launcher.txt"),
        launcher.as_bytes(),
    )
}

fn write_atomic(path: &Path, bytes: &[u8]) -> io::Result<()> {
    use std::io::Write;
    if fs::read(path).as_deref().ok() == Some(bytes) {
        return Ok(());
    }
    let mut staged = tempfile::NamedTempFile::new_in(path.parent().unwrap())?;
    staged.write_all(bytes)?;
    staged.persist(path).map_err(|error| error.error)?;
    Ok(())
}

fn wait_for_bridge(bridge: &Bridge, timeout: Duration) -> io::Result<()> {
    let id = bridge.send_with("catalog @studio", None, |_, _| Ok(String::new()))?;
    let deadline = Instant::now() + timeout;
    loop {
        if let Some(reply) = bridge.reply(&id) {
            return reply.map(|_| ()).map_err(io::Error::other);
        }
        if Instant::now() >= deadline {
            bridge.withdraw(&id);
            return Err(io::Error::new(
                io::ErrorKind::TimedOut,
                "The rePoser bridge did not answer.",
            ));
        }
        thread::sleep(Duration::from_millis(100));
    }
}

fn stage_runtime(runtime: &Path) -> io::Result<()> {
    let parent = runtime.parent().unwrap();
    fs::create_dir_all(parent)?;
    let staging = tempfile::tempdir_in(parent)?;
    let mut bundle = zip::ZipArchive::new(io::Cursor::new(BUNDLE))?;
    bundle.extract(staging.path())?;
    for required in [
        "UE4SS.dll",
        "UE4SS-settings.ini",
        "Mods/shared/UEHelpers/UEHelpers.lua",
    ] {
        if !staging.path().join(required).is_file() {
            return Err(io::Error::other(format!(
                "The bundled UE4SS runtime is missing {required}."
            )));
        }
    }
    let scripts = staging.path().join(SCRIPTS);
    fs::create_dir_all(&scripts)?;
    fs::write(scripts.join("main.lua"), SCRIPT)?;
    let mods = if staging
        .path()
        .join("Mods/UE4SS1005Fix/dlls/main.dll")
        .is_file()
    {
        "UE4SS1005Fix : 1\nRetroFitsPortraitPose : 1\n"
    } else {
        "RetroFitsPortraitPose : 1\n"
    };
    fs::write(staging.path().join("Mods/mods.txt"), mods)?;
    fs::rename(staging.path(), runtime)
}

struct Module {
    name: OsString,
    path: PathBuf,
}

fn modules(pid: u32) -> io::Result<Vec<Module>> {
    let snapshot = Handle::new(unsafe { CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid) })?;
    let mut entry = MODULEENTRY32W {
        dwSize: size_of::<MODULEENTRY32W>() as u32,
        ..unsafe { std::mem::zeroed() }
    };
    if unsafe { Module32FirstW(snapshot.0, &mut entry) } == 0 {
        return Err(io::Error::last_os_error());
    }
    let mut modules = Vec::new();
    loop {
        let read =
            |data: &[u16]| OsString::from_wide(data.split(|&value| value == 0).next().unwrap());
        modules.push(Module {
            name: read(&entry.szModule),
            path: PathBuf::from(read(&entry.szExePath)),
        });
        if unsafe { Module32NextW(snapshot.0, &mut entry) } == 0 {
            return Ok(modules);
        }
    }
}

fn ue4ss_module(pid: u32) -> io::Result<Option<Module>> {
    Ok(modules(pid)?
        .into_iter()
        .find(|module| module.name.eq_ignore_ascii_case("UE4SS.dll")))
}

fn loaded_runtime(session: &Session) -> io::Result<bool> {
    let Some(module) = ue4ss_module(session.pid)? else {
        return Ok(false);
    };
    if same_file(&module.path, &session.dll()) {
        return Ok(true);
    }
    Err(io::Error::other(
        "This Rebirth session already has another UE4SS loader. Start Rebirth with that loader disabled, then attach again.",
    ))
}

fn load_runtime(session: &Session) -> io::Result<()> {
    for name in ["msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll"] {
        if !modules(session.pid)?
            .iter()
            .any(|module| module.name.eq_ignore_ascii_case(name))
        {
            let dll = session.runtime.join("VC143").join(name);
            if dll.is_file() {
                load_module(&dll)?;
            }
        }
    }
    load_module(&session.dll())
}

fn load_module(path: &Path) -> io::Result<()> {
    let dll = desktop::wide(path.as_os_str());
    if unsafe { LoadLibraryW(dll.as_ptr()) }.is_null() {
        return Err(io::Error::other(format!(
            "Could not load {}: {}",
            path.display(),
            io::Error::last_os_error()
        )));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn existing_ue4ss_bridge_preserves_loader_and_stages_payload_in_app_data() {
        let temp = tempfile::tempdir().unwrap();
        let home = temp.path().join("app data");
        let game = temp.path().join("Rebirth");
        let runtime = game.join(BIN).join("ue4ss");
        let mods = runtime.join("custom mods");
        let scripts = mods.join("RetroFitsPortraitPose/Scripts");
        fs::create_dir_all(&scripts).unwrap();
        fs::write(game.join(BIN).join("ff7rebirth_.exe"), []).unwrap();
        fs::write(runtime.join("UE4SS.dll"), "existing loader").unwrap();
        fs::write(
            runtime.join("UE4SS-settings.ini"),
            "ModsFolderPath = custom mods\n",
        )
        .unwrap();
        fs::write(mods.join("mods.txt"), "OtherMod : 1\n").unwrap();
        fs::write(scripts.join("main.lua"), "previous rePoser").unwrap();

        assert!(!has_existing_bridge(&home, &game).unwrap());
        install_existing_bridge_at(&home, &game, &mods).unwrap();
        install_existing_bridge_at(&home, &game, &mods).unwrap();
        assert!(has_existing_bridge(&home, &game).unwrap());
        let folder = shared_bridge_folder(&home, &game).unwrap();
        assert_eq!(fs::read(folder.join("main.lua")).unwrap(), SCRIPT);
        fs::write(folder.join("main.lua"), "outdated payload").unwrap();
        assert!(!has_existing_bridge(&home, &game).unwrap());
        install_existing_bridge_at(&home, &game, &mods).unwrap();
        assert!(has_existing_bridge(&home, &game).unwrap());
        assert_eq!(
            fs::read_to_string(scripts.join("main.lua")).unwrap(),
            bootstrap(&folder)
        );
        assert!(scripts.parent().unwrap().join("enabled.txt").is_file());
        let backups: Vec<_> = fs::read_dir(folder)
            .unwrap()
            .flatten()
            .filter(|entry| {
                entry
                    .file_name()
                    .to_string_lossy()
                    .starts_with("previous-bridge-")
            })
            .collect();
        assert_eq!(backups.len(), 1);
        assert_eq!(
            fs::read_to_string(backups[0].path()).unwrap(),
            "previous rePoser"
        );
        assert_eq!(
            fs::read_to_string(runtime.join("UE4SS.dll")).unwrap(),
            "existing loader"
        );
        assert_eq!(
            fs::read_to_string(mods.join("mods.txt")).unwrap(),
            "OtherMod : 1\n"
        );
        assert!(!scripts.join("portrait-studio-native-launcher.txt").exists());
    }
}
