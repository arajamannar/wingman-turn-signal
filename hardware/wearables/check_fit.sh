#!/usr/bin/env bash
# SPDX-License-Identifier: CERN-OHL-P-2.0
# Containment and collision check for the Wingman wearable and handlebar enclosures.
# Usage: bash hardware/wearables/check_fit.sh   (needs OpenSCAD on the PATH or in the default Windows location)
#
# Same method as hardware/check_fit.sh: each .scad file has
#   part="check"   -> intersection of items a and b   (must be empty: no collision)
#   part="outside" -> item a minus the cavity          (must be empty: item is inside)
# OpenSCAD prints "top level object is empty" for an empty result; anything else is a failure.
# An unknown item name stops OpenSCAD with an assertion, so a typo cannot pass silently.
set -u
cd "$(dirname "$0")"
OS="${OPENSCAD:-openscad}"
command -v "$OS" >/dev/null 2>&1 || OS="/c/Program Files/OpenSCAD/openscad.com"
TMP="$(mktemp -d)"
fail=0
count=0

run() { # $1 file, $2 part, $3 a, $4 b, $5 label, $6.. extra -D definitions
    local f=$1 p=$2 ia=$3 ib=$4 label=$5; shift 5
    local out
    out=$("$OS" -o "$TMP/x.stl" -D "part=\"$p\"" -D "a=\"$ia\"" -D "b=\"$ib\"" "$@" "$f" 2>&1)
    count=$((count + 1))
    if grep -q "top level object is empty" <<<"$out"; then echo "ok    $label"
    else echo "FAIL  $label"; fail=$((fail + 1)); fi
}

skipped() { # $1 "a b", rest: list of "x y" pairs to skip
    local pair=$1; shift
    for s in "$@"; do [ "$s" = "$pair" ] && return 0; done
    return 1
}

# suite <file> <title> <shells> <components> <skip pairs> [extra -D ...]
#   every component must lie inside the cavity; every pair of shells and components must be disjoint,
#   except the listed pairs (screws are meant to bite into their pilot holes).
suite() {
    local f=$1 title=$2 shells=$3 comps=$4 skips=$5; shift 5
    echo "== $title"
    local -a S C ALL SK
    read -r -a S <<<"$shells"
    read -r -a C <<<"$comps"
    IFS=',' read -r -a SK <<<"$skips"
    ALL=("${S[@]}" "${C[@]}")
    for c in "${C[@]}"; do
        case $c in screws|m2|m3|bar|web) continue ;; esac   # fasteners, bar and strap sit partly outside by design
        run "$f" outside "$c" "" "$c inside cavity" "$@"
    done
    for ((i = 0; i < ${#ALL[@]}; i++)); do
        for ((j = i + 1; j < ${#ALL[@]}; j++)); do
            skipped "${ALL[$i]} ${ALL[$j]}" "${SK[@]}" && continue
            run "$f" check "${ALL[$i]}" "${ALL[$j]}" "${ALL[$i]} x ${ALL[$j]}" "$@"
        done
    done
}

suite wingman_wrist_pod.scad "wrist pod (strap slots)" \
    "base lid" "xiao batt screws" "base screws,lid screws"
suite wingman_wrist_pod.scad "wrist pod (spring-bar lugs)" \
    "base lid" "xiao batt screws" "base screws,lid screws" -D 'strap="springbar"'
suite wingman_helmet_clip.scad "helmet clip" \
    "base lid" "xiao batt screws web" "base screws,lid screws,lid web,xiao web,batt web,screws web"
suite wingman_handlebar_node.scad "handlebar node, 22.2 mm bar" \
    "base lid cap" "bar xiao mpr drv batt motor swL swR m3 m2" "base m2,lid m2"
suite wingman_handlebar_node.scad "handlebar node, 31.8 mm bar" \
    "base lid cap" "bar xiao mpr drv batt motor swL swR m3 m2" "base m2,lid m2" -D 'bar_d=31.8'

rm -rf "$TMP"
echo
if [ $fail -eq 0 ]; then echo "All $count checks passed."; else echo "$fail of $count checks failed."; fi
exit $fail
