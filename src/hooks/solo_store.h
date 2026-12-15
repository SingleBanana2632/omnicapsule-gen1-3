/*
 * omnicapsule-gen1-3 — Save directory locator for Gen 1-2 hooks.
 * Note: exchange.dat and Legacy Home (home.dat) are intentionally removed;
 * solo trade evolutions happen directly in-place and cross-game transfers are
 * managed externally via OpenHome + pokelauncher.
 */
#pragma once

#include <string>

namespace solo {

void set_save_dir(const std::string& dir);
const std::string& save_dir();
std::string sav_path(int game); /* <save_dir>/<id>.sav */

}  // namespace solo

