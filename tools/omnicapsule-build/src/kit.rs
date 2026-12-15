//! `kit/kit.json`: compiler flags and libraries written by scripts/build_kit.sh.

use serde::Deserialize;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Deserialize)]
pub struct Kit {
    pub zig: Option<String>,
    pub target: Option<String>,
    pub defines: Vec<String>,
    pub includes: Vec<String>,
    /// Extra include dirs for the C++ runner only.
    #[serde(default)]
    pub runner_includes: Vec<String>,
    pub game_cflags: Vec<String>,
    pub runner_cflags: Vec<String>,
    pub libs: Vec<String>,
    pub system_libs: Vec<String>,
    pub ldflags: Vec<String>,
    /// The `kit` directory these paths are relative to.
    #[serde(skip)]
    pub dir: PathBuf,
}

impl Kit {
    pub fn load(dist: &Path) -> Result<Kit, String> {
        let dir = dist.join("kit");
        let path = dir.join("kit.json");
        let text = std::fs::read_to_string(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        let mut kit: Kit = serde_json::from_str(&text).map_err(|e| format!("bad {}: {e}", path.display()))?;
        kit.dir = dir;
        Ok(kit)
    }
}

/// `reported` is the output of `zig version`.
pub fn check_zig(kit: &Kit, reported: &str) -> Result<(), String> {
    let found = reported.trim();
    match kit.zig.as_deref() {
        Some(want) if want != found => Err(format!("kit needs Zig {want}, found {found}")),
        _ => Ok(()),
    }
}

#[cfg(test)]
pub mod tests {
    use super::*;

    pub fn windows_kit() -> Kit {
        Kit {
            zig: Some("0.13.0".into()),
            target: Some("x86_64-windows-gnu".into()),
            defines: vec!["GB_HAS_SDL2".into(), "GBRT_ENABLE_NATIVE_PATCHES".into()],
            includes: vec!["include".into()],
            runner_includes: vec!["runtime".into()],
            game_cflags: vec!["-O1".into()],
            runner_cflags: vec!["-O3".into(), "-std=gnu++20".into()],
            libs: vec!["lib/libgbrt.a".into()],
            system_libs: vec!["user32".into()],
            ldflags: vec!["-static".into()],
            dir: PathBuf::from("C:/a b/kit"),
        }
    }

    #[test]
    fn zig_version_mismatch_is_reported() {
        let err = check_zig(&windows_kit(), "0.14.0").unwrap_err();
        assert!(err.contains("kit needs Zig 0.13.0, found 0.14.0"), "{err}");
        assert!(check_zig(&windows_kit(), "0.13.0\n").is_ok());
    }

    #[test]
    fn load_reads_kit_json_and_remembers_the_kit_dir() {
        let dist = std::env::temp_dir().join(format!("prb-kit-{}", std::process::id()));
        std::fs::create_dir_all(dist.join("kit")).unwrap();
        std::fs::write(
            dist.join("kit").join("kit.json"),
            r#"{"kit":1,"zig":null,"target":null,"defines":[],"includes":["include"],
                "game_cflags":[],"runner_cflags":[],"libs":[],"system_libs":["SDL2"],"ldflags":[]}"#,
        )
        .unwrap();
        let kit = Kit::load(&dist).unwrap();
        assert_eq!(kit.zig, None);
        assert_eq!(kit.dir, dist.join("kit"));
        std::fs::remove_dir_all(&dist).unwrap();
        assert!(Kit::load(&dist).unwrap_err().contains("kit.json"));
    }
}
