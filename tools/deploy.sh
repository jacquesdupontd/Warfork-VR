#!/bin/bash
# Installe l'APK sur le Quest, pousse les données qui ont changé, puis lance le jeu.
# Usage : tools/deploy.sh ["arguments moteur"]   ex. tools/deploy.sh "+set developer 1 +map wfdm1"
# Plusieurs appareils : ANDROID_SERIAL=<série> tools/deploy.sh
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK="${ANDROID_SDK:-/Users/alloxrinfo/android-sdk}"
ADB="${ADB:-$SDK/platform-tools/adb}"
OUT="${WF_OUT:-/Volumes/SSD-Agents/builds.noindex/warfork-vr}"
DATA="$OUT/data/basewf"
CFG="$ROOT/android/basewf"
PKG=io.port0r.warforkvr
ACTIVITY="$PKG/.WarforkActivity"
FILES="/sdcard/Android/data/$PKG/files"

[ -f "$OUT/warforkvr.apk" ] || { echo "APK absent : lancer tools/build_apk.sh" >&2; exit 1; }
[ -d "$DATA" ] || { echo "Données absentes : $DATA" >&2; exit 1; }

# pages d'interface propres à la VR (page Solo, listes à la manette)
python3 "$ROOT/tools/make_vr_pak.py" "$DATA"

"$ADB" install -r "$OUT/warforkvr.apk"

# Un premier lancement fait créer basewf par l'application, qui doit pouvoir y écrire
# (sans données, elle s'arrête aussitôt)
if ! "$ADB" shell "[ -d '$FILES/basewf' ]"; then
	"$ADB" shell am start -n "$ACTIVITY" >/dev/null
	for _ in $(seq 1 20); do
		"$ADB" shell "[ -d '$FILES/basewf' ]" && break
		sleep 1
	done
	"$ADB" shell "[ -d '$FILES/basewf' ]" || { echo "Dossier $FILES/basewf non créé (casque endormi ?) : lancer l'application puis relancer ce script" >&2; exit 1; }
fi
"$ADB" shell am force-stop "$PKG"

# Inventaire distant "chemin|taille|date" : adb push conserve la date de modification
remote=$("$ADB" shell "cd '$FILES/basewf' && find . -type f -exec stat -c '%n|%s|%Y' {} +" | tr -d '\r')

pushed=0
while IFS= read -r -d '' f; do
	rel="${f#"$DATA"/}"
	[ -f "$CFG/$rel" ] && continue # remplacé par la version du dépôt
	line="./$rel|$(/usr/bin/stat -f '%z|%m' "$f")"
	grep -qxF -- "$line" <<<"$remote" && continue
	"$ADB" shell "mkdir -p '$(dirname "$FILES/basewf/$rel")'" </dev/null
	"$ADB" push "$f" "$FILES/basewf/$rel" </dev/null
	pushed=$((pushed + 1))
done < <(find "$DATA" -type f ! -name '.*' -print0)
echo "Données : $pushed fichier(s) recopié(s)"

# Réglages du dépôt, toujours recopiés (après les données, qu'ils remplacent)
for f in "$CFG"/*.cfg; do
	[ -f "$f" ] && "$ADB" push "$f" "$FILES/basewf/"
done

# Arguments de lancement (sans argument : aucun)
if [ $# -gt 0 ]; then
	tmp=$(mktemp)
	printf '%s\n' "$*" > "$tmp"
	"$ADB" push "$tmp" "$FILES/cmdline.txt"
	rm -f "$tmp"
else
	"$ADB" shell "rm -f '$FILES/cmdline.txt'"
fi

"$ADB" shell am start -n "$ACTIVITY"
echo "Journal : $ADB logcat -s Warfork:V OpenXR:V DEBUG:V AndroidRuntime:E"
