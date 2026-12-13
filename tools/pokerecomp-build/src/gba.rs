//! Gen 3: the release's `gba/recomp` translates the ROM with its own C compiler.

use std::path::Path;
use std::process::Command;

pub fn build(rom: &Path, dist: &Path, id: &str) -> Result<(), String> {
    let gba = dist.join("gba");
    let recomp = gba.join(format!("recomp{}", std::env::consts::EXE_SUFFIX));
    let cache = gba.join("cache");
    let roms = gba.join("roms");
    for dir in [&cache, &roms] {
        std::fs::create_dir_all(dir).map_err(|e| format!("cannot create {}: {e}", dir.display()))?;
    }
    println!("[1/2] Translating {id}");
    // Output goes straight through so its progress is visible.
    let status = Command::new(&recomp)
        .arg("prepare")
        .arg(rom)
        .env("GBA_RECOMP_CACHE", &cache)
        .current_dir(dist)
        .status()
        .map_err(|e| format!("cannot start {}: {e}", recomp.display()))?;
    if !status.success() {
        return Err(format!("recomp prepare failed ({status})"));
    }
    // Staged last: the dispatcher counts a Gen 3 game as built when this file exists.
    println!("[2/2] Staging the ROM");
    std::fs::copy(rom, roms.join(format!("{id}.gba"))).map_err(|e| format!("cannot copy the ROM: {e}"))?;
    Ok(())
}
