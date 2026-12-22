#!/usr/bin/env python3
"""Fabrique zz_warforkvr_21pure.pk3 : les pages d'interface propres à Warfork VR.

usage : tools/make_vr_pak.py <dossier basewf des données>

Les pages retouchées partent de celles du jeu, par remplacements exacts (chacun doit
s'appliquer une fois, sinon le script s'arrête) ; les pages nouvelles viennent de
android/ui. La liste des cartes de la page Solo ne garde que celles qui ont un fichier
de navigation : sans lui le jeu ne crée aucun bot. Le nom finit par « 21pure » et trie
après les paquets du jeu : ses fichiers passent devant les leurs. Le paquet n'est
réécrit que si son contenu change.
"""
import io
import re
import struct
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAME = 'zz_warforkvr_21pure.pk3'


def select(cvar, values):
    options = ''.join(f'\n\t\t\t\t\t<option value="{v}">{v}</option>' for v in values)
    return f'<select cvar="{cvar}">{options}\n\t\t\t\t</select>'


INPUTS = "array<Element @>inputs = cast<Element @>(optForm).getElementsByTagName( 'input' );"

# page « VR controls » : commandes proposées pour chaque bouton (valeur du bind, libellé)
ACTIONS = [
    ('+attack', 'Fire'), ('+moveup', 'Jump'), ('+movedown', 'Crouch / slide'), ('+special', 'Dash / walljump'),
    ('+vr_quarterturn', 'Notch turn (hold)'), ('vr_turnaround', 'Turn around'), ('weapnext', 'Next weapon'),
    ('weapprev', 'Previous weapon'), ('weaplast', 'Last weapon'), ('use Gunblade', 'Gunblade'),
    ('use Machinegun', 'Machinegun'), ('use Riotgun', 'Riotgun'), ('use Grenade Launcher', 'Grenade launcher'),
    ('use Rocket Launcher', 'Rocket launcher'), ('use Plasmagun', 'Plasmagun'), ('use Lasergun', 'Lasergun'),
    ('use Electrobolt', 'Electrobolt'), ('+scores', 'Scoreboard'), ('ready', 'Ready up'), ('vote yes', 'Vote yes'),
    ('vote no', 'Vote no'), ('vr_recenter', 'Recenter view'), ('none', 'Nothing'),
]
# listes placées au bout des traits de l'image (tools/render_controllers.py) : cvar, libellé, x, y (dp)
BUTTONS = [
    ('vr_btn_lstick', 'Left stick click', 0, 21), ('vr_btn_y', 'Y button', 0, 77), (None, 'Menu button', 0, 129),
    ('vr_btn_x', 'X button', 0, 181), ('vr_btn_ltrigger', 'Left trigger', 0, 273), ('vr_btn_lgrip', 'Left grip', 0, 339),
    ('vr_btn_b', 'B button', 834, 1), ('vr_btn_stickup', 'Turn stick up', 834, 45),
    ('vr_btn_rstick', 'Right stick click', 834, 89), ('vr_btn_stickdown', 'Turn stick down', 834, 133),
    ('vr_btn_a', 'A button', 834, 179), ('vr_btn_rtrigger', 'Right trigger', 834, 273),
    ('vr_btn_rgrip', 'Right grip', 834, 339),
]
SETTINGS = [
    ('vr_movedir', 'Move toward', [('0', 'Where you look'), ('1', 'Left hand')]),
    ('vr_turnmode', 'Right stick turns', [('0', 'Smoothly'), ('1', 'In notches')]),
    ('vr_snapturn', 'Notch angle', [('30', '30 degrees'), ('45', '45 degrees'), ('60', '60 degrees'),
                                    ('90', '90 degrees'), ('0', 'No notches')]),
    ('vr_turnspeed', 'Smooth turn speed', [('100', 'Slow'), ('150', 'Medium'), ('200', 'Fast'), ('250', 'Faster'),
                                           ('300', 'Fastest')]),
    ('vr_swapsticks', 'Sticks', [('0', 'Move left, turn right'), ('1', 'Move right, turn left')]),
    ('vr_haptics', 'Vibration', [('1', 'On'), ('0', 'Off')]),
    ('vr_refresh', 'Refresh rate', [('72', '72 Hz'), ('90', '90 Hz'), ('120', '120 Hz')]),
    ('vr_resscale', 'Resolution', [('1.0', 'Standard'), ('1.2', 'Sharp'), ('1.35', 'Sharpest')]),
    ('vr_msaa', 'Anti-aliasing', [('4', '4x'), ('1', 'Off')]),
    ('vr_padimage', 'Controller picture', [('auto', 'Auto'), ('quest2', 'Quest 2'), ('quest3', 'Quest 3 / 3S')]),
    ('vr_aircone', 'Air steering', [('45', 'Forgiving'), ('25', 'Normal'), ('0', 'Off')]),
]
PICTURES = ['ui/porkui/gfx/vr/pad_quest2.png', 'ui/porkui/gfx/vr/pad_quest3.png']


def field(cvar, label, x, y, options, cls=''):
    head = f'\t\t\t\t<div class="vr-field {cls}" style="left: {x}dp; top: {y}dp;"><span class="vr-label">{label}</span>'
    if cvar is None:
        return head + '<span class="vr-fixed">Opens this menu</span></div>'
    change = ' onchange="$onPadImage"' if cvar == 'vr_padimage' else ''
    opts = ''.join(f'<option value="{v}">{t}</option>' for v, t in options)
    return head + f'<select cvar="{cvar}" realtime="1"{change}>{opts}</select></div>'


def controls_fields():
    out = [field(cvar, label, x, y, ACTIONS) for cvar, label, x, y in BUTTONS]
    # réglages sous l'image, six par ligne ; leurs listes sont plus courtes pour rester à l'écran
    out += [field(cvar, label, 171 * (i % 6), 446 + 50 * (i // 6), options, 'vr-low')
            for i, (cvar, label, options) in enumerate(SETTINGS)]
    return '\n'.join(out)


PATCHES = {
    'ui/porkui/template.rml': [
        # « Solo » et « Controls » dans la barre du haut, à côté de « Play »
        ('onclick="$openTutorialDialog">Play</a>',
         'onclick="$openTutorialDialog">Play</a>\n\t\t<a href="solo.rml" id="link_solo">Solo</a>'
         '\n\t\t<a href="vrcontrols.rml" id="link_vrcontrols">Controls</a>'),
    ],
    'ui/porkui/game.rml': [
        # et dans le menu en jeu
        ('<a id="link-players" href="blocklist.rml" class="styled-button">Players</a>',
         '<a id="link-vrcontrols" href="vrcontrols.rml" class="styled-button">VR controls</a>\n\t\t\t'
         '<a id="link-players" href="blocklist.rml" class="styled-button">Players</a>'),
        ("showMenuButton( 'btn-return' );", "showMenuButton( 'link-vrcontrols' );\n\t\t\tshowMenuButton( 'btn-return' );"),
    ],
    'ui/porkui/game_local.rml': [
        # des listes à la manette au lieu de champs à taper
        ('<input cvar="sv_maxclients" class="short text" type="text" />', select('sv_maxclients', range(2, 17))),
        ('<input cvar="g_numbots" class="short text" type="text" />', select('g_numbots', range(0, 16))),
        # et leurs valeurs remises après la config du mode, comme celles des champs
        (INPUTS, INPUTS
         + "\n\t\t\tarray<Element @>selects = cast<Element @>(optForm).getElementsByTagName( 'select' );"
         + "\n\t\t\tfor( uint i = 0; i < selects.length(); i++ ) {\n\t\t\t\tinputs.insertLast( selects[i] );\n\t\t\t}"),
    ],
}


def paks(data):
    """Les paquets du jeu, le plus prioritaire d'abord."""
    return sorted((p for p in data.glob('*.pk3') if p.name != NAME), key=lambda p: p.name.lower(), reverse=True)


def read(data, path):
    for pak in paks(data):
        with zipfile.ZipFile(pak) as z:
            if path in z.namelist():
                return z.read(path).decode('utf-8')
    sys.exit(f'{path} : absent des paquets de {data}')


def shaders(data):
    """Tous les fichiers glsl/ des paquets du jeu, le plus prioritaire d'abord."""
    found = {}
    for pak in paks(data):
        with zipfile.ZipFile(pak) as z:
            for n in z.namelist():
                if n.startswith('glsl/') and not n.endswith('/') and n not in found:
                    found[n] = z.read(n)
    if not found:
        sys.exit(f'glsl/ : absent des paquets de {data}')
    return found


def map_title(bsp):
    """Le nom affiché de la carte : la clé « message » de son entité worldspawn."""
    offset, length = struct.unpack_from('<ii', bsp, 8)
    world = bsp[offset:offset + length].split(b'}', 1)[0].decode('utf-8', 'replace')
    m = re.search(r'"message"\s+"([^"]*)"', world)
    return re.sub(r'\^[0-9]', '', m.group(1)).strip() if m else ''


def bot_maps(data):
    """Cartes avec un fichier de navigation, les seules où le jeu crée des bots."""
    navs, maps = set(), {}
    for pak in paks(data):
        with zipfile.ZipFile(pak) as z:
            for n in z.namelist():
                if m := re.fullmatch(r'navigation/(\w+)\.nav', n):
                    navs.add(m.group(1))
                elif (m := re.fullmatch(r'maps/(\w+)\.bsp', n)) and m.group(1) not in maps:
                    maps[m.group(1)] = map_title(z.read(n))
    natural = lambda s: [int(x) if x.isdigit() else x for x in re.split(r'(\d+)', s)]
    return [(n, maps[n]) for n in sorted(navs & maps.keys(), key=natural) if not n.startswith(('wftest', 'wftutorial'))]


def escape(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data = Path(sys.argv[1])
    files = {}

    for path, patches in PATCHES.items():
        text = read(data, path)
        for old, new in patches:
            if text.count(old) != 1:
                sys.exit(f'{path} : {old!r} trouvé {text.count(old)} fois au lieu d\'une')
            text = text.replace(old, new)
        files[path] = text

    maps = bot_maps(data)
    if not maps:
        sys.exit(f'aucune carte avec navigation dans {data}')
    options = '\n'.join(f'\t\t\t\t\t<option value="{n}">{escape(t) + "  (" + n + ")" if t else n}</option>' for n, t in maps)
    solo = (ROOT / 'android/ui/porkui/solo.rml').read_text(encoding='utf-8')
    files['ui/porkui/solo.rml'] = solo.replace('@MAPS@', options)
    controls = (ROOT / 'android/ui/porkui/vrcontrols.rml').read_text(encoding='utf-8')
    files['ui/porkui/vrcontrols.rml'] = controls.replace('@FIELDS@', controls_fields())
    files['ui/porkui/css/vr_controls.rcss'] = (ROOT / 'android/ui/porkui/css/vr_controls.rcss').read_text(encoding='utf-8')
    for picture in PICTURES:
        files[picture] = (ROOT / 'android' / picture).read_bytes()

    # Les shaders GLSL du moteur (GPL) : ceux des données Steam sont plus anciens que ce moteur et
    # ne compilent pas avec lui.
    files.update(shaders(data))

    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        for path in sorted(files):
            info = zipfile.ZipInfo(path, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, files[path])

    out = data / NAME
    if out.exists() and out.read_bytes() == buf.getvalue():
        return
    out.write_bytes(buf.getvalue())
    print(f'{out.name} : {len(files)} fichiers, {len(maps)} cartes avec bots')


if __name__ == '__main__':
    main()
