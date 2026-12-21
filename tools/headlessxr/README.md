# Port0r HeadlessXR avec OpenGL ES (test de Warfork VR sur le Mac, sans casque)

`port0r-headlessxr-gles.patch` s'applique sur `casque-virtuel-public` (commit e0edc7c, MIT). Il ajoute
`XR_KHR_opengl_es_enable` (ES 3.0 à 3.2) et `XR_MNDX_egl_enable`. Il corrige aussi un bug présent dans
l'original public : `c.size() > 13` au lieu de `>= 13` dans `ReadSource`, qui laissait les clics A, B, X et Y
toujours relâchés (`input/a/click` fait exactement 13 caractères). Copie déjà patchée :
`/Volumes/SSD-Agents/agents.noindex/warfork-vr/headlessxr`.

## Construire

```sh
B=/Volumes/SSD-Agents/builds.noindex/warfork-vr
SRC=/Volumes/SSD-Agents/agents.noindex/warfork-vr/headlessxr
# depuis zéro : git clone /Volumes/SSD-Agents/agents.noindex/casque-virtuel-public $SRC && git -C $SRC apply <ce dossier>/port0r-headlessxr-gles.patch

# loader OpenXR macOS
cmake -S /Volumes/SSD-Agents/agents.noindex/OpenXR-SDK -B $B/openxr-loader-mac -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DDYNAMIC_LOADER=ON -DBUILD_TESTS=OFF -DBUILD_API_LAYERS=OFF
nice -n 10 cmake --build $B/openxr-loader-mac -j4 --target openxr_loader

# runtime et tests
cmake -S $SRC -B $B/headlessxr -G Ninja -DCV_GLES_INCLUDE_DIR=$B/deps/gles-include -DCV_ANGLE_DIR=$B/deps/angle \
  -DCV_OPENXR_LOADER=$B/openxr-loader-mac/src/loader/libopenxr_loader.dylib
nice -n 10 cmake --build $B/headlessxr -j4
ctest --test-dir $B/headlessxr --output-on-failure
```

- `deps/gles-include` : `EGL/`, `GLES2/`, `GLES3/`, `KHR/` copiés du sysroot du NDK 27.2.
- `deps/angle` : `libEGL.dylib` et `libGLESv2.dylib` copiés de Visual Studio Code
  (`Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries/`). Ceux de
  `chrome-headless-shell` (Playwright) sont des coquilles de 34 Ko sans aucun export : inutilisables.
- Manifeste pour le loader : `$B/openxr-loader-mac/port0r_headlessxr.json` (chemin absolu vers le runtime ; le
  refaire à la main si `openxr-loader-mac` est effacé, ou utiliser `$B/headlessxr/port0r_headlessxr.json`).

## Lancer une application

```sh
B=/Volumes/SSD-Agents/builds.noindex/warfork-vr
XR_RUNTIME_JSON=$B/openxr-loader-mac/port0r_headlessxr.json \
CV_SCRIPT=/chemin/script.json CV_OUT=/chemin/sortie \
DYLD_LIBRARY_PATH=$B/openxr-loader-mac/src/loader:$B/deps/angle \
/chemin/application
```

`script.json` minimal (clés complètes : `docs/SCRIPTING.md` de la copie) :

```json
{ "max_frames": 600, "unorm_is_linear": false,
  "capture": { "every": 100, "layers": true },
  "keyframes": [ { "frame": 0, "head": { "yaw": 0 } },
                 { "frame": 300, "head": { "yaw": 30 }, "right": { "trigger": 1, "thumbstick": [0, 1] } } ] }
```

Sorties : `fNNNNNN_left.png` / `_right.png`, `journal.jsonl`, `summary.json`.

## Côté application

- Créer le contexte EGL ANGLE (`eglGetPlatformDisplayEXT`, plateforme ANGLE `0x3202`, type Metal `0x3489`),
  activer `XR_KHR_opengl_es_enable` et `XR_MNDX_egl_enable`, appeler
  `xrGetOpenGLESGraphicsRequirementsKHR`, puis chaîner `XrGraphicsBindingEGLMNDX`.
- Warfork VR chaîne aujourd'hui `XrGraphicsBindingOpenGLESAndroidKHR` et active
  `XR_KHR_android_create_instance` : il lui faut une branche macOS.
- ANGLE Metal n'annonce pas `GL_EXT_sRGB_write_control` : on ne peut pas couper l'encodage sRGB à l'écriture.
  Un moteur qui écrit déjà en gamma (Warfork) doit choisir `GL_RGBA8` ici, avec `"unorm_is_linear": false`.

## Limites

- Pas de swapchain multi-échantillonnée ni de cube array ; formats : `GL_SRGB8_ALPHA8`, `GL_RGBA8`,
  `GL_RGB10_A2`, profondeur 16/24/32F, 24S8, 32FS8. Pas de flottant couleur, donc pas de vecteurs de mouvement
  (`XR_FB_space_warp`). Moniteur de flash (`CV_FLASH`) : Vulkan seulement.
- La relecture se fait dans le contexte de l'application : il ne doit pas être courant sur un autre thread
  pendant `xrEndFrame`, `xrCreateSwapchain` et les destructions. Une erreur GL que l'application n'avait pas lue
  est consommée et notée (`gles_app_error` dans le journal).
- Pas testés : couleur en tableau (multiview), cube, mips, affichage EGL sans contexte surfaceless, rendu sur
  un thread séparé, Linux.
- Le runtime simule le casque : aucune mesure de performance Quest, et ANGLE sur Metal n'est pas le pilote Adreno.
