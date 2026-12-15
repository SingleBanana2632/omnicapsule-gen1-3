//! omnicapsule-build --rom <rom> --dist <dist> [--cc-dir <dir with zig>]
//! Exit codes: 0 built, 1 build failed, 2 bad arguments / unsupported ROM / wrong Zig.

mod gb;
mod gb_build;
mod gba;
mod identify;
mod kit;
mod run;
mod shim;

use std::path::PathBuf;
use std::process::ExitCode;

const USAGE: &str = "usage: omnicapsule-build --rom <rom> --dist <dist> [--cc-dir <dir with zig>]";

#[derive(Debug)]
enum Failure {
    Refused(String),
    Build(String),
}

impl Failure {
    fn code(&self) -> u8 {
        match self {
            Failure::Build(_) => 1,
            Failure::Refused(_) => 2,
        }
    }
}

struct Args {
    rom: PathBuf,
    dist: PathBuf,
    cc_dir: Option<PathBuf>,
}

fn parse(args: impl Iterator<Item = std::ffi::OsString>) -> Result<Args, Failure> {
    let usage = || Failure::Refused(USAGE.to_string());
    let (mut rom, mut dist, mut cc_dir) = (None, None, None);
    let mut args = args;
    while let Some(flag) = args.next() {
        let slot = match flag.to_str() {
            Some("--rom") => &mut rom,
            Some("--dist") => &mut dist,
            Some("--cc-dir") => &mut cc_dir,
            _ => return Err(usage()),
        };
        // Children run in other directories, so every path is made absolute.
        let value = PathBuf::from(args.next().ok_or_else(usage)?);
        *slot = Some(std::path::absolute(value).map_err(|_| usage())?);
    }
    Ok(Args { rom: rom.ok_or_else(usage)?, dist: dist.ok_or_else(usage)?, cc_dir })
}

/// The compiler the kit asks for: its Zig version from `--cc-dir`, or the system one.
fn compiler(kit: &kit::Kit, args: &Args) -> Result<gb::Compiler, Failure> {
    if kit.zig.is_none() {
        return Ok(gb::Compiler::System);
    }
    let dir = args.cc_dir.as_ref().ok_or_else(|| Failure::Refused("this kit needs --cc-dir <dir with zig>".into()))?;
    let zig = dir.join(format!("zig{}", std::env::consts::EXE_SUFFIX));
    let out = std::process::Command::new(&zig)
        .arg("version")
        .output()
        .map_err(|e| Failure::Refused(format!("cannot run {}: {e}", zig.display())))?;
    kit::check_zig(kit, &String::from_utf8_lossy(&out.stdout)).map_err(Failure::Refused)?;
    // Zig's cache stays in the port folder, not in the user profile.
    for var in ["ZIG_GLOBAL_CACHE_DIR", "ZIG_LOCAL_CACHE_DIR"] {
        std::env::set_var(var, args.dist.join("zig-cache"));
    }
    Ok(gb::Compiler::Zig(zig))
}

fn build() -> Result<(), Failure> {
    let args = parse(std::env::args_os().skip(1))?;
    let rom = std::fs::read(&args.rom)
        .map_err(|e| Failure::Refused(format!("cannot read {}: {e}", args.rom.display())))?;
    let ext = args.rom.extension().and_then(|e| e.to_str()).unwrap_or_default();
    let found = identify::identify(&rom, ext)
        .ok_or_else(|| Failure::Refused(format!("unsupported ROM: {}", args.rom.display())))?;
    let kit = kit::Kit::load(&args.dist).map_err(Failure::Refused)?;
    let cc = compiler(&kit, &args)?;
    if found.gen3 {
        return gba::build(&args.rom, &args.dist, found.id, &kit, &cc).map_err(Failure::Build);
    }
    gb_build::build(&rom, &found, ext, &args.dist, &kit, &cc).map_err(Failure::Build)
}

fn main() -> ExitCode {
    if let Some(code) = shim::run_if_asked() {
        return ExitCode::from(code);
    }
    match build() {
        Ok(()) => ExitCode::SUCCESS,
        Err(failure) => {
            let (Failure::Refused(message) | Failure::Build(message)) = &failure;
            eprintln!("omnicapsule-build: {message}");
            ExitCode::from(failure.code())
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn zig_version_mismatch_is_exit_2() {
        let err = kit::check_zig(&kit::tests::windows_kit(), "0.14.0").map_err(Failure::Refused).unwrap_err();
        assert_eq!(err.code(), 2);
        assert_eq!(Failure::Build("x".into()).code(), 1);
    }

    #[test]
    fn arguments_are_parsed_and_unknown_ones_refused() {
        let args = |a: &[&str]| parse(a.iter().map(std::ffi::OsString::from));
        let ok = args(&["--rom", "a b.gbc", "--dist", "d"]).unwrap();
        assert!(ok.rom.is_absolute() && ok.rom.ends_with("a b.gbc") && ok.cc_dir.is_none());
        assert_eq!(args(&["--dist", "d"]).err().unwrap().code(), 2);
        assert_eq!(args(&["--what"]).err().unwrap().code(), 2);
    }
}
