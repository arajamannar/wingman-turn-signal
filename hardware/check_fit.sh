#!/usr/bin/env bash
# Collision and containment check for the rear-unit electronics.
# Usage: bash hardware/check_fit.sh   (needs OpenSCAD on the PATH or in the default Windows location)
set -u
cd "$(dirname "$0")"
OS="${OPENSCAD:-openscad}"
command -v "$OS" >/dev/null 2>&1 || OS="/c/Program Files/OpenSCAD/openscad.com"
TMP="$(mktemp -d)"
items=(housing leds projL projR cell charger boost carrier xiao cparts imu)
extra=("lensL keepout" "lensR keepout" "keepout cell" "keepout xiao" "keepout cparts" "keepout imu" "keepout charger" "keepout boost")
fail=0
run() { # $1 part, $2 a, $3 b, $4 label
  local out; out=$("$OS" -o "$TMP/x.stl" -D "part=\"$1\"" -D "a=\"$2\"" -D "b=\"$3\"" wingman_internals.scad 2>&1)
  if grep -q "top level object is empty" <<<"$out"; then echo "ok    $4"
  else echo "FAIL  $4"; fail=1; fi
}
for ((i=1; i<${#items[@]}; i++)); do run outside "${items[$i]}" "" "${items[$i]} inside housing"; done
for ((i=0; i<${#items[@]}; i++)); do
  for ((j=i+1; j<${#items[@]}; j++)); do run check "${items[$i]}" "${items[$j]}" "${items[$i]} x ${items[$j]}"; done
done
for p in "${extra[@]}"; do set -- $p; run check "$1" "$2" "$1 x $2 (light path)"; done
rm -rf "$TMP"
[ $fail -eq 0 ] && echo "All parts fit." || echo "Collisions found."
exit $fail
