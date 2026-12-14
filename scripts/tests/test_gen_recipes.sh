#!/usr/bin/env bash
# gen_recipes.sh writes a complete recipe for each Gen 1-2 game (no ROM needed).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
PY="$(command -v python3 || command -v python)"
"$PY" -c "" 2>/dev/null || PY="$(command -v python)"
bash "$ROOT/scripts/gen_recipes.sh" "$tmp"
for id in red blue yellow gold silver crystal; do
    d="$tmp/$id"
    for f in "${id}_patch.c" "$id.sym" manifest.json args.txt; do
        [[ -s "$d/$f" ]] || fail "$id: missing $f"
    done
    grep -q '@ID@\|@GAME@' "$d/${id}_patch.c" && fail "$id: template not substituted"
    zeros="$(printf '0%.0s' {1..64})"
    sed -e "s/@ROM_SHA256@/$zeros/" -e "s/@ROM_SIZE@/1/" "$d/manifest.json" > "$d/m.json"
    (cd "$d" && "$PY" -c "import json;m=json.load(open('m.json'));assert m['rom']=={'sha256':'0'*64,'size':1}") || fail "$id: manifest"
    grep -qx -- '--native-patch' "$d/args.txt" || fail "$id: no --native-patch"
    grep -qx -- "$id.sym" "$d/args.txt" || fail "$id: no symbols arg"
done
[[ "$(grep -cx -- '--add-entry-point' "$tmp/red/args.txt")" == 2 ]] || fail "red: entry points"
[[ "$(grep -cx -- '--add-entry-point' "$tmp/crystal/args.txt")" == 1 ]] || fail "crystal: entry points"
# A subset can be requested.
bash "$ROOT/scripts/gen_recipes.sh" "$tmp/one" gold
[[ -s "$tmp/one/gold/args.txt" && ! -e "$tmp/one/red" ]] || fail "subset"
echo "test_gen_recipes: PASS"
