# Warfork VR

[Warfork](https://github.com/TeamForbiddenLLC/warfork-qfusion) 2.16.0 (FPS d'arène, moteur qfusion, GPLv2) en VR
autonome sur Meta Quest 3 : OpenXR, OpenGL ES 3.2, stéréo, arme dans la main droite, HUD flottant, menus à la
manette. Le README d'origine est dans `README.upstream.md`.

**État** : testé sur Mac face au casque simulé Port0r HeadlessXR (menu principal, partie contre des bots,
commandes). Lancé sur un Quest 3 : menu et partie à 90 images/s (œil en 1680×1760, partie avec 5 bots sans image en
retard), son initialisé.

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
carte **→ Start game** (places et bots se choisissent dans des listes). En partie, **Y → Ready!** lance le match.

## Clavier

Un clic sur un champ de texte (pseudo, nom du serveur…) ou sur l'icône de console, en bas à gauche du menu,
ouvre le clavier système du Quest. **Entrée** valide et le ferme ; un nouveau clic sur le champ le rouvre.

## Commandes

| Manette | En jeu | Dans les menus |
| --- | --- | --- |
| Stick gauche | se déplacer (suit la tête) | |
| Stick droit | gauche/droite : rotation par crans de 45° ; haut/bas : changer d'arme | haut/bas : défiler |
| Grip droit tenu + stick droit | rotation fluide (plus le stick est poussé, plus vite) | |
| Clic stick droit | demi-tour | |
| Clic stick gauche | recentrer | recentrer |
| Main droite | viser | pointer |
| Gâchette droite | tirer | cliquer |
| Gâchette gauche | dash, walljump (spécial) | |
| A, ou grip gauche | sauter | |
| B | s'accroupir | retour |
| X | scores | |
| Grip droit, tape brève | arme précédente | |
| Y ou menu | menu du jeu | retour |

## Réglages

Dans la console, ou en arguments de `tools/deploy.sh` (`+set nom valeur`).

| cvar | défaut | effet |
| --- | --- | --- |
| `vr_snapturn` | 45 | cran de rotation en degrés ; 0 = rotation continue (`vr_turnspeed`, 200) |
| `vr_movedir` | 0 | déplacement orienté par la tête (0) ou par la main gauche (1) |
| `vr_uiscale` | 1.5 | taille des menus (1 à 1.8, au redémarrage) |
| `vr_hudwidth`, `vr_huddist` | 2.4, 2.0 | taille et distance du panneau HUD, en mètres |
| `vr_crosshair` | 0.4 | diamètre du viseur en degrés, 0 = sans |
| `vr_gunscale` | 0.5 | taille de l'arme (`vr_gunx`, `vr_guny`, `vr_gunz` : position) |
| `vr_resscale`, `vr_msaa`, `vr_refresh` | 1.0, 4, 90 | résolution, anticrénelage, fréquence |
| `vr_worldscale` | 32 | unités du jeu par mètre |
| `vr_autojoin`, `vr_haptics` | 1, 1 | rejoindre la partie d'office, vibrations |
| `vr_debug` | 0 | 1 : position, cap, commandes et boutons dans le journal ; 2 : en plus une ligne par image |

## Tester sur Mac, sans casque

Le même client VR tourne face à [Port0r HeadlessXR](tools/headlessxr/README.md) (OpenGL ES par ANGLE), qui
rejoue la tête et les manettes d'un script et enregistre ce que voit chaque œil.

```sh
tools/build_host.sh
tools/run_host.sh tools/tests/actions.json /tmp/wf +set vr_debug 1 +set g_numbots 0 +map wfdm1
tools/run_host.sh tools/tests/menu.json /tmp/wf-menu +set ui_tutorial_taken 2
```

| script | vérifie |
| --- | --- |
| `boot.json` | chargement d'une carte, stéréo, HUD |
| `controls.json` | rotation par crans, demi-tour, marche, tir, gâchette gauche |
| `actions.json` | marche suivant la tête, saut, menu du jeu (Y), clic « Return to game » |
| `menu.json` | menu principal → Play → Host game → carte → Start game, à la manette |
| `solo.json` | menu principal → Solo → 5 bots → Play (avec `+set ui_tutorial_taken 2`) |
| `motion.json` | diagonale arme à plat puis vers le sol, dash sans stick, mort (avec `+set vr_debug 2 +bind X_BUTTON kill`) |

La cadence de HeadlessXR en temps réel ne dit rien du jeu (macOS regroupe les attentes d'un processus
d'arrière-plan) : ajouter `"pacing": "free"` au script pour mesurer le temps CPU par image.

## Limites connues

- En ligne : sans Steam au casque, choisir un serveur dont la colonne « Steam » affiche « no » ; les autres
  refusent la connexion (on se connecte par l'adresse IP, `cl_prefer_steam_p2p 0`).
- `tools/deploy.sh` lance l'application sur le casque : ne pas l'utiliser pendant que quelqu'un s'en sert.
- En menu, le jeu se recentre tout seul si la tête est à plus de 40 cm de son point de départ (casque enfilé
  après le lancement).
