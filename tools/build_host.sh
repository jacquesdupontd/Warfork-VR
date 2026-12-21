#!/bin/sh
# Warfork VR sur le Mac, sans casque : mêmes sources VR qu'au Quest, rendu OpenGL ES par ANGLE, OpenXR simulé
# par Port0r HeadlessXR (voir tools/headlessxr/README.md pour le runtime, le loader et ANGLE).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=${WF_BUILD_DIR:-/Volumes/SSD-Agents/builds.noindex/warfork-vr}
cmake -S "$ROOT/source" -B "$B/host" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DWF_VR_HOST=ON \
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5
nice -n 10 cmake --build "$B/host" -j4 --target Warfork ref_gl cgame game ui ftlib cin angelwrap snd_openal
