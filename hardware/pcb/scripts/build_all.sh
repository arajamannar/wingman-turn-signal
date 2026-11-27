#!/usr/bin/env bash
# Rebuild every Wingman board from its script, check it, render it and export fabrication files.
# Usage: bash hardware/pcb/scripts/build_all.sh
# Needs KiCad 10 (KICAD_BIN can point at its bin folder; default is the per-user Windows install).
set -u
cd "$(dirname "$0")/.."
KICAD_BIN="${KICAD_BIN:-$LOCALAPPDATA/Programs/KiCad/10.0/bin}"
PY="$KICAD_BIN/python.exe";  [ -x "$PY" ] || PY="$KICAD_BIN/python3"
CLI="$KICAD_BIN/kicad-cli.exe"; [ -x "$CLI" ] || CLI="$KICAD_BIN/kicad-cli"
export KICAD10_3DMODEL_DIR="${KICAD10_3DMODEL_DIR:-$KICAD_BIN/../share/kicad/3dmodels}"
fail=0
for b in chevron centre carrier; do
  echo "== $b"
  "$PY" scripts/build_$b.py 2>&1 | grep -E "^(ERC|saved)|Error|Traceback"
  pcb="$b/wingman_$b.kicad_pcb"; sch="$b/wingman_$b.kicad_sch"
  "$CLI" pcb drc --schematic-parity --refill-zones --severity-all --exit-code-violations -o "$b/drc.rpt" "$pcb" >/dev/null 2>&1
  rc=$?; grep -E "^\*\* Found" "$b/drc.rpt" | sed 's/^/   /'; [ $rc -eq 0 ] || fail=1
  fab="$b/fab"; rm -rf "$fab"; mkdir -p "$fab/gerbers"
  "$CLI" pcb export gerbers --no-protel-ext -o "$fab/gerbers" "$pcb" >/dev/null
  "$CLI" pcb export drill --format excellon --excellon-separate-th -o "$fab/gerbers/" "$pcb" >/dev/null
  "$CLI" pcb export pos --format csv --units mm --side both -o "$fab/wingman_$b-pos.csv" "$pcb" >/dev/null
  "$CLI" sch export bom --fields "Reference,Value,Footprint,\${QUANTITY}" --labels "Refs,Value,Footprint,Qty" \
        --group-by "Value,Footprint" -o "$fab/wingman_$b-bom.csv" "$sch" >/dev/null
  "$CLI" sch export pdf -o "$fab/wingman_$b-schematic.pdf" "$sch" >/dev/null
  (cd "$fab/gerbers" && python - <<EOF 2>/dev/null || powershell -NoProfile -Command "Compress-Archive -Force -Path * -DestinationPath ../wingman_$b-gerbers.zip"
import zipfile, os
with zipfile.ZipFile("../wingman_$b-gerbers.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for f in sorted(os.listdir(".")):
        z.write(f)
EOF
  )
  for side in top bottom; do
    "$CLI" pcb render --side $side --quality high --background opaque --width 1600 --height 1000 -o "renders/${b}_$side.png" "$pcb" >/dev/null 2>&1
  done
  echo "   fab files: $(ls "$fab" | tr '\n' ' ')"
done
[ $fail -eq 0 ] && echo "All boards clean." || echo "DRC problems found."
exit $fail
