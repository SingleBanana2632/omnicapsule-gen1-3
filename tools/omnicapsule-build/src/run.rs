//! Child processes: every argument is passed as-is (paths may contain spaces).

use std::path::Path;
use std::process::Command;

/// Runs a tool and returns the end of its output if it fails.
pub fn run(program: &Path, args: &[String], cwd: &Path) -> Result<(), String> {
    let name = program.file_name().unwrap_or(program.as_os_str()).to_string_lossy().into_owned();
    let out = Command::new(program)
        .args(args)
        .current_dir(cwd)
        .output()
        .map_err(|e| format!("cannot start {name}: {e}"))?;
    if out.status.success() {
        return Ok(());
    }
    let mut text = String::from_utf8_lossy(&out.stdout).into_owned();
    text.push_str(&String::from_utf8_lossy(&out.stderr));
    let lines: Vec<&str> = text.lines().collect();
    let tail = lines[lines.len().saturating_sub(20)..].join("\n");
    Err(format!("{name} failed ({})\n{tail}", out.status))
}
