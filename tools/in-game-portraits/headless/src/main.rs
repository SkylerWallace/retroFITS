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
fn main() -> std::process::ExitCode {
    let mut args = std::env::args_os().skip(1);
    let command = args.next();
    let args: Vec<std::path::PathBuf> = args.map(Into::into).collect();
    let result = match command.as_deref().and_then(|arg| arg.to_str()) {
        Some("--portrait-template-worker") => portrait_bank::run(&args),
        Some("--portrait-demo") => portrait_demo::run(&args),
        Some("--portrait-demo-replay") => portrait_demo::replay(&args),
        _ => Err("Expected --portrait-demo or --portrait-demo-replay".into()),
    };
    match result {
        Ok(()) => std::process::ExitCode::SUCCESS,
        Err(error) => {
            eprintln!("{error}");
            std::process::ExitCode::FAILURE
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
