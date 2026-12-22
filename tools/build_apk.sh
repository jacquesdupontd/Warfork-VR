#!/bin/bash
# Compile Warfork VR (arm64) et fabrique l'APK signé, hors de l'arbre des sources.
#
#   tools/build_apk.sh              APK de développement : clé de debug, déboguable, données poussées par tools/deploy.sh
#   RELEASE=1 tools/build_apk.sh    APK de sortie : sans les données du jeu (seulement nos pages VR), signé par la
#                                   clé Port0r, non déboguable. Dépose dans $OUT/release : Port0r-WarforkVR-v<version>-quest3.apk,
#                                   SHA256SUMS.txt, THIRD-PARTY-NOTICES.txt, INSTALL.md
#   WF_ALLINONE=1 tools/build_apk.sh  tout-en-un signé avec la clé de debug (essai de l'APK de sortie)
#
# La version vient de android/version.txt (versionCode = majeur*10000 + mineur*100 + correctif).
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK="${ANDROID_SDK:-$HOME/android-sdk}"
NDK="$SDK/ndk/27.2.12479018"
BT="$SDK/build-tools/34.0.0"
TC="$NDK/toolchains/llvm/prebuilt/darwin-x86_64"
OUT="${WF_OUT:-$ROOT/build}"
export WF_DEPS="${WF_DEPS:-$OUT/deps}"
CMAKE="${CMAKE:-/opt/homebrew/bin/cmake}"
NINJA="${NINJA:-/opt/homebrew/bin/ninja}"
APK="$OUT/warforkvr.apk"

RELEASE="${RELEASE:-0}"
# Les sons, musiques et une partie des images de Warfork sont « tous droits réservés » (Team Forbidden) :
# une sortie publique ne les embarque pas. WF_ALLINONE=1 reste pour un usage personnel.
ALLINONE="${WF_ALLINONE:-0}"
VERSION=$(tr -d '[:space:]' <"$ROOT/android/version.txt")
IFS=. read -r V_MAJOR V_MINOR V_PATCH <<<"$VERSION"
VERSION_CODE=$((V_MAJOR * 10000 + V_MINOR * 100 + V_PATCH))

# clé de signature : celle de Port0r pour une sortie (jamais une clé de debug : c'est celle de cette machine)
if [ "$RELEASE" = 1 ]; then
	PROPS="${KEYSTORE_PROPERTIES:-$HOME/.igor/secrets/port0r-release.properties}"
	[ -f "$PROPS" ] || { echo "Clé de sortie absente : $PROPS" >&2; exit 1; }
	get() { sed -n "s/^$1=//p" "$PROPS" | head -n 1; }
	KEYSTORE=$(get storeFile)
	case "$KEYSTORE" in /*) ;; *) KEYSTORE="$(dirname "$PROPS")/$KEYSTORE" ;; esac
	[ -f "$KEYSTORE" ] || { echo "Fichier de clé introuvable : $KEYSTORE" >&2; exit 1; }
	WF_KS_PASS=$(get storePassword)
	WF_KEY_PASS=$(get keyPassword)
	export WF_KS_PASS WF_KEY_PASS
	SIGN=(--ks "$KEYSTORE" --ks-key-alias "$(get keyAlias)" --ks-pass env:WF_KS_PASS --key-pass env:WF_KEY_PASS)
else
	KEYSTORE="${KEYSTORE:-$HOME/.android/debug.keystore}"
	SIGN=(--ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android)
fi

"$ROOT/tools/fetch_deps.sh"

"$CMAKE" -S "$ROOT/source" -B "$OUT/cmake" -G Ninja \
	-DCMAKE_MAKE_PROGRAM="$NINJA" \
	-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
	-DANDROID_ABI=arm64-v8a \
	-DANDROID_PLATFORM=android-32 \
	-DANDROID_STL=c++_shared \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
	-DPKG_CONFIG_EXECUTABLE=/usr/bin/false \
	-DWF_DEPS_DIR="$WF_DEPS"

nice -n 10 "$CMAKE" --build "$OUT/cmake" -j4

# APK : les bibliothèques natives et la petite partie Java du clavier
# (version de développement : les données sont poussées par tools/deploy.sh)
rm -rf "$OUT/apk" "$APK"
LIBS="$OUT/apk/lib/arm64-v8a"
mkdir -p "$LIBS"

for name in libwarfork.so lib{ref_gl,game,cgame,ui,ftlib,cin,snd_openal,angelwrap}_aarch64.so; do
	so=$(find "$OUT/cmake" -type f -name "$name" | head -n 1)
	[ -n "$so" ] || { echo "Bibliothèque manquante : $name" >&2; exit 1; }
	cp "$so" "$LIBS/"
done
cp "$WF_DEPS/openxr/lib/arm64-v8a/libopenxr_loader.so" "$LIBS/"
cp "$TC/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" "$LIBS/"
# les versions non strippées restent dans $OUT/cmake (addr2line, ndk-stack)
for so in "$LIBS"/*.so; do
	"$TC/bin/llvm-strip" --strip-unneeded "$so"
done

# icône (android/res), nom, version ; déboguable seulement hors sortie
"$BT/aapt2" compile --dir "$ROOT/android/res" -o "$OUT/apk/res.zip"
DEBUGMODE="--debug-mode"
if [ "$RELEASE" = 1 ]; then DEBUGMODE=""; fi
"$BT/aapt2" link -o "$OUT/apk/base.apk" --manifest "$ROOT/android/AndroidManifest.xml" \
	-I "$SDK/platforms/android-34/android.jar" --min-sdk-version 32 --target-sdk-version 32 \
	--version-code "$VERSION_CODE" --version-name "$VERSION" $DEBUGMODE -R "$OUT/apk/res.zip"

export JAVA_HOME="${JAVA_HOME:-/opt/homebrew/opt/openjdk@21}"
mkdir -p "$OUT/apk/classes" "$OUT/apk/dex"
# -parameters : sans les noms de paramètres, d8 34.0.0 plante sur les classes anonymes du JDK 21
"$JAVA_HOME/bin/javac" -source 11 -target 11 -parameters -Xlint:-options -classpath "$SDK/platforms/android-34/android.jar" \
	-d "$OUT/apk/classes" "$ROOT"/android/java/io/port0r/warforkvr/*.java
find "$OUT/apk/classes" -name '*.class' -print0 | PATH="$JAVA_HOME/bin:$PATH" xargs -0 "$BT/d8" --min-api 32 \
	--lib "$SDK/platforms/android-34/android.jar" --output "$OUT/apk/dex"
cp "$OUT/apk/dex/classes.dex" "$OUT/apk/classes.dex"

(cd "$OUT/apk" && zip -qr base.apk lib classes.dex)

# Tout-en-un : les pk3 du jeu entrent dans l'APK SANS compression (le moteur les lit à leur place, voir
# source/android/android_vfs.c). Seuls les fichiers du jeu y vont : ce que le moteur écrit à l'exécution
# (config.cfg, listip.cfg...) n'en fait pas partie.
DATA="$OUT/data/basewf"
[ -d "$DATA" ] || { echo "Données absentes : lancer tools/pack_data.sh" >&2; exit 1; }
# nos pages VR (pak construit à partir des pages d'origine) : toujours dans l'APK
python3 "$ROOT/tools/make_vr_pak.py" "$DATA"
STAGE="$OUT/apk/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/basewf"
cp -c "$DATA/zz_warforkvr_21pure.pk3" "$STAGE/basewf/"
if [ "$ALLINONE" = 1 ]; then
	for f in "$DATA"/*.pk3 "$DATA"/default*.cfg "$DATA"/autoexec_postinit.cfg "$DATA"/blocklist.cfg; do
		if [ -f "$f" ]; then cp -c "$f" "$STAGE/basewf/"; fi
	done
	cp -cR "$DATA/configs" "$DATA/profiles" "$STAGE/basewf/"
fi
(cd "$STAGE" && zip -0 -qr ../base.apk basewf)

"$BT/zipalign" -p -f 4 "$OUT/apk/base.apk" "$OUT/apk/aligned.apk"
"$BT/apksigner" sign "${SIGN[@]}" --out "$APK" "$OUT/apk/aligned.apk"
"$BT/apksigner" verify "$APK"

KIND=""
if [ "$ALLINONE" = 1 ]; then KIND=", tout-en-un"; fi
echo "APK : $APK (version $VERSION, versionCode $VERSION_CODE$KIND)"

if [ "$RELEASE" = 1 ]; then
	NAME="Port0r-WarforkVR-v$VERSION-quest3.apk"
	mkdir -p "$OUT/release"
	rm -f "$OUT/release/$NAME" "$OUT/release/SHA256SUMS.txt"
	cp "$APK" "$OUT/release/$NAME"
	FILES="$NAME"
	for doc in THIRD-PARTY-NOTICES.txt INSTALL.md; do
		if [ -f "$ROOT/$doc" ]; then
			cp "$ROOT/$doc" "$OUT/release/$doc"
			FILES="$FILES $doc"
		else
			echo "Attention : $doc absent du dépôt" >&2
		fi
	done
	(cd "$OUT/release" && shasum -a 256 $FILES >SHA256SUMS.txt)
	echo "Sortie : $OUT/release/$NAME"
	cat "$OUT/release/SHA256SUMS.txt"
fi
