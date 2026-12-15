#!/usr/bin/env bash
# Writes the Gen 1-2 recipe for each game from ROM-free inputs (pret .sym files and
# patch_template.c). Used by build.sh and by the release kit; the only recipe source.
#
# Usage: scripts/gen_recipes.sh <out_dir> [id...]
# Per id: <id>_patch.c, <id>.sym, manifest.json (@ROM_SHA256@/@ROM_SIZE@ to fill in),
# args.txt (extra gbrecomp arguments, one per line, paths relative to the recipe dir).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PRET="$ROOT/third_party/pret"
[[ $# -ge 1 ]] || { echo "usage: gen_recipes.sh <out_dir> [id...]" >&2; exit 2; }
OUT="$1"; shift
ids=("$@")
[[ ${#ids[@]} -gt 0 ]] || ids=(red blue yellow gold silver crystal)

declare -A SYMFILE=(
    [red]=pokered.sym [blue]=pokeblue.sym [yellow]=pokeyellow.sym
    [gold]=pokegold.sym [silver]=pokesilver.sym [crystal]=pokecrystal.sym
)
declare -A GAMEIDX=([red]=0 [blue]=1 [yellow]=2 [gold]=3 [silver]=4 [crystal]=5)
declare -A DESKFN=(
    [red]=CableClubNPC [blue]=CableClubNPC [yellow]=CableClubNPC
    [gold]=SetBitsForLinkTradeRequest [silver]=SetBitsForLinkTradeRequest [crystal]=SetBitsForLinkTradeRequest
)
declare -A INTROFN=(
    [red]=PlayIntro [blue]=PlayIntro [yellow]=PlayIntro
    [gold]=SplashScreen [silver]=SplashScreen [crystal]=SplashScreen
)

for id in "${ids[@]}"; do
    [[ -n "${SYMFILE[$id]:-}" ]] || { echo "Unknown game: $id" >&2; exit 2; }
    args=()
    sym="$PRET/${SYMFILE[$id]}"
    pkg="$OUT/$id"
    mkdir -p "$pkg"
    cp "$sym" "$pkg/$id.sym"
    sed -e "s/@ID@/$id/g" -e "s/@GAME@/${GAMEIDX[$id]}/g" \
        "$ROOT/src/hooks/native/patch_template.c" > "$pkg/${id}_patch.c"
    fid() {
        local v
        v="$(grep -E "^[0-9a-f]{2}:[0-9a-f]{4} $1\$" "$sym" | head -1 | cut -d' ' -f1)"
        printf 'gbfn:v1:00%s:%s' "${v%%:*}" "${v##*:}"
    }
    music_bindings() {
        local f
        for f in Audio1_UpdateMusic Audio2_UpdateMusic Audio3_UpdateMusic; do
            grep -qE " $f\$" "$sym" &&
                printf ', { "function": "%s", "replace": "solo_%s_sound_engine", "entry_contract": "return-stack" }' "$(fid "$f")" "$id"
        done
        return 0
    }
    extra=""
    if [[ "$id" == gold || "$id" == silver || "$id" == crystal ]]; then
        extra=", { \"function\": \"$(fid LoadEnemyMon)\", \"post\": \"solo_${id}_enemy_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadObjectEvents)\", \"post\": \"solo_${id}_objects_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid RefreshMapSprites)\", \"post\": \"solo_${id}_objects_kept\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckSpecialPhoneCall)\", \"post\": \"solo_${id}_phone_check\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DrawEnemyHUD)\", \"post\": \"solo_${id}_enemy_hud\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PokeBallEffect)\", \"replace\": \"solo_${id}_ball\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DelayFrame)\", \"post\": \"solo_${id}_frame\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadTrainerParty)\", \"post\": \"solo_${id}_trainer_read\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PlayVictoryMusic)\", \"replace\": \"solo_${id}_victory\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid _UpdateSound)\", \"replace\": \"solo_${id}_sound_engine\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PrintWinLossText)\", \"replace\": \"solo_${id}_win_text\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid SaveBox)\", \"post\": \"solo_${id}_box_saved\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadBox)\", \"post\": \"solo_${id}_box_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckMenuOW)\", \"replace\": \"solo_${id}_menu_ow\", \"entry_contract\": \"return-stack\" }"
    else
        extra=", { \"function\": \"$(fid LoadMapHeader)\", \"post\": \"solo_${id}_map_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid JoypadOverworld)\", \"replace\": \"solo_${id}_overworld\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ChangeBox)\", \"replace\": \"solo_${id}_change_box\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DrawEnemyHUDAndHPBar)\", \"post\": \"solo_${id}_enemy_hud\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ItemUseBall)\", \"replace\": \"solo_${id}_ball\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid IsSpriteOrSignInFrontOfPlayer)\", \"post\": \"solo_${id}_front\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadTrainer)\", \"post\": \"solo_${id}_trainer_read\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PrintEndBattleText)\", \"replace\": \"solo_${id}_victory\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid FadeOutAudio)\", \"replace\": \"solo_${id}_sound_fade\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid RunPaletteCommand)\", \"replace\": \"solo_${id}_palette_cmd\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid IsItemInBag)\", \"replace\": \"solo_${id}_item_in_bag\", \"entry_contract\": \"return-stack\" }$(music_bindings), { \"function\": \"$(fid DelayFrame)\", \"post\": \"solo_${id}_frame\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CopyVideoData)\", \"pre\": \"solo_${id}_video_pre\", \"post\": \"solo_${id}_video_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadCurrentMapView)\", \"post\": \"solo_${id}_map_view\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReloadMapData)\", \"post\": \"solo_${id}_tileset_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReloadTilesetTilePatterns)\", \"post\": \"solo_${id}_tileset_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadTileBlockMap)\", \"post\": \"solo_${id}_block_map\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckForTilePairCollisions2)\", \"pre\": \"solo_${id}_pair_pre\", \"post\": \"solo_${id}_pair_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckForJumpingAndTilePairCollisions)\", \"pre\": \"solo_${id}_pair_pre\", \"post\": \"solo_${id}_pair_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid GetTileAndCoordsInFrontOfPlayer)\", \"post\": \"solo_${id}_front_tile\", \"entry_contract\": \"return-stack\" }"
    fi

    cat > "$pkg/manifest.json" <<EOF
{
  "schema": "gbrecomp.native-patch",
  "version": 1,
  "patch_id": "omnicapsule.$id",
  "rom": { "sha256": "@ROM_SHA256@", "size": @ROM_SIZE@ },
  "sources": ["${id}_patch.c"],
  "bindings": [
    { "function": "$(fid "${DESKFN[$id]}")", "replace": "solo_${id}_cable_club", "entry_contract": "return-stack" },
    { "function": "$(fid "${INTROFN[$id]}")", "replace": "solo_${id}_play_intro", "entry_contract": "return-stack" }$extra
  ]
}
EOF
    entries=(PokeBallEffect)
    [[ "$id" == red || "$id" == blue || "$id" == yellow ]] && entries=(ChangeBox ItemUseBall)
    for e in "${entries[@]}"; do
        v="$(grep -E "^[0-9a-f]{2}:[0-9a-f]{4} $e\$" "$sym" | head -1 | cut -d' ' -f1)"
        args+=(--add-entry-point "0x${v%%:*}:${v##*:}")
    done
    args+=(--native-patch manifest.json --symbols "$id.sym")
    printf '%s\n' "${args[@]}" > "$pkg/args.txt"
done
