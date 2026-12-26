#!/usr/bin/env bash
# Builds subckt_match with netlist-db as its reader, and spice_query of netlist-db. Does nothing if both are up to date.
#   NETLIST_DB=path   the sources of netlist-db. Without it, they are looked for next to this repository, then cloned.
set -euo pipefail
root=${SGM_ROOT:-$(cd "$(dirname "$0")/../../../.." && pwd)}
[ -f "$root/include/sgm/matcher.h" ] || { echo "setup: $root is not subckt_graph_match. Set SGM_ROOT" >&2; exit 1; }
build=$root/build-skill
mkdir -p "$build"

db=${NETLIST_DB:-}
if [ -z "$db" ]; then
  for place in "$root/../netlist-db" "$root/../lang0722/netlist-db" "$build/netlist-db-src"; do
    if [ -f "$place/tools/spice_query.cc" ]; then db=$place; break; fi
  done
fi
if [ -z "$db" ]; then
  db=$build/netlist-db-src
  echo "cloning netlist-db into $db"
  git clone --quiet --depth 1 https://github.com/Lang0722/netlist-db "$db"
fi
[ -f "$db/tools/spice_query.cc" ] || { echo "setup: $db does not hold the sources of netlist-db" >&2; exit 1; }
db=$(cd "$db" && pwd)

log=$build/setup.log
if ! { cmake -S "$root" -B "$build" -DSGM_NETLIST_DB="$db" -DSGM_TESTS=OFF &&
       cmake --build "$build" --target subckt_match -j "$(getconf _NPROCESSORS_ONLN)"; } > "$log" 2>&1; then
  tail -30 "$log" >&2
  echo "setup: the build failed, see $log" >&2
  exit 1
fi

# As a part of another project, netlist-db builds its library alone, so its query tool is compiled here.
library=$build/netlist-db/libspice.a
if [ ! -x "$build/spice_query" ] || [ "$library" -nt "$build/spice_query" ] ||
   [ "$db/tools/spice_query.cc" -nt "$build/spice_query" ]; then
  compiler=$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' "$build/CMakeCache.txt")
  "$compiler" -std=c++17 -O2 -I"$db/include" -I"$db/src" -I"$db/tools" "$db/tools/spice_query.cc" "$library" \
    -pthread -o "$build/spice_query"
fi
echo "ready: $build/subckt_match, $build/spice_query"
