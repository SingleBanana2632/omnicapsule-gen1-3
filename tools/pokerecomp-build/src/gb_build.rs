//! The Gen 1-2 build: gbrecomp, compile every generated file, link.

use crate::gb::{compile_args, link_args, link_to, recipe_args, Compiler};
use crate::identify::RomId;
use crate::kit::Kit;
use crate::run::run;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;

fn c_files(dir: &Path) -> Vec<PathBuf> {
    let mut files: Vec<PathBuf> = std::fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .map(|e| e.path())
        .filter(|p| p.extension().is_some_and(|x| x == "c"))
        .collect();
    files.sort();
    files
}

fn sha256_hex(bytes: &[u8]) -> String {
    use sha2::{Digest, Sha256};
    Sha256::digest(bytes).iter().map(|b| format!("{b:02x}")).collect()
}

/// Compiles the jobs on all cores and stops at the first failure.
fn compile_all(program_c: &Path, program_cxx: &Path, jobs: &[(bool, Vec<String>)], cwd: &Path) -> Result<(), String> {
    let next = AtomicUsize::new(0);
    let done = AtomicUsize::new(0);
    let failure = Mutex::new(None::<String>);
    let threads = std::thread::available_parallelism().map_or(4, |n| n.get());
    std::thread::scope(|scope| {
        for _ in 0..threads {
            scope.spawn(|| loop {
                if failure.lock().unwrap().is_some() {
                    return;
                }
                let Some((cxx, args)) = jobs.get(next.fetch_add(1, Ordering::SeqCst)) else { return };
                match run(if *cxx { program_cxx } else { program_c }, args, cwd) {
                    Ok(()) => println!("[{}/{}] Compiled", done.fetch_add(1, Ordering::SeqCst) + 1, jobs.len()),
                    Err(e) => *failure.lock().unwrap() = Some(e),
                }
            });
        }
    });
    failure.into_inner().unwrap().map_or(Ok(()), Err)
}

pub fn build(rom: &[u8], found: &RomId, ext: &str, dist: &Path, kit: &Kit, cc: &Compiler) -> Result<(), String> {
    let id = found.id;
    let io = |what: &str, e: std::io::Error| format!("{what}: {e}");
    let work = dist.join("build").join(id);
    let _ = std::fs::remove_dir_all(&work);
    let gen = work.join("gen");
    let obj = work.join("obj");
    std::fs::create_dir_all(&obj).map_err(|e| io("work dir", e))?;
    // gbrecomp gets the ROM under the game's name, as build.sh stages it.
    let staged = work.join(format!("{id}.{}", ext.to_ascii_lowercase()));
    std::fs::write(&staged, rom).map_err(|e| io("copy ROM", e))?;

    println!("Translating {id}");
    let mut args: Vec<String> = [staged.display().to_string(), "-o".into(), gen.display().to_string(),
        "--output-prefix".into(), id.into(), "--prefixed-symbols".into(), "--no-comments".into(), "-j".into(), "0".into()]
        .into();
    if found.verified {
        let recipe = kit.dir.join("recipes").join(id);
        args.extend(recipe_args(&recipe, &work.join("recipe"), &sha256_hex(rom), rom.len() as u64)?);
    } else {
        println!("Warning: unverified revision of {id}; native hooks disabled");
    }
    let gbrecomp = kit.dir.join(format!("gbrecomp{}", std::env::consts::EXE_SUFFIX));
    run(&gbrecomp, &args, &work)?;

    let mut includes: Vec<PathBuf> = kit.includes.iter().map(|d| kit.dir.join(d)).collect();
    includes.push(gen.clone());
    let mut sources = c_files(&gen);
    sources.extend(c_files(&gen.join("native_patch")));
    if sources.is_empty() {
        return Err("gbrecomp produced no C files".into());
    }
    sources.push(kit.dir.join("src").join("gb_runner_main.cpp"));
    // Object paths are relative to the work dir to keep the link command short.
    let objs: Vec<PathBuf> = (0..sources.len()).map(|i| PathBuf::from(format!("obj/{i}.o"))).collect();
    let jobs: Vec<(bool, Vec<String>)> = sources
        .iter()
        .zip(&objs)
        .map(|(src, o)| {
            let cxx = src.extension().is_some_and(|x| x == "cpp");
            (cxx, compile_args(kit, cc, src, o, &includes, cxx, id))
        })
        .collect();
    compile_all(&cc.program(false), &cc.program(true), &jobs, &work)?;

    println!("Linking {id}");
    let bin = dist.join("bin");
    std::fs::create_dir_all(&bin).map_err(|e| io("bin dir", e))?;
    let out = bin.join(format!("pokerecomp-{id}{}", std::env::consts::EXE_SUFFIX));
    // Linked inside the work dir: the linker drops an import library next to its output.
    let linked = work.join("game");
    link_to(&cc.program(true), |tmp| link_args(kit, cc, &objs, tmp), &linked, &work)?;
    std::fs::rename(&linked, &out).map_err(|e| io("install the binary", e))?;
    let _ = std::fs::remove_dir_all(dist.join("build"));
    Ok(())
}
