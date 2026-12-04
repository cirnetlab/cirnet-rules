use std::env;
use std::ffi::OsString;
use std::fs;
use std::process::{self, Command, Stdio};
use std::thread;
use std::time::{Duration, Instant};

fn publish_pid() {
    let marker = env::var_os("CIRNET_FIXTURE_GIT_PID").expect("fixture PID path");
    fs::write(marker, process::id().to_string()).expect("write fixture PID");
}

fn git_command(args: &[OsString]) -> Option<&str> {
    let mut options = args.iter();
    while let Some(arg) = options.next().and_then(|arg| arg.to_str()) {
        if arg == "-c" {
            options.next();
        } else if !arg.starts_with("--") {
            return Some(arg);
        }
    }
    None
}

fn main() {
    let args: Vec<_> = env::args_os().skip(1).collect();
    if args.first().is_some_and(|arg| arg == "child") {
        publish_pid();
        thread::sleep(Duration::from_secs(15));
        return;
    }

    if args.first().is_none_or(|arg| arg != "--no-optional-locks")
        || args.get(1).is_none_or(|arg| arg != "--no-replace-objects")
        || env::var("GIT_NO_LAZY_FETCH").as_deref() != Ok("1")
        || env::var("GIT_ALLOW_PROTOCOL").as_deref() != Ok("")
    {
        process::exit(60);
    }
    let target = env::var("CIRNET_FIXTURE_GIT_COMMAND").unwrap_or_else(|_| "diff".into());
    let armed = env::var_os("CIRNET_FIXTURE_GIT_ARM")
        .is_none_or(|path| std::path::Path::new(&path).is_file());
    if armed && git_command(&args) == Some(target.as_str()) {
        match env::var("CIRNET_FIXTURE_GIT_MODE").as_deref() {
            Ok("nonzero") => process::exit(17),
            Ok("timeout") => {
                publish_pid();
                thread::sleep(Duration::from_secs(15));
                return;
            }
            Ok("timeout-long") => {
                publish_pid();
                thread::sleep(Duration::from_secs(90));
                return;
            }
            Ok("inherited-streams") => {
                let marker = env::var_os("CIRNET_FIXTURE_GIT_PID").expect("fixture PID path");
                let _child = Command::new(env::current_exe().expect("fixture executable"))
                    .arg("child")
                    .stdout(Stdio::inherit())
                    .stderr(Stdio::inherit())
                    .spawn()
                    .expect("launch fixture child");
                let ready = Instant::now();
                while !std::path::Path::new(&marker).is_file() {
                    if ready.elapsed() > Duration::from_secs(3) {
                        process::exit(61);
                    }
                    thread::sleep(Duration::from_millis(10));
                }
                return;
            }
            _ => {}
        }
    }
    let status = Command::new(env::var_os("CIRNET_FIXTURE_GIT_REAL").expect("real Git path"))
        .args(args)
        .status()
        .expect("launch real Git");
    process::exit(status.code().unwrap_or(62));
}
