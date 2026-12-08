use std::{
    ffi::{OsStr, OsString},
    io,
    os::windows::ffi::{OsStrExt, OsStringExt},
    path::{Path, PathBuf},
};
use windows_sys::Win32::System::Com::CoTaskMemFree;
use windows_sys::Win32::{
    Foundation::{CloseHandle, HWND, INVALID_HANDLE_VALUE},
    System::{
        Diagnostics::ToolHelp::*,
        Threading::{OpenProcess, PROCESS_QUERY_LIMITED_INFORMATION, QueryFullProcessImageNameW},
    },
    UI::{
        Shell::{FOLDERID_Documents, SHGetKnownFolderPath},
        WindowsAndMessaging::{EnumWindows, GetWindowThreadProcessId, IsWindowVisible},
    },
};

pub fn wide(value: impl AsRef<OsStr>) -> Vec<u16> {
    value.as_ref().encode_wide().chain([0]).collect()
}

pub fn documents_folder() -> io::Result<PathBuf> {
    let mut ptr = std::ptr::null_mut();
    // Windows allocates the returned UTF-16 string with the COM task allocator.
    unsafe {
        let status = SHGetKnownFolderPath(&FOLDERID_Documents, 0, std::ptr::null_mut(), &mut ptr);
        if status < 0 || ptr.is_null() {
            return Err(io::Error::other(format!(
                "Could not locate Documents ({status:#x})."
            )));
        }
        let len = (0..).find(|i| *ptr.add(*i) == 0).unwrap();
        let path = OsString::from_wide(std::slice::from_raw_parts(ptr, len));
        CoTaskMemFree(ptr.cast());
        Ok(PathBuf::from(path))
    }
}

pub fn screenshot_folder() -> io::Result<PathBuf> {
    Ok(documents_folder()?
        .join("My Games/FINAL FANTASY VII REBIRTH/Saved/Screenshots/WindowsNoEditor"))
}

pub fn game_processes(include_launcher: bool) -> io::Result<Vec<u32>> {
    // ToolHelp initializes each process entry and the snapshot is closed here.
    unsafe {
        let snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if snapshot == INVALID_HANDLE_VALUE {
            return Err(io::Error::last_os_error());
        }
        let mut entry = PROCESSENTRY32W {
            dwSize: std::mem::size_of::<PROCESSENTRY32W>() as u32,
            ..Default::default()
        };
        let mut result = Vec::new();
        let mut next = Process32FirstW(snapshot, &mut entry);
        while next != 0 {
            let len = entry
                .szExeFile
                .iter()
                .position(|&c| c == 0)
                .unwrap_or(entry.szExeFile.len());
            let name = String::from_utf16_lossy(&entry.szExeFile[..len]);
            if name.eq_ignore_ascii_case("ff7rebirth_.exe")
                || (include_launcher && name.eq_ignore_ascii_case("ff7rebirth.exe"))
            {
                result.push(entry.th32ProcessID);
            }
            next = Process32NextW(snapshot, &mut entry);
        }
        CloseHandle(snapshot);
        Ok(result)
    }
}

pub fn game_active_at(root: &Path) -> io::Result<bool> {
    Ok(!game_pids_at(root)?.is_empty())
}

pub(crate) fn game_pids_at(root: &Path) -> io::Result<Vec<u32>> {
    let exe = root
        .join(crate::installation::BIN)
        .join("ff7rebirth_.exe")
        .canonicalize()?;
    Ok(game_processes(false)?
        .into_iter()
        .filter(|&pid| {
            let path = unsafe {
                let handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, 0, pid);
                if handle.is_null() {
                    return false;
                }
                let mut path = vec![0; 32768];
                let mut len = path.len() as u32;
                let status = QueryFullProcessImageNameW(handle, 0, path.as_mut_ptr(), &mut len);
                CloseHandle(handle);
                if status == 0 {
                    return false;
                }
                PathBuf::from(OsString::from_wide(&path[..len as usize]))
            };
            path.canonicalize().is_ok_and(|path| {
                path.to_string_lossy()
                    .eq_ignore_ascii_case(&exe.to_string_lossy())
            })
        })
        .collect())
}

fn game_windows(pids: &[u32]) -> Vec<HWND> {
    struct Search<'a> {
        pids: &'a [u32],
        windows: Vec<HWND>,
    }
    unsafe extern "system" fn collect(hwnd: HWND, context: isize) -> i32 {
        let search = unsafe { &mut *(context as *mut Search<'_>) };
        let mut pid = 0;
        unsafe { GetWindowThreadProcessId(hwnd, &mut pid) };
        if search.pids.contains(&pid) && unsafe { IsWindowVisible(hwnd) } != 0 {
            search.windows.push(hwnd);
        }
        1
    }
    let mut search = Search {
        pids,
        windows: Vec::new(),
    };
    unsafe { EnumWindows(Some(collect), &mut search as *mut Search<'_> as isize) };
    search.windows
}

pub fn wait_for_game_window(root: &Path, deadline: std::time::Instant) -> io::Result<()> {
    loop {
        if !game_windows(&game_pids_at(root)?).is_empty() {
            return Ok(());
        }
        if std::time::Instant::now() >= deadline {
            return Err(io::Error::new(
                io::ErrorKind::TimedOut,
                "Rebirth did not open a window.",
            ));
        }
        std::thread::sleep(std::time::Duration::from_millis(250));
    }
}
