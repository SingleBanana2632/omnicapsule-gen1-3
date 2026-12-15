#include "../runtime/config.h"
#include "../hooks/solo_gen1.h"
#include "../hooks/solo_trade_evo.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int g_passed = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);            \
            return 1;                                                                    \
        }                                                                                \
        ++g_passed;                                                                      \
    } while (0)

static int test_cli_and_qol_defaults() {
    omnicapsule::RuntimeConfig cfg;
    std::string err;
    char* argv[] = {
        (char*)"omnicapsule-gen1-3",
        (char*)"--game", (char*)"fire-red",
        (char*)"--save-dir", (char*)"/tmp/saves",
        (char*)"--shader", (char*)"handheld/lcd3x.glslp",
        (char*)"--scale", (char*)"5",
        (char*)"--volume", (char*)"80",
        (char*)"--shiny-rate", (char*)"512",
        (char*)"--qol", (char*)"field_hm,caught_indicator,starters_events",
    };
    CHECK(omnicapsule::config_parse_cli((int)(sizeof(argv) / sizeof(argv[0])), argv, &cfg, &err));
    CHECK(cfg.game_id == "firered");
    CHECK(cfg.save_dir == "/tmp/saves");
    CHECK(cfg.shader == "handheld/lcd3x.glslp");
    CHECK(cfg.scale == 5);
    CHECK(cfg.volume == 80);
    CHECK(cfg.qol.shiny_rate == 512);
    CHECK(cfg.qol.solo_trade == true);
    CHECK(cfg.qol.pc_rtc == true);
    CHECK(cfg.qol.field_hm == true);
    CHECK(cfg.qol.caught_indicator == true);
    CHECK(cfg.qol.starters_events == true);
    CHECK(cfg.qol.gym_rematches == false);
    CHECK(cfg.qol.autosave == false);
    /* Gen 1 .boxes MUST stay OFF by default */
    CHECK(cfg.qol.extended_boxes == false);
    return 0;
}

static int test_json_config_and_cli_override() {
    const fs::path tmp = fs::temp_directory_path() / "omnicapsule_test_cfg.json";
    {
        std::ofstream out(tmp, std::ios::trunc);
        out << R"({
            "game": "crystal",
            "save_dir": "C:/vault/crystal",
            "shader": "crt/crt-geom.glslp",
            "scale": 3,
            "fullscreen": true,
            "volume": 65,
            "qol": {
                "solo_trade": true,
                "pc_rtc": true,
                "field_hm": true,
                "caught_indicator": true,
                "extended_boxes": false,
                "shiny_rate": 1024
            }
        })";
    }

    omnicapsule::RuntimeConfig cfg;
    std::string err;
    const std::string cfg_str = tmp.string();
    char* argv[] = {
        (char*)"omnicapsule-gen1-3",
        (char*)"--config", const_cast<char*>(cfg_str.c_str()),
        (char*)"--windowed",
        (char*)"--qol", (char*)"-field_hm,+extended_boxes",
        (char*)"--no-pc-rtc",
    };
    const bool ok = omnicapsule::config_parse_cli((int)(sizeof(argv) / sizeof(argv[0])), argv, &cfg, &err);
    std::error_code ec;
    fs::remove(tmp, ec);

    if (!ok) fprintf(stderr, "config_parse_cli error: %s\n", err.c_str());
    CHECK(ok);
    CHECK(cfg.game_id == "crystal");
    CHECK(cfg.save_dir == "C:/vault/crystal");
    CHECK(cfg.shader == "crt/crt-geom.glslp");
    CHECK(cfg.scale == 3);
    CHECK(cfg.fullscreen == false);
    CHECK(cfg.volume == 65);
    CHECK(cfg.qol.solo_trade == true);
    CHECK(cfg.qol.pc_rtc == false);
    CHECK(cfg.qol.field_hm == false);
    CHECK(cfg.qol.caught_indicator == true);
    CHECK(cfg.qol.extended_boxes == true);
    CHECK(cfg.qol.shiny_rate == 1024);
    return 0;
}

static int test_qol_none_and_all() {
    omnicapsule::QolConfig q;
    std::string err;
    CHECK(omnicapsule::config_apply_qol_spec("all", &q, &err));
    CHECK(q.solo_trade && q.field_hm && q.caught_indicator && q.starters_events && q.gym_rematches && q.box_switch);
    /* "all" still keeps extended_boxes OFF so Gen 1 saves remain standard 32 KB .sav */
    CHECK(!q.extended_boxes);

    CHECK(omnicapsule::config_apply_qol_spec("none", &q, &err));
    CHECK(!q.solo_trade && !q.field_hm && !q.caught_indicator && !q.starters_events && !q.gym_rematches &&
          !q.box_switch && !q.autosave && !q.extended_boxes && q.shiny_rate == 0);

    CHECK(!omnicapsule::config_apply_qol_spec("nonexistent_flag", &q, &err));
    return 0;
}

static int test_gen1_and_gen2_in_place_trade_evo() {
    /* Synthetic Gen 1 ROM slice verifying Kadabra (0x26) -> Alakazam (0x95) */
    const solo::Symbols& s1 = solo::symbols(solo::GAME_RED);
    std::vector<uint8_t> rom1(0x100000, 0);
    constexpr uint8_t SP_KADABRA = 0x26;
    constexpr uint8_t SP_ALAKAZAM = 0x95;
    constexpr uint8_t DEX_KADABRA = 64;
    constexpr uint8_t DEX_ALAKAZAM = 65;

    rom1[solo::rom_offset(s1.PokedexOrder) + SP_KADABRA - 1] = DEX_KADABRA;
    rom1[solo::rom_offset(s1.PokedexOrder) + SP_ALAKAZAM - 1] = DEX_ALAKAZAM;

    auto write_name10 = [&](size_t off, const std::string& name) {
        auto enc = solo::encode(name);
        std::memset(rom1.data() + off, 0x50, 10);
        for (size_t i = 0; i < enc.size() && i < 10 && enc[i] != 0x50; ++i) rom1[off + i] = enc[i];
    };
    write_name10(solo::rom_offset(s1.MonsterNames) + (SP_KADABRA - 1) * 10u, "KADABRA");
    write_name10(solo::rom_offset(s1.MonsterNames) + (SP_ALAKAZAM - 1) * 10u, "ALAKAZAM");

    /* Evolution entry for Kadabra at bank EvosMovesPointerTable, addr 0x7000 */
    const size_t ptr_off = solo::rom_offset(s1.EvosMovesPointerTable) + (SP_KADABRA - 1) * 2u;
    rom1[ptr_off] = 0x00;
    rom1[ptr_off + 1] = 0x70;
    const size_t evo_off = (size_t)s1.EvosMovesPointerTable.bank * 0x4000u + (0x7000u - 0x4000u);
    rom1[evo_off] = 3;          /* EV_TRADE */
    rom1[evo_off + 1] = 1;      /* min level */
    rom1[evo_off + 2] = SP_ALAKAZAM;
    rom1[evo_off + 3] = 0;

    /* BaseStats for Alakazam (dex 65): HP 55, Atk 50, Def 45, Spd 120, Spc 135, Psychic/Psychic */
    const size_t bs_off = solo::rom_offset(s1.BaseStats) + (DEX_ALAKAZAM - 1) * 28u;
    rom1[bs_off] = DEX_ALAKAZAM;
    rom1[bs_off + 1] = 55;
    rom1[bs_off + 2] = 50;
    rom1[bs_off + 3] = 45;
    rom1[bs_off + 4] = 120;
    rom1[bs_off + 5] = 135;
    rom1[bs_off + 6] = 0x18;
    rom1[bs_off + 7] = 0x18;

    solo::Mon m1;
    m1.gen = 1;
    m1.data[0] = SP_KADABRA;
    m1.data[solo::MON_LEVEL] = 30;
    m1.data[1] = 0; m1.data[2] = 50;   /* current HP */
    m1.data[34] = 0; m1.data[35] = 60; /* old max HP */
    std::memset(m1.nick, 0x50, solo::NAME_LENGTH);
    auto kenc = solo::encode("KADABRA");
    std::memcpy(m1.nick, kenc.data(), kenc.size());

    const solo::TradeEvoResult r1 = solo::trade_evolve_gen1(&m1, solo::GAME_RED, rom1.data(), rom1.size());
    CHECK(r1.evolved);
    CHECK(r1.old_species == SP_KADABRA);
    CHECK(r1.new_species == SP_ALAKAZAM);
    CHECK(m1.species() == SP_ALAKAZAM);
    CHECK(solo::decode(m1.nick, solo::NAME_LENGTH) == "ALAKAZAM");
    CHECK(((m1.data[34] << 8) | m1.data[35]) > 60); /* Max HP recalculated */

    /* Synthetic Gen 2 ROM slice verifying Onix (95) + Metal Coat (0x8F) -> Steelix (208) & Everstone block */
    const solo::Symbols2& s2 = solo::symbols2(solo::GAME_CRYSTAL);
    std::vector<uint8_t> rom2(0x200000, 0);
    constexpr uint8_t SP_ONIX = 95;
    constexpr uint8_t SP_STEELIX = 208;
    constexpr uint8_t ITEM_METAL_COAT = 0x8F;
    constexpr uint8_t ITEM_EVERSTONE = 0x70;

    auto write_name2 = [&](size_t off, const std::string& name) {
        auto enc = solo::encode(name);
        std::memset(rom2.data() + off, 0x50, 10);
        for (size_t i = 0; i < enc.size() && i < 10 && enc[i] != 0x50; ++i) rom2[off + i] = enc[i];
    };
    write_name2(solo::rom_offset(s2.PokemonNames) + (SP_ONIX - 1) * 10u, "ONIX");
    write_name2(solo::rom_offset(s2.PokemonNames) + (SP_STEELIX - 1) * 10u, "STEELIX");

    const size_t ptr2 = solo::rom_offset(s2.EvosAttacksPointers) + (SP_ONIX - 1) * 2u;
    rom2[ptr2] = 0x00;
    rom2[ptr2 + 1] = 0x70;
    const size_t evo2 = (size_t)s2.EvosAttacksPointers.bank * 0x4000u + (0x7000u - 0x4000u);
    rom2[evo2] = 3; /* EVOLVE_TRADE */
    rom2[evo2 + 1] = ITEM_METAL_COAT;
    rom2[evo2 + 2] = SP_STEELIX;
    rom2[evo2 + 3] = 0;

    const size_t bs2 = solo::rom_offset(s2.BaseData) + (SP_STEELIX - 1) * 32u;
    rom2[bs2] = SP_STEELIX;
    rom2[bs2 + 1] = 75;
    rom2[bs2 + 2] = 85;
    rom2[bs2 + 3] = 200;
    rom2[bs2 + 4] = 30;
    rom2[bs2 + 5] = 55;
    rom2[bs2 + 6] = 65;

    solo::Mon m2;
    m2.gen = 2;
    m2.data[0] = SP_ONIX;
    m2.data[solo::MON2_LEVEL] = 35;
    m2.data[solo::MON2_ITEM] = ITEM_EVERSTONE;
    const solo::TradeEvoResult r2_ever = solo::trade_evolve_gen2(&m2, solo::GAME_CRYSTAL, rom2.data(), rom2.size());
    CHECK(!r2_ever.evolved && r2_ever.blocked_by_everstone);

    m2.data[solo::MON2_ITEM] = 0; /* missing Metal Coat */
    const solo::TradeEvoResult r2_noitem = solo::trade_evolve_gen2(&m2, solo::GAME_CRYSTAL, rom2.data(), rom2.size());
    CHECK(!r2_noitem.evolved && !r2_noitem.blocked_by_everstone);

    m2.data[solo::MON2_ITEM] = ITEM_METAL_COAT;
    std::memset(m2.nick, 0x50, solo::NAME_LENGTH);
    auto oenc = solo::encode("ONIX");
    std::memcpy(m2.nick, oenc.data(), oenc.size());
    const solo::TradeEvoResult r2_ok = solo::trade_evolve_gen2(&m2, solo::GAME_CRYSTAL, rom2.data(), rom2.size());
    CHECK(r2_ok.evolved);
    CHECK(r2_ok.new_species == SP_STEELIX);
    CHECK(r2_ok.consumed_item == ITEM_METAL_COAT);
    CHECK(m2.species() == SP_STEELIX);
    CHECK(m2.data[solo::MON2_ITEM] == 0); /* Metal Coat consumed */
    CHECK(solo::decode(m2.nick, solo::NAME_LENGTH) == "STEELIX");
    return 0;
}

int main() {
    if (test_cli_and_qol_defaults()) return 1;
    if (test_json_config_and_cli_override()) return 1;
    if (test_qol_none_and_all()) return 1;
    if (test_gen1_and_gen2_in_place_trade_evo()) return 1;
    printf("ALL %d CHECKS PASSED\n", g_passed);
    return 0;
}
