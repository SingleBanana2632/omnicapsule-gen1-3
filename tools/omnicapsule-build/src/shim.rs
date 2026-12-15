//! The driver doubles as the C compiler for `gba/recomp`, which takes one program in
//! `GBA_RECOMP_CC` and so cannot be given `zig cc` directly.

pub const ZIG: &str = "OMNICAPSULE_ZIG";
pub const TARGET: &str = "OMNICAPSULE_ZIG_TARGET";

pub fn zig_args(target: &str, args: &[String]) -> Vec<String> {
    let mut out: Vec<String> = ["cc", "-target", target, "-fno-sanitize=undefined"].map(String::from).into();
    out.extend_from_slice(args);
    if args.iter().any(|a| a == "-c") {
        out.extend(["-g0", "-Xclang", "-O1"].map(String::from));
    }
    out
}

/// Runs as the compiler when the driver set the shim variables; returns its exit code.
pub fn run_if_asked() -> Option<u8> {
    let zig = std::env::var_os(ZIG)?;
    let target = std::env::var(TARGET).unwrap_or_default();
    let args: Vec<String> = std::env::args().skip(1).collect();
    match std::process::Command::new(zig).args(zig_args(&target, &args)).status() {
        Ok(status) => Some(status.code().map_or(1, |c| c.clamp(0, 255) as u8)),
        Err(e) => {
            eprintln!("omnicapsule-build: cannot start zig: {e}");
            Some(1)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn strings(a: &[&str]) -> Vec<String> {
        a.iter().map(|s| s.to_string()).collect()
    }

    #[test]
    fn compile_calls_get_real_o1_and_no_debug_info() {
        let out = zig_args("x86_64-windows-gnu", &strings(&["-O1", "-c", "a b.c", "-o", "a.o"]));
        assert_eq!(&out[..4], ["cc", "-target", "x86_64-windows-gnu", "-fno-sanitize=undefined"]);
        assert!(out.contains(&"a b.c".to_string()));
        // Appended after recomp's own -O1, which zig would otherwise run as -O2.
        assert_eq!(&out[out.len() - 3..], ["-g0", "-Xclang", "-O1"]);
    }

    #[test]
    fn link_calls_are_only_retargeted() {
        let out = zig_args("t", &strings(&["-shared", "-o", "x.dll", "a.o"]));
        assert_eq!(out, strings(&["cc", "-target", "t", "-fno-sanitize=undefined", "-shared", "-o", "x.dll", "a.o"]));
    }
}
