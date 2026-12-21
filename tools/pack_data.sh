#!/bin/bash
# Assemble les données du jeu (dossier assets/ du dépôt officiel, tag v2.16.0) en pk3 dans $B/data/basewf.
# Les données ne sont ni dans ce dépôt ni dans la sauvegarde nocturne (builds.noindex).
set -euo pipefail
B=${WF_BUILD_DIR:-/Volumes/SSD-Agents/builds.noindex/warfork-vr}
UP=${WF_UPSTREAM:-/Volumes/SSD-Agents/agents.noindex/warfork-vr/upstream-2.16}
if [ ! -d "$UP/assets/data0_21" ]; then
	git clone --filter=blob:none --depth 1 --branch v2.16.0 https://github.com/TeamForbiddenLLC/warfork-qfusion.git "$UP"
fi
OUT=$B/data/basewf
mkdir -p "$OUT"
for d in data0_000_21 data0_000_21pure data0_21 data0_21pure data1_21pure; do
	rm -f "$OUT/$d.pk3"
	(cd "$UP/assets/$d" && nice -n 10 zip -q -r -n .ogg:.jpg:.png:.pk3 "$OUT/$d.pk3" . -x '.*')
done
cp "$UP"/assets/map_*.pk3 "$OUT/"
cp -R "$UP"/assets/configs "$UP"/assets/profiles "$UP"/assets/*.cfg "$OUT/"
du -sh "$OUT"
