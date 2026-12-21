#!/usr/bin/env python3
"""Images des manettes Quest pour la page "VR controls" (android/ui/porkui/gfx/vr/pad_*.png).

Modèles 3D : @webxr-input-profiles/assets (licence MIT, copyright 2019 Amazon), fichiers
left.glb / right.glb des profils meta-quest-touch-plus (Quest 3 et 3S) et oculus-touch-v3 (Quest 2).
usage : render_controllers.py <dossier des .glb> <dossier de sortie>    (numpy + Pillow)

La page est en dp (1,5 px par dp à vr_uiscale 1.5) : l'image fait 624 x 420 dp, les traits partent des
commandes et s'arrêtent au bord, à la hauteur de la liste déroulante correspondante (vrcontrols.rml).
"""
import io, json, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

GLB, OUT = sys.argv[1], sys.argv[2]
PX = 1.5		# px par dp dans le fichier livré
SS = 3			# suréchantillonnage
ACCENT = (255, 150, 40)
LINE = (214, 216, 222)

CT = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def load(path):
	data = open(path, 'rb').read()
	assert data[:4] == b'glTF'
	off, js, blob = 12, None, None
	while off < len(data):
		n, t = struct.unpack_from('<II', data, off)
		chunk = data[off + 8:off + 8 + n]
		off += 8 + n
		if t == 0x4E4F534A:
			js = json.loads(chunk)
		elif t == 0x004E4942:
			blob = chunk
	return js, blob


def accessor(js, blob, i):
	a = js['accessors'][i]
	v = js['bufferViews'][a['bufferView']]
	dt, nc = np.dtype(CT[a['componentType']]), NC[a['type']]
	off = v.get('byteOffset', 0) + a.get('byteOffset', 0)
	stride = v.get('byteStride', dt.itemsize * nc)
	return np.stack([np.frombuffer(blob, dt, nc, off + k * stride) for k in range(a['count'])])


def local(n):
	if 'matrix' in n:
		return np.array(n['matrix']).reshape(4, 4).T
	x, y, z, w = n.get('rotation', [0, 0, 0, 1])
	r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
				  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
				  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
	m = np.eye(4)
	m[:3, :3] = r @ np.diag(n.get('scale', [1, 1, 1]))
	m[:3, 3] = n.get('translation', [0, 0, 0])
	return m


def mesh(profile, hand):
	"""[(nom, sommets mm, triangles, uv, texture)]"""
	js, blob = load('%s/%s.%s.glb' % (GLB, profile, hand))
	out, images = [], {}

	def walk(i, parent):
		n = js['nodes'][i]
		world = parent @ local(n)
		if 'mesh' in n:
			for pr in js['meshes'][n['mesh']]['primitives']:
				v = accessor(js, blob, pr['attributes']['POSITION']).astype(float)
				v = (v @ world[:3, :3].T + world[:3, 3]) * 1000
				idx = accessor(js, blob, pr['indices']).ravel().astype(int).reshape(-1, 3)
				uv = tex = None
				pbr = js['materials'][pr['material']].get('pbrMetallicRoughness', {}) if 'material' in pr else {}
				if 'baseColorTexture' in pbr:
					src = js['textures'][pbr['baseColorTexture']['index']]['source']
					if src not in images:
						view = js['bufferViews'][js['images'][src]['bufferView']]
						start = view.get('byteOffset', 0)
						png = blob[start:start + view['byteLength']]
						images[src] = np.asarray(Image.open(io.BytesIO(png)).convert('RGB')).astype(float)
					tex, uv = images[src], accessor(js, blob, pr['attributes']['TEXCOORD_0']).astype(float)
				out.append((n.get('name', ''), v, idx, uv, tex))
		for c in n.get('children', []):
			walk(c, world)

	for root in js['scenes'][js.get('scene', 0)]['nodes']:
		walk(root, np.eye(4))
	return out


def unit(v):
	return v / np.linalg.norm(v)


def face_frame(m):
	"""axes de la façade (droite, haut, normale vers l'observateur), tirés des boutons A/B ou X/Y"""
	normals = []
	for name, v, *_ in m:
		if name.endswith('_button'):
			_, _, vt = np.linalg.svd(v - v.mean(0))
			normals.append(vt[2] if vt[2][1] > 0 else -vt[2])
	n = unit(np.mean(normals, 0))
	up = np.array([0, 0, -1.0])
	up = unit(up - n * (up @ n))
	return np.cross(up, n), up, n


def vertex_normals(v, idx):
	fn = np.cross(v[idx[:, 1]] - v[idx[:, 0]], v[idx[:, 2]] - v[idx[:, 0]])
	out = np.zeros_like(v)
	for k in range(3):
		np.add.at(out, idx[:, k], fn)
	return out / (np.linalg.norm(out, axis=1, keepdims=True) + 1e-12)


def render(parts, r, u, n, scale):
	"""rastérise vers une image RGBA ; rend aussi la fonction point 3D -> pixel"""
	all_v = np.concatenate([v for _, v, *_ in parts])
	xy = np.stack([all_v @ r, all_v @ u], 1)
	lo, hi = xy.min(0) - 3, xy.max(0) + 3
	w, h = ((hi - lo) * scale).astype(int) + 1
	col, z, cover = np.zeros((h, w, 3)), np.full((h, w), -1e9), np.zeros((h, w), bool)
	key, fill = unit(n + u * 0.7 - r * 0.55), unit(n * 0.6 - u * 0.4 + r * 0.8)

	def pix(p):
		return np.array([(p @ r - lo[0]) * scale, (hi[1] - p @ u) * scale])

	for name, v, idx, uv, tex in parts:
		x, y, d = (v @ r - lo[0]) * scale, (hi[1] - v @ u) * scale, v @ n
		vn = vertex_normals(v, idx)
		for t in idx:
			tx, ty, td = x[t], y[t], d[t]
			x0, x1 = max(int(tx.min()), 0), min(int(np.ceil(tx.max())), w - 1)
			y0, y1 = max(int(ty.min()), 0), min(int(np.ceil(ty.max())), h - 1)
			den = (ty[1] - ty[2]) * (tx[0] - tx[2]) + (tx[2] - tx[1]) * (ty[0] - ty[2])
			if abs(den) < 1e-9 or x1 < x0 or y1 < y0:
				continue
			gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
			a = ((ty[1] - ty[2]) * (gx - tx[2]) + (tx[2] - tx[1]) * (gy - ty[2])) / den
			b = ((ty[2] - ty[0]) * (gx - tx[2]) + (tx[0] - tx[2]) * (gy - ty[2])) / den
			c = 1 - a - b
			depth = a * td[0] + b * td[1] + c * td[2]
			win = (a >= -1e-4) & (b >= -1e-4) & (c >= -1e-4) & (depth > z[y0:y1 + 1, x0:x1 + 1])
			if not win.any():
				continue
			nm = a[..., None] * vn[t[0]] + b[..., None] * vn[t[1]] + c[..., None] * vn[t[2]]
			nm /= np.linalg.norm(nm, axis=2, keepdims=True) + 1e-12
			nm = np.where((nm @ n)[..., None] < 0, -nm, nm)
			light = 0.40 + 0.52 * np.clip(nm @ key, 0, 1) + 0.16 * np.clip(nm @ fill, 0, 1)
			rim = 70 * np.clip(1 - (nm @ n), 0, 1) ** 3
			if name in ('trigger', 'squeeze'):
				base = np.broadcast_to(np.array(ACCENT, float), gx.shape + (3,))
			elif name == 'thumbstick':
				base = np.broadcast_to(np.array((62, 66, 74), float), gx.shape + (3,))
				light = light + 0.25
			elif tex is not None:
				tu = a * uv[t[0], 0] + b * uv[t[1], 0] + c * uv[t[2], 0]
				tv = a * uv[t[0], 1] + b * uv[t[1], 1] + c * uv[t[2], 1]
				th, tw = tex.shape[:2]
				base = tex[(np.mod(tv, 1) * (th - 1)).astype(int), (np.mod(tu, 1) * (tw - 1)).astype(int)]
				light = np.where(base.mean(2) < 90, 0.85 + 0.45 * (light - 0.40), light)
				base = np.where((base.mean(2) < 90)[..., None], base * 0.9 + 6, base)
			else:
				base = np.broadcast_to(np.array((200, 202, 208), float), gx.shape + (3,))
			rgb = base * light[..., None] + rim[..., None]
			z[y0:y1 + 1, x0:x1 + 1][win] = depth[win]
			col[y0:y1 + 1, x0:x1 + 1][win] = rgb[win]
			cover[y0:y1 + 1, x0:x1 + 1][win] = True

	rgba = np.dstack([np.clip(col, 0, 255), cover * 255]).astype(np.uint8)
	return Image.fromarray(rgba, 'RGBA'), pix


def center(parts, name, pix):
	v = np.concatenate([v for n, v, *_ in parts if n == name])
	return pix((v.max(0) + v.min(0)) / 2)


def fit(parts, r, u, width, height):
	"""px par mm pour tenir dans une boîte de width x height dp"""
	all_v = np.concatenate([v for _, v, *_ in parts])
	w, h = np.ptp(all_v @ r) + 6, np.ptp(all_v @ u) + 6
	return min(width / w, height / h) * PX * SS


def paste(canvas, img, pix, cx, top, mirror=False):
	"""colle img centrée en cx (dp), haut à top (dp) ; rend la fonction pixel local -> pixel du canevas"""
	if mirror:
		img = img.transpose(Image.FLIP_LEFT_RIGHT)
	x, y = int(cx * PX * SS - img.width / 2), int(top * PX * SS)
	canvas.alpha_composite(img, (x, y))
	return lambda p: (x + (img.width - p[0] if mirror else p[0]), y + p[1])


def font(size):
	for path in ('/System/Library/Fonts/Supplemental/Arial Bold.ttf', '/System/Library/Fonts/Helvetica.ttc'):
		try:
			return ImageFont.truetype(path, size)
		except OSError:
			pass
	return ImageFont.load_default(size)


def glyph(d, c, radius, text):
	"""bouton redessiné lisible : pastille et lettre (ou les trois barres du bouton menu)"""
	x, y = c
	d.ellipse([x - radius, y - radius, x + radius, y + radius], fill=(52, 55, 62, 255), outline=(150, 154, 164, 255),
			  width=SS)
	if text == 'menu':
		for dy in (-.36, 0, .36):
			d.line([x - radius * .46, y + radius * dy, x + radius * .46, y + radius * dy], fill=(238, 240, 244, 255),
				   width=int(radius * .17))
	else:
		d.text((x, y), text, font=font(int(radius * 1.45)), fill=(238, 240, 244, 255), anchor='mm')


def callout(d, start, label_y, side, elbow, radius=0.0):
	"""trait d'une commande jusqu'au bord gauche (side=-1) ou droit, à la hauteur label_y (dp) ;
	radius : le trait part du bord du bouton, pas de son centre"""
	k = PX * SS
	end_x = 0 if side < 0 else 624 * k
	if radius:
		dx, dy = elbow * k - start[0], label_y * k - start[1]
		norm = max((dx * dx + dy * dy) ** .5, 1)
		start = (start[0] + dx / norm * radius, start[1] + dy / norm * radius)
	pts = [start, (elbow * k, label_y * k), (end_x, label_y * k)]
	d.line(pts, fill=(14, 15, 18, 200), width=int(4.2 * SS), joint='curve')
	d.line(pts, fill=LINE + (235,), width=int(1.8 * SS), joint='curve')
	radius = 3.4 * SS
	d.ellipse([start[0] - radius, start[1] - radius, start[0] + radius, start[1] + radius], fill=ACCENT + (255,),
			  outline=(14, 15, 18, 255), width=SS)


def build(profile, ring_depth=None):
	canvas = Image.new('RGBA', (int(624 * PX * SS), int(420 * PX * SS)), (0, 0, 0, 0))
	views = {}
	for hand, sign in (('left', -1), ('right', 1)):
		m = mesh(profile, hand)
		r, u, n = face_frame(m)
		cx = 312 + sign * 132
		face = m
		ring = []
		if ring_depth is not None:		# Quest 2 : l'anneau passe devant les boutons, dessiné à part en transparence
			face, ring = [], []
			for name, v, idx, uv, tex in m:
				if name == 'controller':
					front = ((v @ n)[idx] >= ring_depth).any(1)
					face.append((name, v, idx[~front], uv, tex))
					ring.append((name, v, idx[front], uv, tex))
				else:
					face.append((name, v, idx, uv, tex))
		scale = fit(m, r, u, 240, 244)
		# la façade et l'anneau partagent le même cadre : on rend avec les mêmes sommets
		img, pix = render(face, r, u, n, scale)
		at = paste(canvas, img, pix, cx, 0)
		if ring:
			ring_img, ring_pix = render(ring, r, u, n, scale)
			alpha = ring_img.getchannel('A').point(lambda a: int(a * 0.42))
			ring_img.putalpha(alpha)
			all_face = np.concatenate([v for _, v, *_ in face])
			shift = pix(all_face.mean(0)) - ring_pix(all_face.mean(0))
			x0, y0 = at((shift[0], shift[1]))
			canvas.alpha_composite(ring_img, (max(int(x0), 0), max(int(y0), 0)))
		points = {name: at(center(face, name, pix)) for name, *_ in face if name != 'controller' and name != 'controller_mesh'}
		# bouton Meta / menu : pas de nœud à part, position dans le repère de la façade (mm)
		all_v = np.concatenate([v for _, v, *_ in m])
		ox, oy = (all_v @ r).min(), (all_v @ u).max()
		menu_mm = {'meta-quest-touch-plus': ((15.7, 43.7), (52.1, 43.4)), 'oculus-touch-v3': ((25.9, 48.7), (66.4, 48.7))}
		mx, my = menu_mm[profile][0 if sign < 0 else 1]
		points['menu'] = at(pix(r * (ox + mx) + u * (oy - my)))
		# la manette vue du côté intérieur, gâchette et poignée tournées vers le bord de la page
		side_n = r if sign < 0 else -r
		side_r = np.cross(u, side_n)
		side_img, side_pix = render(m, side_r, u, side_n, fit(m, side_r, u, 190, 172))
		side_at = paste(canvas, side_img, side_pix, 312 + sign * 122, 248, mirror=True)
		points['trigger_side'] = side_at(center(m, 'trigger', side_pix))
		points['squeeze_side'] = side_at(center(m, 'squeeze', side_pix))
		views[hand] = (points, scale)

	d = ImageDraw.Draw(canvas)
	k = PX * SS
	# le logo Meta est remplacé par un point neutre
	p, scale = views['right']
	mx, my = p['menu']
	rad = 4.6 * scale
	d.ellipse([mx - rad, my - rad, mx + rad, my + rad], fill=(58, 60, 66, 255))
	d.ellipse([mx - rad * .28, my - rad * .28, mx + rad * .28, my + rad * .28], fill=(150, 153, 162, 255))

	left, right = views['left'][0], views['right'][0]
	lx, rx = left['thumbstick'][0] / k, right['thumbstick'][0] / k
	ls, rs = views['left'][1], views['right'][1]
	for hand, names in (('left', ('x_button', 'y_button', 'menu')), ('right', ('a_button', 'b_button'))):
		p, scale = views[hand]
		for name in names:
			glyph(d, p[name], 5.6 * scale, name[0].upper() if name != 'menu' else 'menu')
	callout(d, left['thumbstick'], 38, -1, min(lx - 34, 92))
	callout(d, left['y_button'], 94, -1, 84, 5.6 * ls)
	callout(d, left['menu'], 146, -1, 84, 5.6 * ls)
	callout(d, left['x_button'], 198, -1, 96, 5.6 * ls)
	callout(d, left['trigger_side'], 290, -1, 104)
	callout(d, left['squeeze_side'], 356, -1, 104)
	callout(d, right['b_button'], 18, 1, right['b_button'][0] / k + 10, 5.6 * rs)
	s = right['thumbstick']
	callout(d, (s[0], s[1] - 6.5 * views['right'][1]), 62, 1, max(rx + 34, 532))
	callout(d, s, 106, 1, max(rx + 34, 532))
	callout(d, (s[0], s[1] + 6.5 * views['right'][1]), 150, 1, max(rx + 34, 532))
	callout(d, right['a_button'], 196, 1, 540, 5.6 * rs)
	callout(d, right['trigger_side'], 290, 1, 520)
	callout(d, right['squeeze_side'], 356, 1, 520)
	return canvas.resize((int(624 * PX), int(420 * PX)), Image.LANCZOS)


for name, profile, depth in (('quest3', 'meta-quest-touch-plus', None), ('quest2', 'oculus-touch-v3', 19.5)):
	build(profile, depth).save('%s/pad_%s.png' % (OUT, name), optimize=True)
	print('%s/pad_%s.png' % (OUT, name))
