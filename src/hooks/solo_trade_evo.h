/*
 * omnicapsule-gen1-3 — Direct in-place Solo Trade Evolution engine (Gen 1 & Gen 2).
 *
 * Reads evolution tables, base stats, and learnsets directly from the loaded
 * ROM image so trade-evolution Pokémon evolve right at the Cable Club counter
 * without requiring a second instance or exchange.dat sidecar.
 *
 * Derived from GB-Solo-Legacy (MIT, Copyright (c) 2026 starlyner-boop).
 */
#pragma once

#include "solo_gen1.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace solo {

struct TradeEvoResult {
    bool evolved = false;
    bool blocked_by_everstone = false;
    uint8_t old_species = 0;
    uint8_t new_species = 0;
    uint8_t consumed_item = 0;
    std::string old_species_name;
    std::string new_species_name;
};

/* Evolves a Gen 1 party Mon in-place if its ROM evolution table contains an
 * EV_TRADE entry at or below its level. Recalculates stats & learns any move
 * gained at the current level. */
TradeEvoResult trade_evolve_gen1(Mon* m, int game, const uint8_t* rom, size_t rom_size);

/* Evolves a Gen 2 party Mon in-place if its ROM evolution table contains an
 * EVOLVE_TRADE entry matching its held item (or 0xFF for no item). Respects
 * Everstone (0x70), consumes required held item, recalculates stats, and learns
 * any move gained at the current level. */
TradeEvoResult trade_evolve_gen2(Mon* m, int game, const uint8_t* rom, size_t rom_size);

}  // namespace solo

