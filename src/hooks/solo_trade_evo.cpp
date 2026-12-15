/*
 * omnicapsule-gen1-3 — Direct in-place Solo Trade Evolution engine (Gen 1 & Gen 2).
 * Derived from GB-Solo-Legacy (MIT, Copyright (c) 2026 starlyner-boop).
 */
#include "solo_trade_evo.h"

#include <cstring>

namespace solo {

namespace {

constexpr uint8_t EVO_ITEM1 = 2;
constexpr uint8_t EVO_TRADE = 3;
constexpr uint8_t EVO_STAT2 = 5;
constexpr uint8_t EVERSTONE2 = 0x70;

int ceil_sqrt(int v) {
    int s = 0;
    while (s * s < v && s < 255) ++s;
    return s;
}

int calc_stat(int base, int dv, int statexp, int level, bool is_hp) {
    const int v = (((base + dv) * 2 + ceil_sqrt(statexp) / 4) * level) / 100;
    return is_hp ? v + level + 10 : v + 5;
}

void put16(uint8_t* p, int v) {
    if (v > 999) v = 999;
    if (v < 0) v = 0;
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

int get16(const uint8_t* p) { return (p[0] << 8) | p[1]; }

struct Dvs {
    int hp, atk, def, spd, spc;
};

Dvs read_dvs(const uint8_t* d) {
    Dvs v;
    v.atk = d[0] >> 4;
    v.def = d[0] & 15;
    v.spd = d[1] >> 4;
    v.spc = d[1] & 15;
    v.hp = ((v.atk & 1) << 3) | ((v.def & 1) << 2) | ((v.spd & 1) << 1) | (v.spc & 1);
    return v;
}

struct RomView {
    const uint8_t* p;
    size_t n;
    uint8_t at(size_t o) const { return o < n ? p[o] : 0; }
};

size_t far_ptr(const RomView& r, SoloFar table, size_t entry) {
    if (entry + 1 >= r.n) return (size_t)-1;
    const uint16_t ptr = (uint16_t)(r.at(entry) | (r.at(entry + 1) << 8));
    if (ptr < 0x4000 || ptr >= 0x8000) return (size_t)-1;
    return (size_t)table.bank * 0x4000u + (ptr - 0x4000u);
}

bool gen1_base(const uint8_t* rom, size_t rom_size, int game, uint8_t dex, uint8_t out[8]) {
    if (!rom || dex == 0 || dex > 151) return false;
    size_t off;
    if (dex == 151 && game != GAME_YELLOW) {
        off = rom_offset({0x01, 0x425B}); /* MewBaseStats (Red/Blue) */
    } else {
        off = rom_offset(symbols(game).BaseStats) + (size_t)(dex - 1) * 28u;
    }
    if (off + 9 > rom_size || rom[off] != dex) return false;
    std::memcpy(out, rom + off + 1, 8);
    return true;
}

bool gen2_base(const uint8_t* rom, size_t rom_size, int game, uint8_t dex, uint8_t out[6]) {
    if (!rom || dex == 0 || dex > 251) return false;
    const size_t off = rom_offset(symbols2(game).BaseData) + (size_t)(dex - 1) * 32u;
    if (off + 7 > rom_size || rom[off] != dex) return false;
    std::memcpy(out, rom + off + 1, 6);
    return true;
}

void put_name(uint8_t* dst, const std::string& s) {
    std::vector<uint8_t> e = encode(s);
    std::memset(dst, 0x50, NAME_LENGTH);
    for (size_t i = 0; i < e.size() && i < 10 && e[i] != 0x50; ++i) dst[i] = e[i];
}

void learn_at_level(const RomView& r, size_t learnset, int level, uint8_t* moves, uint8_t* pp, size_t moves_table,
                    int move_len) {
    for (size_t o = learnset; o != (size_t)-1 && r.at(o) != 0 && o < learnset + 128; o += 2) {
        if (r.at(o) != level) continue;
        const uint8_t mv = r.at(o + 1);
        if (mv == 0) continue;
        int slot = -1;
        bool known = false;
        for (int k = 0; k < 4; ++k) {
            known = known || moves[k] == mv;
            if (moves[k] == 0 && slot < 0) slot = k;
        }
        if (known || slot < 0) continue;
        moves[slot] = mv;
        pp[slot] = r.at(moves_table + (size_t)(mv - 1) * (size_t)move_len + 5u);
    }
}

}  // namespace

TradeEvoResult trade_evolve_gen1(Mon* m, int game, const uint8_t* rom, size_t rom_size) {
    TradeEvoResult res;
    if (!m || !rom || rom_size < 0x8000 || game_gen(game) != 1) return res;
    const RomView r{rom, rom_size};
    const Symbols& s = symbols(game);
    uint8_t* d = m->data;
    const uint8_t sp = d[0];
    if (sp == 0) return res;

    size_t o = far_ptr(r, s.EvosMovesPointerTable, rom_offset(s.EvosMovesPointerTable) + (size_t)(sp - 1) * 2u);
    if (o == (size_t)-1) return res;

    const int level = d[MON_LEVEL];
    uint8_t next = 0;
    for (int guard = 0; guard < 8 && r.at(o) != 0; ++guard) {
        const uint8_t kind = r.at(o);
        if (kind == EVO_TRADE && !next && level >= r.at(o + 1)) next = r.at(o + 2);
        o += (kind == EVO_ITEM1) ? 4u : 3u;
    }
    if (!next) return res;

    const uint8_t dex = pokedex_number(game, rom, rom_size, next);
    uint8_t base[8];
    if (dex == 0 || !gen1_base(rom, rom_size, game, dex, base)) return res;

    const std::string old_name = species_name(game, rom, rom_size, sp);
    const std::string new_name = species_name(game, rom, rom_size, next);
    const bool default_name = decode(m->nick, NAME_LENGTH) == old_name;

    d[0] = next;
    d[5] = base[5];
    d[6] = base[6];

    const Dvs dv = read_dvs(d + 27);
    const int old_max = get16(d + 34);
    const int maxhp = calc_stat(base[0], dv.hp, get16(d + 17), level, true);
    int hp = get16(d + MON_HP);
    if (hp > 0) hp += maxhp - old_max;
    if (hp > maxhp) hp = maxhp;
    if (hp < 0) hp = 0;
    put16(d + MON_HP, hp);
    put16(d + 34, maxhp);
    put16(d + 36, calc_stat(base[1], dv.atk, get16(d + 19), level, false));
    put16(d + 38, calc_stat(base[2], dv.def, get16(d + 21), level, false));
    put16(d + 40, calc_stat(base[3], dv.spd, get16(d + 23), level, false));
    put16(d + 42, calc_stat(base[4], dv.spc, get16(d + 25), level, false));

    size_t o2 = far_ptr(r, s.EvosMovesPointerTable, rom_offset(s.EvosMovesPointerTable) + (size_t)(next - 1) * 2u);
    if (o2 != (size_t)-1) {
        for (int guard = 0; guard < 8 && r.at(o2) != 0; ++guard) o2 += (r.at(o2) == EVO_ITEM1) ? 4u : 3u;
        learn_at_level(r, o2 + 1u, level, d + 8, d + 29, rom_offset(s.Moves), 6);
    }
    if (default_name) put_name(m->nick, new_name);

    res.evolved = true;
    res.old_species = sp;
    res.new_species = next;
    res.old_species_name = old_name;
    res.new_species_name = new_name;
    return res;
}

TradeEvoResult trade_evolve_gen2(Mon* m, int game, const uint8_t* rom, size_t rom_size) {
    TradeEvoResult res;
    if (!m || !rom || rom_size < 0x8000 || game_gen(game) != 2) return res;
    const RomView r{rom, rom_size};
    const Symbols2& s = symbols2(game);
    uint8_t* d = m->data;
    const uint8_t sp = d[0];
    const uint8_t item = d[MON2_ITEM];
    if (sp == 0 || sp > 251) return res;
    if (item == EVERSTONE2) {
        res.blocked_by_everstone = true;
        return res;
    }

    auto evos = [&](uint8_t species) {
        return far_ptr(r, s.EvosAttacksPointers, rom_offset(s.EvosAttacksPointers) + (size_t)(species - 1) * 2u);
    };
    size_t o = evos(sp);
    if (o == (size_t)-1) return res;

    uint8_t next = 0;
    bool uses_item = false;
    for (int guard = 0; guard < 8 && r.at(o) != 0; ++guard) {
        const uint8_t kind = r.at(o);
        if (kind == EVO_TRADE && !next && (r.at(o + 1) == 0xFF || r.at(o + 1) == item)) {
            next = r.at(o + 2);
            uses_item = (r.at(o + 1) != 0xFF);
        }
        o += (kind == EVO_STAT2) ? 4u : 3u;
    }
    if (!next || next > 251) return res;

    uint8_t base[6];
    if (!gen2_base(rom, rom_size, game, next, base)) return res;

    const std::string old_name = species_name(game, rom, rom_size, sp);
    const std::string new_name = species_name(game, rom, rom_size, next);
    const bool default_name = decode(m->nick, NAME_LENGTH) == old_name;

    d[0] = next;
    if (uses_item) {
        res.consumed_item = item;
        d[MON2_ITEM] = 0;
    }

    const int level = d[MON2_LEVEL];
    const Dvs dv = read_dvs(d + MON2_DVS);
    const int old_max = get16(d + 36);
    const int maxhp = calc_stat(base[0], dv.hp, get16(d + 11), level, true);
    int hp = get16(d + 34);
    if (hp > 0) hp += maxhp - old_max;
    if (hp > maxhp) hp = maxhp;
    if (hp < 0) hp = 0;
    put16(d + 34, hp);
    put16(d + 36, maxhp);
    put16(d + 38, calc_stat(base[1], dv.atk, get16(d + 13), level, false));
    put16(d + 40, calc_stat(base[2], dv.def, get16(d + 15), level, false));
    put16(d + 42, calc_stat(base[3], dv.spd, get16(d + 17), level, false));
    put16(d + 44, calc_stat(base[4], dv.spc, get16(d + 19), level, false));
    put16(d + 46, calc_stat(base[5], dv.spc, get16(d + 19), level, false));

    size_t o2 = evos(next);
    if (o2 != (size_t)-1) {
        for (int guard = 0; guard < 8 && r.at(o2) != 0; ++guard) o2 += (r.at(o2) == EVO_STAT2) ? 4u : 3u;
        learn_at_level(r, o2 + 1u, level, d + MON2_MOVES, d + 23, rom_offset(s.Moves), 7);
    }
    if (default_name) put_name(m->nick, new_name);

    res.evolved = true;
    res.old_species = sp;
    res.new_species = next;
    res.old_species_name = old_name;
    res.new_species_name = new_name;
    return res;
}

}  // namespace solo

