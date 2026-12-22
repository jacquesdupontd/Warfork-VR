# Warfork VR : notes de développement

[Warfork](https://github.com/TeamForbiddenLLC/warfork-qfusion) 2.16.0 (FPS d'arène, moteur qfusion, GPLv2) en VR
autonome sur Meta Quest 3 : OpenXR, OpenGL ES 3.2, stéréo, arme dans la main droite, HUD flottant, menus à la
manette. Le README d'origine est dans `../README.upstream.md`.

**État** : testé sur Mac face au casque simulé Port0r HeadlessXR (menu principal, partie contre des bots,
commandes, page de réglage). Lancé sur un Quest 3 : menu et partie à 90 images/s (œil en 1680×1760, partie avec 5
bots sans image en retard), son initialisé. Depuis la page « Controls », 120 Hz et un œil à 2016×2112 par défaut sur
Quest 3 et 3S (90 Hz et 1680×1760 sur Quest 2, jamais essayé).

## Installer sur le Quest

```sh
tools/fetch_deps.sh                            # une fois : loader OpenXR, en-têtes Tracy
tools/pack_data.sh                             # une fois : données du jeu (~815 Mo)
tools/build_apk.sh
tools/deploy.sh                                # menu principal
tools/deploy.sh "+set g_numbots 3 +map wfdm1"  # directement en partie
```

## Jouer contre des bots

**Solo** (menu principal) → mode (Deathmatch, Duel, Team DM, Clan Arena), carte, 1 à 7 bots, niveau **→ Play** :
on rejoint la partie et le match démarre seul. La page ne propose que les cartes qui ont un fichier de navigation
pour les bots.

Pour ouvrir un serveur à d'autres joueurs : **Play → Host game →** stick droit pour descendre **→** choisir une
carte **→ Start game** (places et bots se choisissent dans des listes). En partie, **bouton menu → Ready!** lance le match.

## Clavier

Un clic sur un champ de texte (pseudo, nom du serveur…) ou sur l'icône de console, en bas à gauche du menu,
ouvre le clavier système du Quest. **Entrée** valide et le ferme ; un nouveau clic sur le champ le rouvre.

## Commandes

Tout se change dans **Controls** (barre du haut du menu principal, ou **bouton menu → VR controls** en partie) :
chaque bouton a sa liste, face à une image de la manette (Quest 2 avec son anneau, Quest 3 et 3S ; choisie d'après
le casque, modifiable). Les changements s'appliquent tout de suite et sont gardés ; **Reset controls** remet les
boutons et la rotation aux valeurs d'origine.

| Manette | En jeu (réglable) | Dans les menus (fixe) |
| --- | --- | --- |
| Stick gauche | se déplacer vers le regard (ou vers la main gauche) | |
| Stick droit | gauche/droite : rotation continue (plus le stick est poussé, plus vite) | haut/bas : défiler |
| Grip gauche tenu + stick droit | quart de tour | |
| Clic stick gauche | demi-tour | recentrer |
| Clic stick droit, stick droit haut/bas | rien | |
| Main droite | viser : le tir part là où elle pointe | pointer |
| Gâchette droite | tirer | cliquer |
| Gâchette gauche | dash, walljump (spécial) | |
| A, ou grip droit | sauter | |
| B | s'accroupir | retour |
| X | scores | |
| Y | arme suivante | retour |
| Menu | menu du jeu | retour |

Actions proposées pour chaque bouton : tirer, sauter, s'accroupir, dash/walljump, quart de tour (tenu), demi-tour,
arme suivante / précédente / dernière, chacune des huit armes, scores, prêt, vote oui / non, recentrer, rien. La page
règle aussi la direction du déplacement, la rotation (continue ou par crans, angle, vitesse), l'inversion des
sticks, les vibrations, la fréquence, la définition et l'anticrénelage.

En jeu, on se recentre en maintenant le bouton Meta.

Warfork ne connaît qu'une direction à la fois, celle de la souris sur PC. Hors tir, le jeu reçoit celle du
déplacement ; gâchette tenue, celle de l'arme. Conséquence : en tirant ailleurs que là où l'on va, on ne
peut pas courber un saut en l'air. En l'air, le moteur ne courbe la trajectoire qu'avec un stick purement
avant : le stick à moins de `vr_aircone` degrés de l'avant (ou de l'arrière) compte comme tel, sinon un pouce
un peu en biais figeait la direction.

## Réglages

Dans la console, ou en arguments de `tools/deploy.sh` (`+set nom valeur`).

| cvar | défaut | effet |
| --- | --- | --- |
| `vr_btn_rtrigger`, `vr_btn_ltrigger`, `vr_btn_rgrip`, `vr_btn_lgrip`, `vr_btn_a`, `vr_btn_b`, `vr_btn_x`, `vr_btn_y`, `vr_btn_lstick`, `vr_btn_rstick`, `vr_btn_stickup`, `vr_btn_stickdown` | voir plus haut | commande de chaque bouton (`+attack`, `weapnext`, `use Gunblade`…), `none` = rien. Appliquées à chaque démarrage par-dessus `config.cfg` |
| `vr_snapturn` | 90 | cran de rotation (bouton « quart de tour », `+vr_quarterturn`), en degrés ; 0 = aucun |
| `vr_turnmode` | 0 | stick droit : 0 = rotation continue (crans en tenant le bouton), 1 = crans (continue en tenant le bouton) |
| `vr_turnspeed` | 200 | rotation continue, en degrés par seconde |
| `vr_swapsticks` | 0 | 1 = déplacement au stick droit, rotation au gauche |
| `vr_movedir` | 0 | déplacement orienté par la tête (0) ou par la main gauche (1) |
| `vr_aircone` | 45 | en l'air, le stick à moins de ce nombre de degrés de l'avant ou du côté compte comme cet axe (0 = jamais) |
| `vr_movesnap` | 12 | au sol, même recalage, quand la main suit à peu près le regard |
| `vr_padimage` | auto | image de manette de la page : auto (selon `vr_headset`), quest2, quest3 |
| `vr_uiscale` | 1.5 | taille des menus (1 à 1.8, au redémarrage) |
| `vr_hudwidth`, `vr_huddist` | 2.4, 2.0 | taille et distance du panneau HUD, en mètres |
| `vr_crosshair` | 0.4 | diamètre du viseur en degrés, 0 = sans |
| `vr_gunscale` | 0.5 | taille de l'arme (`vr_gunx`, `vr_guny`, `vr_gunz` : position) |
| `vr_resscale`, `vr_msaa`, `vr_refresh` | 1.2, 4, 120 (Quest 2 : 1.0, 4, 90) | définition, anticrénelage, fréquence ; posés une fois au premier démarrage d'après le casque (`vr_cfgversion`), appliqués à chaud |
| `vr_trace` | 0 | 1 : journal des déplacements (`vrtrace`) et, toutes les 10 s, de la cadence (`vrstat` : images tenues, manquées, temps de travail) ; à lire avec `+set logconsole vrlog` (fichier `vrlog.log` à côté de `config.cfg`) |
| `vr_worldscale` | 32 | unités du jeu par mètre |
| `vr_autojoin`, `vr_haptics` | 1, 1 | rejoindre la partie d'office, vibrations |
| `vr_debug` | 0 | 1 : position, cap, commandes et boutons dans le journal ; 2 : en plus une ligne par image |

## Tester sur Mac, sans casque

Le même client VR tourne face à [Port0r HeadlessXR](../tools/headlessxr/README.md) (OpenGL ES par ANGLE), qui
rejoue la tête et les manettes d'un script et enregistre ce que voit chaque œil.

```sh
tools/build_host.sh
tools/run_host.sh tools/tests/actions.json /tmp/wf +set vr_debug 1 +set g_numbots 0 +map wfdm1
tools/run_host.sh tools/tests/menu.json /tmp/wf-menu +set ui_tutorial_taken 2
```

| script | vérifie |
| --- | --- |
| `boot.json` | chargement d'une carte, stéréo, HUD |
| `buttons.json` | grip droit = saut, rotation continue, quart de tour (grip gauche + stick), demi-tour (clic gauche) ; lignes `vrdebug bouton` et cap par image |
| `swap.json` | avec `+set vr_swapsticks 1 +set vr_turnmode 1` : stick gauche tourne par crans, continue en tenant le grip gauche, stick droit avance |
| `air.json` | saut stick en biais, la tête tourne de 40° : la trajectoire suit (avec `+exec teleport.cfg +set vr_trace 1`) |
| `controls-page.json` | page Controls : listes, choix d'une action, définition à chaud, Reset (avec `+menu_open vrcontrols`) |
| `controls.json` | quart de tour, demi-tour, marche, tir, gâchette gauche |
| `turn.json` | rotation continue, quart de tour au grip gauche, clics de stick, Y, aucun changement d'arme par le stick ou le grip |
| `actions.json` | marche suivant la tête, saut, menu du jeu (bouton menu), clic « Return to game » |
| `menu.json` | menu principal → Play → Host game → carte → Start game, à la manette |
| `solo.json` | menu principal → Solo → 5 bots → Play (avec `+set ui_tutorial_taken 2`) |
| `motion.json` | diagonale arme à plat puis vers le sol, dash sans stick, mort (avec `+set vr_debug 2 +set vr_btn_x kill`) |

Les anciens scripts (`boot`, `controls`, `turn`, `actions`, `motion`, `solo`) comptent leurs images pour 90 Hz et un œil de
1680×1760 : leur ajouter `+set vr_cfgversion 1`, sinon le casque simulé (qui se déclare Quest 3) passe en 120 Hz,
2016×2112 et le chargement demande plus d'images. Les images de manette viennent de `tools/render_controllers.py`
(modèles MIT de `@webxr-input-profiles/assets`, licence dans `android/ui/porkui/gfx/vr/`).

La cadence de HeadlessXR en temps réel ne dit rien du jeu (macOS regroupe les attentes d'un processus
d'arrière-plan) : ajouter `"pacing": "free"` au script pour mesurer le temps CPU par image.

## Limites connues

- En ligne : sans Steam au casque, choisir un serveur dont la colonne « Steam » affiche « no » ; les autres
  refusent la connexion (on se connecte par l'adresse IP, `cl_prefer_steam_p2p 0`).
- `tools/deploy.sh` lance l'application sur le casque : ne pas l'utiliser pendant que quelqu'un s'en sert.
- En menu, le jeu se recentre tout seul si la tête est à plus de 40 cm de son point de départ (casque enfilé
  après le lancement).
