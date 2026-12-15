//! Gen 1-2: translate the ROM with gbrecomp, compile it and link it against the kit.

use crate::kit::Kit;
use std::path::{Path, PathBuf};

pub enum Compiler {
    Zig(PathBuf),
    System,
}

impl Compiler {
    pub fn program(&self, cxx: bool) -> PathBuf {
        match self {
            Compiler::Zig(zig) => zig.clone(),
            Compiler::System => PathBuf::from(if cxx { "c++" } else { "cc" }),
        }
    }

    /// The `zig cc` / `zig c++` subcommand and target; nothing for the system compiler.
    fn prefix(&self, kit: &Kit, cxx: bool) -> Vec<String> {
        match self {
            Compiler::System => Vec::new(),
            Compiler::Zig(_) => {
                let mut args = vec![if cxx { "c++" } else { "cc" }.to_string()];
                if let Some(target) = &kit.target {
                    args.extend(["-target".to_string(), target.clone()]);
                }
                args
            }
        }
    }
}

/// Copies a verified dump's recipe into `work_dir`, fills in the ROM's checksum and
/// size, and returns the extra gbrecomp arguments with absolute paths.
pub fn recipe_args(recipe_dir: &Path, work_dir: &Path, sha256: &str, size: u64) -> Result<Vec<String>, String> {
    let err = |what: &str, e: std::io::Error| format!("recipe {}: {what}: {e}", recipe_dir.display());
    std::fs::create_dir_all(work_dir).map_err(|e| err("work dir", e))?;
    let mut files = Vec::new();
    for entry in std::fs::read_dir(recipe_dir).map_err(|e| err("read", e))? {
        let path = entry.map_err(|e| err("read", e))?.path();
        if let Some(name) = path.file_name().and_then(|n| n.to_str()) {
            std::fs::copy(&path, work_dir.join(name)).map_err(|e| err(name, e))?;
            files.push(name.to_string());
        }
    }
    let manifest = work_dir.join("manifest.json");
    let text = std::fs::read_to_string(&manifest).map_err(|e| err("manifest.json", e))?;
    let text = text.replace("@ROM_SHA256@", sha256).replace("@ROM_SIZE@", &size.to_string());
    std::fs::write(&manifest, text).map_err(|e| err("manifest.json", e))?;
    let args = std::fs::read_to_string(work_dir.join("args.txt")).map_err(|e| err("args.txt", e))?;
    Ok(args
        .lines()
        .filter(|l| !l.is_empty())
        .map(|a| if files.iter().any(|f| f == a) { work_dir.join(a).display().to_string() } else { a.to_string() })
        .collect())
}

/// The arguments every dump gets. gbrecomp insists on a runtime source snapshot.
pub fn gbrecomp_args(kit: &Kit, rom: &Path, out: &Path, id: &str) -> Vec<String> {
    let snapshot = kit.dir.join("snapshot").display().to_string();
    [
        &rom.display().to_string(), "-o", &out.display().to_string(), "--output-prefix", id,
        "--prefixed-symbols", "--no-comments", "-j", "0", "--runtime-dir", &snapshot,
    ]
    .map(String::from)
    .into()
}

pub fn compile_args(kit: &Kit, cc: &Compiler, src: &Path, obj: &Path, include_dirs: &[PathBuf], cxx: bool, game: &str) -> Vec<String> {
    let mut args = cc.prefix(kit, cxx);
    args.extend(if cxx { kit.runner_cflags.clone() } else { kit.game_cflags.clone() });
    args.extend(kit.defines.iter().map(|d| format!("-D{d}")));
    if cxx {
        args.push(format!("-DOMNICAPSULE_GAME_PREFIX={game}"));
        for dir in &kit.runner_includes {
            args.extend(["-I".to_string(), kit.dir.join(dir).display().to_string()]);
        }
    }
    for dir in include_dirs {
        args.extend(["-I".to_string(), dir.display().to_string()]);
    }
    args.extend(["-c".to_string(), src.display().to_string(), "-o".to_string(), obj.display().to_string()]);
    args
}

pub fn link_args(kit: &Kit, cc: &Compiler, objs: &[PathBuf], out: &Path) -> Vec<String> {
    let mut args = cc.prefix(kit, true);
    args.extend(kit.ldflags.clone());
    args.extend(objs.iter().map(|o| o.display().to_string()));
    args.extend(kit.libs.iter().map(|l| kit.dir.join(l).display().to_string()));
    args.extend(kit.system_libs.iter().map(|l| format!("-l{l}")));
    args.extend(["-o".to_string(), out.display().to_string()]);
    args
}

/// Links to `<out>.tmp` and renames it on success, so a failed or cancelled build
/// never leaves a binary that counts as built.
pub fn link_to(program: &Path, args: impl Fn(&Path) -> Vec<String>, out: &Path, cwd: &Path) -> Result<(), String> {
    let tmp = PathBuf::from(format!("{}.tmp", out.display()));
    let result = crate::run::run(program, &args(&tmp), cwd)
        .and_then(|()| std::fs::rename(&tmp, out).map_err(|e| format!("cannot write {}: {e}", out.display())));
    if result.is_err() {
        let _ = std::fs::remove_file(&tmp);
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::kit::tests::windows_kit;

    fn tmp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("prb-{name}-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn gb_compile_args_keep_spaces() {
        let cc = Compiler::Zig(PathBuf::from("C:/z/zig.exe"));
        let src = PathBuf::from("C:/a b/x.c");
        let inc = [PathBuf::from("C:/a b/kit/include")];
        let args = compile_args(&windows_kit(), &cc, &src, Path::new("x.o"), &inc, false, "red");
        assert_eq!(&args[..3], ["cc", "-target", "x86_64-windows-gnu"]);
        assert!(args.contains(&"C:/a b/x.c".to_string()));
        assert!(args.contains(&"-DGB_HAS_SDL2".to_string()));
        assert!(args.contains(&"-O1".to_string()));
        let cxx = compile_args(&windows_kit(), &cc, &src, Path::new("x.o"), &inc, true, "red");
        assert_eq!(cxx[0], "c++");
        assert!(cxx.contains(&"-DOMNICAPSULE_GAME_PREFIX=red".to_string()));
        assert!(cxx.contains(&"-std=gnu++20".to_string()));
        let runtime = PathBuf::from("C:/a b/kit").join("runtime").display().to_string();
        assert!(cxx.contains(&runtime) && !args.contains(&runtime), "runtime is for the runner only");
        let sys = compile_args(&windows_kit(), &Compiler::System, &src, Path::new("x.o"), &inc, false, "red");
        assert!(!sys.contains(&"-target".to_string()));
    }

    #[test]
    fn gbrecomp_is_pointed_at_the_runtime_in_the_kit() {
        let args = gbrecomp_args(&windows_kit(), Path::new("C:/a b/red.gb"), Path::new("gen"), "red");
        assert_eq!(&args[..3], ["C:/a b/red.gb", "-o", "gen"]);
        let at = args.iter().position(|a| a == "--runtime-dir").expect("--runtime-dir");
        assert_eq!(PathBuf::from(&args[at + 1]), PathBuf::from("C:/a b/kit").join("snapshot"));
        assert!(args.contains(&"--prefixed-symbols".to_string()));
    }

    #[test]
    fn link_args_put_objects_before_libraries() {
        let cc = Compiler::Zig(PathBuf::from("C:/z/zig.exe"));
        let args = link_args(&windows_kit(), &cc, &[PathBuf::from("obj/0.o")], Path::new("g.exe"));
        let at = |s: &str| args.iter().position(|a| a.ends_with(s)).unwrap();
        assert_eq!(args[0], "c++");
        assert!(at("obj/0.o") < at("libgbrt.a"));
        assert!(at("libgbrt.a") < at("-luser32"));
        assert_eq!(args.last().unwrap(), "g.exe");
    }

    #[test]
    fn recipe_placeholders_substituted() {
        let recipe = tmp("recipe");
        let work = tmp("work");
        std::fs::write(recipe.join("manifest.json"), r#"{"sha256":"@ROM_SHA256@","size":@ROM_SIZE@}"#).unwrap();
        std::fs::write(recipe.join("red_patch.c"), "int x;").unwrap();
        std::fs::write(recipe.join("red.sym"), "00:0000 A\n").unwrap();
        std::fs::write(recipe.join("args.txt"), "--native-patch\nmanifest.json\n--symbols\nred.sym\n").unwrap();
        let args = recipe_args(&recipe, &work, "abc", 42).unwrap();
        assert_eq!(args[0], "--native-patch");
        assert_eq!(PathBuf::from(&args[1]), work.join("manifest.json"));
        assert_eq!(PathBuf::from(&args[3]), work.join("red.sym"));
        let written = std::fs::read_to_string(work.join("manifest.json")).unwrap();
        assert_eq!(written, r#"{"sha256":"abc","size":42}"#);
        assert!(work.join("red_patch.c").is_file());
        std::fs::remove_dir_all(recipe).unwrap();
        std::fs::remove_dir_all(work).unwrap();
    }

    #[test]
    fn failed_link_leaves_no_binary() {
        let dir = tmp("link");
        let out = dir.join("omnicapsule-red.exe");
        let err = link_to(Path::new("no-such-compiler-xyz"), |o| vec!["-o".into(), o.display().to_string()], &out, &dir);
        assert!(err.is_err());
        assert!(!out.exists());
        assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 0);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
