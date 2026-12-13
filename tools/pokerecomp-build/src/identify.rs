//! ROM identification: the same SHA-1 tables and header fallbacks as scripts/build.sh.

#[derive(Debug, PartialEq, Eq)]
pub struct RomId {
    pub id: &'static str,
    pub gen3: bool,
    pub verified: bool,
}

const VERIFIED: [(&str, &str); 11] = [
    ("ea9bcae617fdf159b045185467ae58b2e4a48b9a", "red"),
    ("d7037c83e1ae5b39bde3c30787637ba1d4c48ce2", "blue"),
    ("cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1", "yellow"),
    ("d8b8a3600a465308c9953dfa04f0081c05bdcb94", "gold"),
    ("49b163f7e57702bc939d642a18f591de55d92dae", "silver"),
    ("f4cd194bdee0d04ca4eac29e09b8e4e9d818c133", "crystal"),
    ("5b64eacf892920518db4ec664e62a086dd5f5bc8", "ruby"),
    ("3ccbbd45f8553c36463f13b938e833f652b793e4", "sapphire"),
    ("f3ae088181bf583e55daf962a92bb46f4f1d07b7", "emerald"),
    ("41cb23d8dccc8ebd7c649cd8fbb58eeace6e2fdc", "firered"),
    ("574fa542ffebb14be69902d1d36f1ec0a4afd71e", "leafgreen"),
];
const GEN3: [&str; 5] = ["ruby", "sapphire", "emerald", "firered", "leafgreen"];

pub fn lookup_sha1(hex: &str) -> Option<&'static str> {
    VERIFIED.iter().find(|(h, _)| *h == hex).map(|(_, id)| *id)
}

/// Text at `at..at + len`, keeping only A-Z and spaces (as build.sh's `tr` does).
fn header_text(rom: &[u8], at: usize, len: usize) -> String {
    let end = rom.len().min(at + len);
    rom.get(at..end)
        .unwrap_or_default()
        .iter()
        .filter(|b| b.is_ascii_uppercase() || **b == b' ')
        .map(|b| *b as char)
        .collect()
}

fn from_header(rom: &[u8], gba: bool) -> Option<&'static str> {
    if gba {
        let code = header_text(rom, 0xAC, 4);
        if code.len() != 4 {
            return None;
        }
        return match &code[..3] {
            "AXV" => Some("ruby"),
            "AXP" => Some("sapphire"),
            "BPE" => Some("emerald"),
            "BPR" => Some("firered"),
            "BPG" => Some("leafgreen"),
            _ => None,
        };
    }
    let title = header_text(rom, 0x134, 15);
    [("POKEMON RED", "red"), ("POKEMON BLUE", "blue"), ("POKEMON YELLOW", "yellow"),
     ("POKEMONGLD", "gold"), ("POKEMONSLV", "silver"), ("PMCRYSTAL", "crystal")]
        .iter()
        .find(|(prefix, _)| title.starts_with(prefix))
        .map(|(_, id)| *id)
}

/// `ext` is the ROM file extension without the dot.
pub fn identify(rom: &[u8], ext: &str) -> Option<RomId> {
    use sha1::{Digest, Sha1};
    let gba = match ext.to_ascii_lowercase().as_str() {
        "gb" | "gbc" => false,
        "gba" => true,
        _ => return None,
    };
    let hex: String = Sha1::digest(rom).iter().map(|b| format!("{b:02x}")).collect();
    let verified = lookup_sha1(&hex).filter(|id| GEN3.contains(id) == gba);
    let id = verified.or_else(|| from_header(rom, gba))?;
    Some(RomId { id, gen3: gba, verified: verified.is_some() })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rom_with(at: usize, bytes: &[u8]) -> Vec<u8> {
        let mut rom = vec![0u8; 0x150];
        rom[at..at + bytes.len()].copy_from_slice(bytes);
        rom
    }

    #[test]
    fn verified_sha1_maps_to_id() {
        assert_eq!(lookup_sha1("f4cd194bdee0d04ca4eac29e09b8e4e9d818c133"), Some("crystal"));
        assert_eq!(lookup_sha1("f3ae088181bf583e55daf962a92bb46f4f1d07b7"), Some("emerald"));
        assert_eq!(lookup_sha1("0000000000000000000000000000000000000000"), None);
    }

    #[test]
    fn unverified_gb_header_builds_without_recipe() {
        let found = identify(&rom_with(0x134, b"PMCRYSTAL"), "gbc");
        assert_eq!(found, Some(RomId { id: "crystal", gen3: false, verified: false }));
    }

    #[test]
    fn gba_game_code_fallback() {
        let found = identify(&rom_with(0xAC, b"BPEE"), "gba");
        assert_eq!(found, Some(RomId { id: "emerald", gen3: true, verified: false }));
    }

    #[test]
    fn unknown_rom_is_none() {
        assert_eq!(identify(&vec![0u8; 0x150], "gb"), None);
        assert_eq!(identify(&vec![0u8; 0x150], "gba"), None);
        assert_eq!(identify(&[], "gbc"), None);
        assert_eq!(identify(&rom_with(0x134, b"PMCRYSTAL"), "nds"), None);
    }
}
