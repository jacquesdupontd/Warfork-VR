#!/bin/bash
# Compile Warfork VR (arm64) et fabrique l'APK signé, hors de l'arbre des sources.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK="${ANDROID_SDK:-/Users/alloxrinfo/android-sdk}"
NDK="$SDK/ndk/27.2.12479018"
BT="$SDK/build-tools/34.0.0"
TC="$NDK/toolchains/llvm/prebuilt/darwin-x86_64"
OUT="${WF_OUT:-/Volumes/SSD-Agents/builds.noindex/warfork-vr}"
export WF_DEPS="${WF_DEPS:-$OUT/deps}"
CMAKE="${CMAKE:-/opt/homebrew/bin/cmake}"
NINJA="${NINJA:-/opt/homebrew/bin/ninja}"
KEYSTORE="${KEYSTORE:-$HOME/.android/debug.keystore}"
APK="$OUT/warforkvr.apk"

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
# (les données sont poussées par tools/deploy.sh)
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

"$BT/aapt2" link -o "$OUT/apk/base.apk" --manifest "$ROOT/android/AndroidManifest.xml" \
	-I "$SDK/platforms/android-34/android.jar" --min-sdk-version 32 --target-sdk-version 32

export JAVA_HOME="${JAVA_HOME:-/opt/homebrew/opt/openjdk@21}"
mkdir -p "$OUT/apk/classes" "$OUT/apk/dex"
# -parameters : sans les noms de paramètres, d8 34.0.0 plante sur les classes anonymes du JDK 21
"$JAVA_HOME/bin/javac" -source 11 -target 11 -parameters -Xlint:-options -classpath "$SDK/platforms/android-34/android.jar" \
	-d "$OUT/apk/classes" "$ROOT"/android/java/io/port0r/warforkvr/*.java
find "$OUT/apk/classes" -name '*.class' -print0 | PATH="$JAVA_HOME/bin:$PATH" xargs -0 "$BT/d8" --min-api 32 \
	--lib "$SDK/platforms/android-34/android.jar" --output "$OUT/apk/dex"
cp "$OUT/apk/dex/classes.dex" "$OUT/apk/classes.dex"

(cd "$OUT/apk" && zip -qr base.apk lib classes.dex)
"$BT/zipalign" -p -f 4 "$OUT/apk/base.apk" "$OUT/apk/aligned.apk"
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android \
	--out "$APK" "$OUT/apk/aligned.apk"

echo "APK : $APK"
