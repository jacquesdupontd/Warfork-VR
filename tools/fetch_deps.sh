#!/bin/bash
# Dépendances téléchargées (hors dépôt) : loader OpenXR (AAR Maven Central) et en-têtes Tracy.
set -euo pipefail

DEPS="${WF_DEPS:-/Volumes/SSD-Agents/builds.noindex/warfork-vr/deps}"
XR_VER=1.1.65
XR_URL="https://repo1.maven.org/maven2/org/khronos/openxr/openxr_loader_for_android/$XR_VER/openxr_loader_for_android-$XR_VER.aar"
# Commit du sous-module source/extern/tracy de warfork (vide dans l'import)
TRACY_REV=e49c25f2

mkdir -p "$DEPS"

if [ ! -f "$DEPS/openxr/lib/arm64-v8a/libopenxr_loader.so" ] || [ ! -f "$DEPS/openxr/include/openxr/openxr_platform.h" ] ||
   [ "$(cat "$DEPS/openxr/VERSION" 2>/dev/null)" != "$XR_VER" ]; then
	tmp=$(mktemp -d "$DEPS/dl.XXXXXX")
	curl -fsSL -o "$tmp/loader.aar" "$XR_URL"
	sum=$(curl -fsSL "$XR_URL.sha1")
	got=$(/usr/bin/shasum -a 1 "$tmp/loader.aar" | cut -d' ' -f1)
	[ "$got" = "${sum%% *}" ] || { echo "Somme SHA1 invalide pour l'AAR OpenXR" >&2; exit 1; }
	mkdir "$tmp/aar"
	unzip -q "$tmp/loader.aar" -d "$tmp/aar"
	so=$(find "$tmp/aar" -name libopenxr_loader.so -path '*arm64-v8a*' | head -n 1)
	hdr=$(find "$tmp/aar" -name openxr.h | head -n 1)
	[ -n "$so" ] && [ -n "$hdr" ] || { echo "AAR OpenXR : loader ou en-têtes introuvables" >&2; exit 1; }
	rm -rf "$DEPS/openxr"
	mkdir -p "$DEPS/openxr/lib/arm64-v8a" "$DEPS/openxr/include/openxr"
	cp "$so" "$DEPS/openxr/lib/arm64-v8a/"
	cp "$(dirname "$hdr")"/*.h "$DEPS/openxr/include/openxr/"
	echo "$XR_VER" > "$DEPS/openxr/VERSION"
	rm -rf "$tmp"
fi

if [ ! -f "$DEPS/tracy/public/tracy/TracyC.h" ]; then
	tmp=$(mktemp -d "$DEPS/dl.XXXXXX")
	curl -fsSL -o "$tmp/tracy.tar.gz" "https://github.com/wolfpld/tracy/archive/$TRACY_REV.tar.gz"
	mkdir "$tmp/x"
	tar -xzf "$tmp/tracy.tar.gz" -C "$tmp/x"
	pub=$(find "$tmp/x" -maxdepth 2 -type d -name public | head -n 1)
	[ -f "$pub/tracy/TracyC.h" ] || { echo "Tracy : TracyC.h introuvable" >&2; exit 1; }
	mkdir -p "$DEPS/tracy"
	rm -rf "$DEPS/tracy/public"
	cp -R "$pub" "$DEPS/tracy/public"
	rm -rf "$tmp"
fi

echo "Dépendances prêtes dans $DEPS"
