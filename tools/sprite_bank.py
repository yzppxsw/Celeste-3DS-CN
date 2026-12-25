"""Monocle SpriteBank data (Graphics/Sprites.xml) for the sprites the ported entities and cutscenes use.
Packs the frames into the atlas and writes sprites.txt:
  S id start justX justY originX originY hasOrigin
  A animId delay loop goto          (loop = 1 for <Loop>, goto = 'a:4,b' or '-')
  <frame sub names...>              (the line after each A)
  H framePath hair-string           (PlayerSprite hair metadata, copied from <Metadata><Frames hair=...>)"""
import os, re
import xml.etree.ElementTree as ET


def _frames(spec):
    out = []
    for part in spec.split(','):
        part = part.strip()
        if not part:
            continue
        rep = 1
        if '*' in part:
            part, r = part.split('*')
            rep = int(r)
        if '-' in part:
            a, b = part.split('-')
            a, b = int(a), int(b)
            seq = list(range(a, b + 1)) if b >= a else list(range(a, b - 1, -1))
        else:
            seq = [int(part)]
        out += seq * rep
    return out


# Sprites created in code (not in Sprites.xml): Spring (sprite.Add("idle", "", 0f, 0); Add("bounce", "", 0.07f, "idle", 0, 1, 2 x9, 3, 4, 5); Add("disabled", "white", 0.07f); Origin = (Width / 2, Height))
# and Refill / RefillTwo (sprite.AddLoop("idle", "", 0.1f) over <path>idle, flash.Add("flash", "", 0.05f) over <path>flash, both CenterOrigin).
CODE_SPRITES = [
    '<spring path="objects/spring/" start="idle"><Justify x="0.5" y="1"/><Anim id="idle" path="" frames="0" delay="0"/>'
    '<Anim id="bounce" path="" frames="0,1,2*9,3,4,5" delay="0.07" goto="idle"/><Anim id="disabled" path="white" delay="0.07"/></spring>',
    '<refill_idle path="objects/refill/" start="idle"><Center/><Loop id="idle" path="idle" delay="0.1"/></refill_idle>',
    '<refill_flash path="objects/refill/" start="flash"><Center/><Anim id="flash" path="flash" delay="0.05"/></refill_flash>',
    '<refillTwo_idle path="objects/refillTwo/" start="idle"><Center/><Loop id="idle" path="idle" delay="0.1"/></refillTwo_idle>',
    '<refillTwo_flash path="objects/refillTwo/" start="flash"><Center/><Anim id="flash" path="flash" delay="0.05"/></refillTwo_flash>',
]


def add_sprites(pk, atlas, content, ids, out):
    root = ET.parse(os.path.join(content, 'Graphics', 'Sprites.xml')).getroot()
    sprites = {e.tag: e for e in root}
    for xml in CODE_SPRITES: x = ET.fromstring(xml); sprites[x.tag] = x
    lines = []
    cache = {}

    lower = {}
    for nm in atlas.meta: lower.setdefault(nm.lower(), nm)

    def frame_at(path, n):   # Atlas.GetAtlasSubtextureFromAtlasAt: frame 0 may be the bare key, else key + n zero-padded up to 6 extra digits
        if n == 0 and path.lower() in lower:
            return lower[path.lower()]
        t = str(n)
        for _ in range(7):
            if (path + t).lower() in lower:
                return lower[(path + t).lower()]
            t = '0' + t
        return None

    def names_for(path):
        if path not in cache:
            pat = re.compile(re.escape(path) + r'(\d+)$', re.IGNORECASE)  # Atlas lookups are case-insensitive: Sprites.xml and the atlas differ in case (Bumper/Idle, templeDoor, breakerBox ...)
            found = []
            for nm in atlas.meta:
                m = pat.fullmatch(nm)
                if m:
                    found.append((int(m.group(1)), nm))
            cache[path] = [nm for _, nm in sorted(found)]
            if not cache[path]:   # Atlas.GetAtlasSubtextures: frame 0 may be the un-numbered image itself (spring/white, crushblock/idle_face, gondola/front)
                cache[path] = [nm for nm in sorted(atlas.meta) if nm.lower() == path.lower()]
        return cache[path]

    def resolve(e):
        cp = e.get('copy')
        if not cp:
            return e.get('path', ''), e.get('start'), list(e)
        b, s, ch = resolve(sprites[cp])
        own = list(e)
        ids_own = {c.get('id') for c in own if c.tag in ('Anim', 'Loop')}
        ch = [c for c in ch if not (c.tag in ('Anim', 'Loop') and c.get('id') in ids_own)] + own
        return e.get('path', b), e.get('start') or s, ch

    for sid in ids:
        e = sprites[sid]
        base, start, kids = resolve(e)
        jx = jy = ox = oy = 0.0
        has_origin = 0
        for ch in kids:
            if ch.tag == 'Justify':
                jx, jy = float(ch.get('x')), float(ch.get('y'))
            elif ch.tag == 'Center':
                jx = jy = 0.5
            elif ch.tag == 'Origin':
                ox, oy = float(ch.get('x')), float(ch.get('y'))
                has_origin = 1
        lines.append('S %s %s %g %g %g %g %d' % (sid, start or '-', jx, jy, ox, oy, has_origin))
        for ch in kids:
            if ch.tag not in ('Anim', 'Loop'):
                continue
            if ch.get('frames'):   # Sprite.GetFrames: each listed number is looked up by NUMBER (wow/normal52-66 has no frame 0)
                fr = [frame_at(base + ch.get('path', ''), i) for i in _frames(ch.get('frames'))]
                fr = [f for f in fr if f]
            else:
                fr = names_for(base + ch.get('path', ''))
            if not fr:
                continue
            if hasattr(pk, 'sprite_frames'): pk.sprite_frames.setdefault(sid, set()).update(fr)
            for nm in sorted(set(fr)):
                pk.add(nm, atlas.get(nm))
            lines.append('A %s %s %s %d %s' % (ch.get('id'), ch.get('delay', '0'), '', 1 if ch.tag == 'Loop' else 0, ch.get('goto') or '-'))
            lines[-1] = lines[-1].replace('  ', ' ')
            lines.append(' '.join(fr))
        for md in kids:
            if md.tag != 'Metadata':
                continue
            for fr in md.iter('Frames'):
                lines.append('H %s %s' % (base + fr.get('path'), fr.get('hair', '').replace(' ', '')))
    with open(os.path.join(out, 'sprites.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
