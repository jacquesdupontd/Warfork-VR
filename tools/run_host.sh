#!/bin/sh
# Lance Warfork VR sur le Mac face à HeadlessXR.
# usage : tools/run_host.sh <script.json> <dossier_de_sortie> [arguments moteur, ex. +map wfdm1]
# Le dossier d'exécution (données liées, modules hôte) est reconstruit dans $B/host-run.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=${WF_BUILD_DIR:-/Volumes/SSD-Agents/builds.noindex/warfork-vr}
R=$B/host-run
SCRIPT=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
mkdir -p "$2" && OUT=$(cd "$2" && pwd)
shift 2

python3 "$ROOT/tools/make_vr_pak.py" "$B/data/basewf"
mkdir -p "$R/basewf" "$R/libs"
ln -sf "$B"/data/basewf/*.pk3 "$B"/data/basewf/*.cfg "$R/basewf/"
[ -d "$R/basewf/configs" ] || cp -R "$B/data/basewf/configs" "$B/data/basewf/profiles" "$R/basewf/"
ln -sf "$B"/host/warfork-qfusion/basewf/*.dylib "$R/basewf/"
ln -sf "$B"/host/warfork-qfusion/libs/*.dylib "$R/libs/"
ln -sf "$B/host/warfork-qfusion/Warfork" "$R/Warfork"
for f in "$ROOT"/android/basewf/*.cfg "$ROOT"/tools/tests/*.cfg; do [ -f "$f" ] && cp "$f" "$R/basewf/"; done

cd "$R"
XR_RUNTIME_JSON="$B/openxr-loader-mac/port0r_headlessxr.json" CV_SCRIPT="$SCRIPT" CV_OUT="$OUT" \
	exec perl -e 'alarm shift @ARGV; exec @ARGV' "${WF_TIMEOUT:-300}" \
	./Warfork +set fs_usehomedir 0 +set r_multithreading 0 +set cl_maxfps 0 +set s_module 0 "$@"
