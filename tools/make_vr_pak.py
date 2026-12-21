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

PATCHES = {
    'ui/porkui/template.rml': [
        # « Solo » dans la barre du haut, à côté de « Play »
        ('onclick="$openTutorialDialog">Play</a>',
         'onclick="$openTutorialDialog">Play</a>\n\t\t<a href="solo.rml" id="link_solo">Solo</a>'),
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
    print(f'{out.name} : {len(files)} pages, {len(maps)} cartes avec bots')


if __name__ == '__main__':
    main()
