"""Font, dialogue and portrait assets for the on-screen text (menus and textboxes), built from the user's own Celeste Content folder."""
import os, re, struct, sys
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image

NL = '\x02'  # line break inside a dialogue page


def _convert():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import convert as cv
    return cv


def _resize(img, f):
    """premultiplied LANCZOS resize (no dark fringes)"""
    h, w = img.shape[:2]
    nw, nh = max(1, round(w * f)), max(1, round(h * f))
    a = img[..., 3:4].astype(np.float32) / 255.0
    pm = np.concatenate([img[..., :3] * a, img[..., 3:4].astype(np.float32)], axis=2).astype(np.uint8)
    r = np.array(Image.fromarray(pm, 'RGBA').resize((nw, nh), Image.LANCZOS)).astype(np.float32)
    al = r[..., 3:4]
    rgb = np.where(al > 0, np.clip(r[..., :3] * 255.0 / np.maximum(al, 1), 0, 255), 0)
    return np.concatenate([rgb, al], axis=2).astype(np.uint8)


HSF = 400.0 / 1920.0   # the Overworld UI is drawn at the real 400x225 screen resolution: its art is packed at 1/4.8 of the 1080p layout


def write_font(content, out):
    """Real English font (Renogare 64): the .fnt metrics from Content/Dialog/Fonts, the page image from the Gui atlas
    (renogare64_0). The 2048px page exceeds the 3DS texture limit, so glyphs are repacked into a 1024-wide page.
    -> gfx/font.png (+ .t3s), cache/font.rgba and font.bin: u16 count,lineHeight,base,pageW,pageH; per glyph u32 id, u16 x,y,w,h, i16 xo,yo,xadv"""
    cv = _convert()
    meta = cv.read_meta(content, 'Gui')
    data, x, y, w, h, dx, dy, fw, fh = meta['renogare64_0']
    src = cv.decode_data(os.path.join(content, 'Graphics', 'Atlases', data + '.data'), os.path.join(out, '..', 'cache', data + '.png'))
    page = np.zeros((fh, fw, 4), np.uint8)
    page[dy:dy + h, dx:dx + w] = src[y:y + h, x:x + w]
    root = ET.parse(os.path.join(content, 'Dialog', 'Fonts', 'renogare64.fnt')).getroot()
    com = root.find('common')
    chars = root.find('chars').findall('char')
    # Reuse the tinted small-text page for Han characters. Their source is a 43px face on a
    # 64px line. Scale around the line centre to match the Latin cap height on the small screen.
    zh = []
    fonts = os.path.join(content, 'Dialog', 'Fonts')
    if os.path.isfile(os.path.join(fonts, 'chinese.fnt')) and os.path.isfile(os.path.join(fonts, 'chinese_0.png')):
        latin = {c.get('id') for c in chars}
        zh = [c for c in ET.parse(os.path.join(fonts, 'chinese.fnt')).findall('chars/char') if c.get('id') not in latin]
        zh_page = np.asarray(Image.open(os.path.join(fonts, 'chinese_0.png')).convert('RGBA'))
    PW = 1024
    px = py = rowh = 0
    placed = []
    for c in chars:
        gw, gh = int(c.get('width')), int(c.get('height'))
        if px + gw + 2 > PW:
            px = 0
            py += rowh + 2
            rowh = 0
        placed.append((c, px, py))
        px += gw + 2
        rowh = max(rowh, gh)
    PH = 64
    while PH < py + rowh + 2:
        PH *= 2
    out_img = np.zeros((PH, PW, 4), np.uint8)
    with open(os.path.join(out, 'font.bin'), 'wb') as f:
        f.write(struct.pack('<HHHHH', len(chars) + len(zh), int(com.get('lineHeight')), int(com.get('base')), PW, PH))
        for c, nx, ny in placed:
            gx, gy, gw, gh = (int(c.get(k)) for k in ('x', 'y', 'width', 'height'))
            out_img[ny:ny + gh, nx:nx + gw] = page[gy:gy + gh, gx:gx + gw]
            f.write(struct.pack('<IHHHHhhh', int(c.get('id')), nx, ny, gw, gh,
                                int(c.get('xoffset')), int(c.get('yoffset')), int(c.get('xadvance'))))
        for c in zh:
            w, h, xo, yo, adv = (int(c.get(k)) for k in ('width', 'height', 'xoffset', 'yoffset', 'xadvance'))
            # x=0xffff marks a glyph that lives only on the small-text page.
            f.write(struct.pack('<IHHHHhhh', int(c.get('id')), 0xffff, 0, round(w * 1.36), round(h * 1.36),
                                round(xo * 1.36), round((yo - 32) * 1.36 + 32), round(adv * 1.36)))
    gfx = os.path.join(os.path.dirname(os.path.abspath(out)), 'gfx')
    os.makedirs(gfx, exist_ok=True)
    Image.fromarray(out_img, 'RGBA').save(os.path.join(gfx, 'font.png'))
    cache = os.path.join(os.path.dirname(os.path.abspath(out)), 'cache')
    os.makedirs(cache, exist_ok=True)
    open(os.path.join(cache, 'font.rgba'), 'wb').write(out_img.tobytes())
    open(os.path.join(cache, 'font.size'), 'w').write('%d %d' % (PW, PH))
    open(os.path.join(gfx, 'font.t3s'), 'w').write('-f rgba8888 -z none\nfont.png\n')
    # hi-res menu font: every glyph resampled to 1/4 (the 400x225 UI draws the 64px font at ~13px; minifying the full-size page aliases)
    PWH = 1024 if zh else 512; px = py = rowh = 0; hplaced = []
    for i, c in enumerate(chars + zh):
        factor = 0.25 if i < len(chars) else 0.375
        gx, gy, gw, gh = (int(c.get(k)) for k in ('x', 'y', 'width', 'height'))
        nw, nh = (max(1, round(gw * factor)), max(1, round(gh * factor))) if gw and gh else (0, 0)
        if px + nw + 2 > PWH:
            px = 0; py += rowh + 2; rowh = 0
        hplaced.append((c, px, py, nw, nh, gx, gy, gw, gh, factor)); px += nw + 2; rowh = max(rowh, nh)
    PHH = 64
    while PHH < py + rowh + 2:
        PHH *= 2
    assert PHH <= 1024
    himg = np.zeros((PHH, PWH, 4), np.uint8)
    with open(os.path.join(out, 'font_hi.bin'), 'wb') as f:
        f.write(struct.pack('<HHH', len(hplaced), PWH, PHH))
        for c, nx, ny, nw, nh, gx, gy, gw, gh, factor in hplaced:
            if nw:
                sheet = page if factor == 0.25 else zh_page
                himg[ny:ny + nh, nx:nx + nw] = _resize(sheet[gy:gy + gh, gx:gx + gw], factor)[:nh, :nw]
            f.write(struct.pack('<IHHHH', int(c.get('id')), nx, ny, nw, nh))
    Image.fromarray(himg, 'RGBA').save(os.path.join(gfx, 'font_hi.png'))
    open(os.path.join(cache, 'font_hi.rgba'), 'wb').write(himg.tobytes())
    open(os.path.join(cache, 'font_hi.size'), 'w').write('%d %d' % (PWH, PHH))
    open(os.path.join(gfx, 'font_hi.t3s'), 'w').write('-f a8 -z none\nfont_hi.png\n')


def _dialog_path(content, fname):
    p = os.path.join(content, 'Dialog', fname)   # the Steam files are capitalised (French.txt); the web converter mounts a lower-case alias of every Dialog file
    return p if os.path.isfile(p) else os.path.join(content, 'Dialog', fname.lower())


# --- Dialog loading: an exact port of Celeste.Language.FromTxt + the page split of FancyText/Textbox ------------------------------------------------
# The game joins every line of a key into ONE string: each line is trimmed, a '[..]' ANYWHERE in it becomes '{portrait ..}', '\#' becomes '#', a '{break}'
# is appended before a line unless the string so far ends in {break}/{n} or the previous raw line held only commands, and '{+KEY}' inserts the whole
# (joined) string of another key. Textbox/FancyText then walk that single string (Portrait, Anchor, Trigger, Wait, ... nodes in order).
# (The converter used to look at whole lines only: a '[..]' in the middle of a line stayed literal text, '{+KEY}' of a multi-line key inserted nothing,
# text on the '=' line of a multi-line key and a trailing {trigger} were dropped.)
_LANG_PORTRAIT = re.compile(r'\[(?P<content>[^\[\\]*(?:\\.[^\]\\]*)*)\]', re.I)   # Language.portrait
_LANG_COMMAND = re.compile(r'\{(.*?)\}')                                          # Language.command
_LANG_VARIABLE = re.compile(r'^\w+\=.*')                                          # Language.variable
_LANG_INSERT = re.compile(r'\{\+\s*(.*?)\}')                                      # Language.insert
_LANG_HEADERS = ('language', 'icon', 'order', 'font', 'split_regex', 'commas', 'periods')


def _parse_dialog(content, fname='english.txt'):
    """Language.FromTxt -> ({key: joined string with every {+KEY} resolved}, [keys in first-seen order]). Key lookups are case-insensitive (the game's dictionary)."""
    raw = open(_dialog_path(content, fname), encoding='utf-8-sig').read()
    dialog, order = {}, []
    cur, sb, prev = '', '', ''

    def put(k, v):
        if k not in dialog:
            order.append(k)
        dialog[k] = v
    for line in re.split(r'\r\n|\r|\n', raw):
        t = line.strip()
        if len(t) <= 0 or t[0] == '#':
            continue
        if '[' in t:
            t = _LANG_PORTRAIT.sub(lambda m: '{portrait ' + m.group('content') + '}', t)
        t = t.replace('\\#', '#')
        if not t:
            continue
        if _LANG_VARIABLE.match(t):
            if cur:
                put(cur, sb)
            parts = t.split('=')
            k = parts[0].strip(); v = parts[1].strip() if len(parts) > 1 else ''   # (sic) the game keeps only the text up to the next '='
            if k.lower() not in _LANG_HEADERS:
                cur, sb = k, v
        else:
            if len(sb) > 0 and not sb.endswith('{break}') and not sb.endswith('{n}') and len(_LANG_COMMAND.sub('', prev)) > 0:
                sb += '{break}'
            sb += t
        prev = t
    if cur:
        put(cur, sb)
    low = {k.lower(): k for k in dialog}
    for k in list(order):
        text = dialog[k]
        ms = None
        while ms is None or ms:
            ms = list(_LANG_INSERT.finditer(text))
            for m in ms:
                src = low.get(m.group(1).lower())
                text = text.replace(m.group(0), '[XXX]' if src is None else dialog[src])
        dialog[k] = text
    return dialog, order


_TOKENS = re.compile(r'\{([^{}]*)\}|([^{}]+)|([{}])')
_STATE_CMDS = ('portrait', 'left', 'right', 'anchor')


def _dialog_items(s):
    """A joined string as ('c', name, args, raw) commands and ('t', text) runs."""
    out = []
    for m in _TOKENS.finditer(s):
        if m.group(1) is not None:
            w = m.group(1).split()
            out.append(('c', w[0] if w else '', w[1:], m.group(0)))
        else:
            out.append(('t', m.group(2) if m.group(2) is not None else m.group(3)))
    return out


def _inline_specs(text):
    """The portrait specs of the {portrait ..} commands left inside a page's text (mid-line portrait changes)."""
    return [' '.join(a.lower() for a in it[2]) for it in _dialog_items(text) if it[0] == 'c' and it[1] == 'portrait' and it[2] and it[2][0] != 'none']


_PAGE_KEY_PREFIXES = ('CH', 'MENU_', 'UI_', 'OPTIONS_', 'KEY_CONFIG_', 'BTN_CONFIG_', 'OVERWORLD_', 'FILE_', 'NAME_', 'APP_OLDLADY', 'AREA_', 'JOURNAL_', 'AREACOMPLETE_', 'POEM_',
                      'WAVEDASH_', 'PICO8_', 'EP_', 'CREDITS', 'TUTORIAL_', 'POSTCARD_', 'ASSIST_', 'INTRO_VIGNETTE_', 'SAVEFAILED_', 'LOADFAILED_', 'STATS_', 'STAT_')   # LevelEnter: Postcard, BSideTitle, IntroVignette / CoreVignette


def _pages(joined, order):
    """-> {key: [(spec, anchor, trig, text)]}: one entry per page (the string split at {break}). spec = the portrait in effect when the page starts,
    'sprite side anim flags' or '' (leading {portrait}/{anchor} commands are folded into spec/anchor t|m|b); trig is unused (''): every other command
    stays in the text in place ({trigger n}, {n}, {~}, {#red}, {0.5}, ... and any LATER {portrait ..}/{anchor ..}, which Textbox runs as nodes), '\\' escapes too."""
    res = {}

    def clean(t):
        return re.sub(r'\{savedata\s+name\s*\}', '{savedata name}', t, flags=re.I)  # kept as a token: FancyText inserts SaveData.Instance.Name at runtime (textbox.inc)

    for k in order:
        if not (k.startswith(_PAGE_KEY_PREFIXES) or k in ('MEMORIAL', 'APP_ENDING', 'APP_INTRO', 'REMIX_BY', 'REMIX_ALBUM', 'THEO_SISTER_NAME', 'THEO_SISTER_ALT_NAME', 'ALEX')):  # THEO_SISTER_*: SaveData.AfterInitialize (profileAfterInitialize) reads them with Dialog.Clean  # APP_ENDING: the Core space messages (CoreMessage)
            continue
        groups, cur = [], []
        for it in _dialog_items(joined[k]):
            if it[0] == 'c' and it[1] == 'break':
                groups.append(cur); cur = []
            else:
                cur.append(it)
        groups.append(cur)
        st = {'spec': '', 'anchor': 't', 'last': {0: '', 1: ''}}   # FancyText.Parse: the Portrait[2] memory of {left}/{right} (item.Side > 0 ? 1 : 0)

        def apply(it):
            name, args = it[1], it[2]
            if name == 'anchor':
                if args and args[0].lower() in ('top', 'middle', 'bottom'):
                    st['anchor'] = {'top': 't', 'middle': 'm', 'bottom': 'b'}[args[0].lower()]
            elif name == 'portrait' and args and args[0] == 'none':
                st['spec'] = ''
            elif name == 'left':
                st['spec'] = st['last'][0]
            elif name == 'right':
                st['spec'] = st['last'][1]
            else:
                st['spec'] = ' '.join(a.lower() for a in args)
                st['last'][1 if 'right' in st['spec'].split() else 0] = st['spec']
        pages = []
        for items in groups:
            n = 0   # the leading {portrait}/{anchor} commands (and blanks) give the spec/anchor columns that minitextbox/campfire read as the page's portrait
            while n < len(items) and ((items[n][0] == 't' and not items[n][1].strip()) or (items[n][0] == 'c' and items[n][1] in _STATE_CMDS)):
                if items[n][0] == 'c':
                    apply(items[n])
                n += 1
            base = (st['spec'], st['anchor'])
            for it in items[n:]:
                if it[0] == 'c' and it[1] in _STATE_CMDS:
                    apply(it)
            if not items or all(it[0] == 't' and not it[1].strip() for it in items):
                continue
            # ... but every command stays in the text in place: Textbox runs them as nodes (Portrait/Anchor/Trigger/Wait in order)
            pages.append((base[0], base[1], '', clean(''.join(it[1] if it[0] == 't' else it[3] for it in items).strip())))
        res[k] = pages
    return res


LATIN_LANGUAGES = [('Brazilian Portuguese.txt', 'brazilian'), ('French.txt', 'french'), ('Italian.txt', 'italian'), ('German.txt', 'german'), ('Spanish.txt', 'spanish')]  # ORDER 10, 20, 30, 40, 50


def write_dialog(content, out):
    """english.txt -> dialog.txt: '=KEY' line, then 'spec|anchor|text' page lines (commands other than portrait/anchor are dropped)."""
    keys, order = _parse_dialog(content)
    with open(os.path.join(out, 'dialog.txt'), 'w', encoding='utf-8') as f:
        for k, pages in _pages(keys, order).items():
            f.write('=' + k + '\n')
            for spec, anchor, trig, text in pages:
                f.write('%s|%s|%s|%s\n' % (spec, anchor, trig, text))
    # the Latin-script languages (Renogare font: no new font; the default SPLIT_REGEX / commas / periods apply): id = the LANGUAGE= header of each file
    for fname, lid in LATIN_LANGUAGES + [('Simplified Chinese.txt', 'schinese')]:
        if not os.path.isfile(_dialog_path(content, fname)):
            continue
        lkeys, lorder = _parse_dialog(content, fname)
        with open(os.path.join(out, 'dialog_%s.txt' % lid), 'w', encoding='utf-8') as f:
            for k, pages in _pages(lkeys, lorder).items():
                f.write('=' + k + chr(10))
                for spec, anchor, trig, text in pages:
                    f.write('%s|%s|%s|%s' % (spec, anchor, trig, text) + chr(10))


def _expand_frames(spec):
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
            seq = list(range(int(a), int(b) + 1))
        else:
            seq = [int(part)]
        out += seq * rep
    return out


def add_cs_images(pk, content, cache):
    """Full-screen / HUD images the cutscene ports draw (Selfie, poem and memo pages, ...): one line per image in tools/cs_images.d/*.txt
    `<Atlas> <image> <sub name> [scale]`, packed pre-scaled (default 1/6: the 1920x1080 HUD layout on the 320x180 game view) as sub `<sub name>`."""
    cv = _convert()
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cs_images.d')
    if not os.path.isdir(d):
        return
    atlases = {}
    def resize(img, f):
        h, w = img.shape[:2]
        nw, nh = max(1, round(w * f)), max(1, round(h * f))
        a = img[..., 3:4].astype(np.float32) / 255.0
        pm = np.concatenate([img[..., :3] * a, img[..., 3:4].astype(np.float32)], axis=2).astype(np.uint8)
        r = np.array(Image.fromarray(pm, 'RGBA').resize((nw, nh), Image.LANCZOS)).astype(np.float32)
        al = r[..., 3:4]
        rgb = np.where(al > 0, np.clip(r[..., :3] * 255.0 / np.maximum(al, 1), 0, 255), 0)
        return np.concatenate([rgb, al], axis=2).astype(np.uint8)
    for fn in sorted(os.listdir(d)):
        for line in open(os.path.join(d, fn)):
            t = line.split('#')[0].split()
            if len(t) < 3:
                continue
            at, name, sub = t[:3]
            k = float(t[3]) if len(t) > 3 else 1.0 / 6.0
            if at not in atlases:
                if os.path.isdir(os.path.join(content, 'Graphics', 'Atlases', at)):
                    atlases[at] = _NoAtlas(cv, content, cache, at)
                else:
                    a = cv.Atlas(content, cache); a.meta = cv.read_meta(content, at); atlases[at] = a
            pk.add(sub, resize(atlases[at].get(name), k))


class _NoAtlas:
    """An AtlasDataFormat.PackerNoAtlas atlas (Overworld, Mountain, Checkpoints): one .data file per image in Graphics/Atlases/<name>/,
    placed in its frame by the .meta offsets."""
    def __init__(self, cv, content, cache, name):
        self.cv, self.content, self.cache, self.name = cv, content, cache, name
        self.meta = cv.read_meta(content, name)
    def get(self, entry):
        _, x, y, w, h, dx, dy, fw, fh = self.meta[entry]
        src = self.cv.decode_data(os.path.join(self.content, 'Graphics', 'Atlases', self.name, entry + '.data'),
                                  os.path.join(self.cache, self.name + '_' + entry.replace('/', '_') + '.png'))
        full = np.zeros((fh, fw, 4), np.uint8)
        full[dy:dy + h, dx:dx + w] = src[:h, :w]
        return full


def add_portraits(pk, content, cache, out):
    """Packs the textbox art and the portrait frames the dialogue uses (pre-scaled to their on-screen size: the textbox is drawn at
    1/6 of its 1920x1080 layout, a portrait at (240/size)/6) and writes portraits.txt:
      P id size textbox            one per portrait sprite
      A id anim delay loop goto    followed by frame names; goto = 'target:weight,target' or '-'"""
    cv = _convert()
    pat = cv.Atlas(content, cache)
    pat.meta = cv.read_meta(content, 'Portraits')

    def getp(nm):  # the Portraits atlas stores one .data file per image
        return cv.decode_data(os.path.join(content, 'Graphics', 'Atlases', 'Portraits', nm + '.data'),
                              os.path.join(cache, 'pt_' + nm.replace('/', '_') + '.png'))
    keys, order = _parse_dialog(content)
    used = {}; used_areas = {}   # used_areas: portrait sprite -> the areas whose dialogue (CH<n>_ keys; CH9_ is Core and Farewell, EP_ the Epilogue) uses it; -1 = a key without an area
    def dialog_areas(key):
        u = key.upper(); m = re.match(r'CH(\d+)_', u)
        if m: n = int(m.group(1)); return {9, 10} if n == 9 else {n}
        return {8} if u.startswith('EP_') else {-1}
    for key_, pages in _pages(keys, order).items():
        for spec_, _, _, text_ in pages:
            for spec in [spec_] + _inline_specs(text_):   # the portrait in effect at the page start + every mid-line {portrait ..}
                tk = [t for t in spec.split() if t not in ('left', 'right', 'flip', 'pop', 'upsidedown')]
                if tk:
                    used.setdefault('portrait_' + tk[0], set()).add(tk[1] if len(tk) > 1 else '')
                    used_areas.setdefault('portrait_' + tk[0], set()).update(dialog_areas(key_))
    root = ET.parse(os.path.join(content, 'Graphics', 'Portraits.xml')).getroot()
    sprites = {e.tag: e for e in root}
    boxes = set()
    lines = []
    offs = {}   # 'pt/<frame>' -> (dx, dy): centre shift written as 'O' lines

    def resize(img, f):
        h, w = img.shape[:2]
        nw, nh = max(1, round(w * f)), max(1, round(h * f))
        # premultiply while filtering so transparent edges do not bleed dark fringes
        a = img[..., 3:4].astype(np.float32) / 255.0
        pm = np.concatenate([img[..., :3] * a, img[..., 3:4].astype(np.float32)], axis=2).astype(np.uint8)
        r = np.array(Image.fromarray(pm, 'RGBA').resize((nw, nh), Image.LANCZOS)).astype(np.float32)
        al = r[..., 3:4]
        rgb = np.where(al > 0, np.clip(r[..., :3] * 255.0 / np.maximum(al, 1), 0, 255), 0)
        return np.concatenate([rgb, al], axis=2).astype(np.uint8)

    for sid, anims in sorted(used.items()):
        e = sprites.get(sid)
        if e is None:
            continue
        size = int(e.get('size', '160'))
        k = (240.0 / size) / 6.0
        sprite_path = e.get('path', '')
        box = e.get('textbox', 'default')
        boxes.add(box)
        lines.append('P %s %d %s %d' % (sid, size, box, 1 if e.get('glitchy', 'false').lower() == 'true' else 0))
        defs = {a.get('id'): a for a in e if a.tag in ('Anim', 'Loop')}
        need = set()
        todo = []
        for an in anims:
            todo += ['idle_' + an, 'talk_' + an, 'begin_' + an]
        defs_ci = {k.lower(): k for k in defs}   # the dialogue's anim names are lower-cased by the parser (worriedalt) while Portraits.xml ids are mixed-case (idle_worriedAlt)
        while todo:
            n = defs_ci.get(todo.pop().lower())
            if n is None or n in need:
                continue
            need.add(n)
            g = defs[n].get('goto')
            if g:
                todo += [c.split(':')[0] for c in g.split(',')]
        for n in sorted(need):
            a = defs[n]
            path = sprite_path + a.get('path', '')
            names = sorted((nm for nm in pat.meta if re.fullmatch(re.escape(path) + r'\d+', nm, re.IGNORECASE)), key=lambda s: int(re.search(r'(\d+)$', s).group(1)))  # case-insensitive like Atlas lookups: Portraits.xml says worriedAlt, the atlas worriedalt
            if not names:
                continue
            fr = [names[i] for i in _expand_frames(a.get('frames', '0')) if i < len(names)]
            for nm in sorted(set(fr)):
                pk.add('pt/' + nm, resize(getp(nm), k))
                _, _, _, mw, mh, mox, moy, mfw, mfh = pat.meta[nm]   # trimmed frame: the Sprite origin is Center of the virtual (fw x fh) canvas, the image sits at (ox, oy) inside it
                dx, dy = mox + mw / 2.0 - mfw / 2.0, moy + mh / 2.0 - mfh / 2.0   # shift of the image centre from the sprite origin, in source pixels (x portrait scale at draw time)
                if abs(dx) > 0.01 or abs(dy) > 0.01: offs['pt/' + nm] = (dx, dy)
                ar = used_areas.get(sid, {-1})
                if -1 in ar: pk.force_all.add('pt/' + nm)
                else: pk.used.setdefault('pt/' + nm, set()).update(ar)
                if sid == 'portrait_madeline':
                    pk.add('fsp/' + nm, resize(getp(nm), (200.0 / size) * HSF))   # OuiFileSelectSlot: Portrait.Scale = 200 / size
            lines.append('A %s %s %s %d %s' % (sid, n, a.get('delay', '0.1'), 1 if a.tag == 'Loop' else 0, a.get('goto') or '-'))
            lines.append(' '.join('pt/' + nm for nm in fr))
    for b in sorted(boxes | {'default'}):
        for nm in ('textbox/' + b, 'textbox/' + b + '_overlay', 'textbox/' + b + '_mini'):  # _mini: MiniTextbox
            if pat.has(nm):
                pk.add('tb/' + nm[8:], resize(getp(nm), 1.0 / 6))
    noise = sorted((nm for nm in pat.meta if re.fullmatch(r'noise/\d+', nm)), key=lambda s: int(s.split('/')[1]))
    for nm in noise:
        pk.add('pt/' + nm, resize(getp(nm), 0.25))
    lines.append('N ' + ' '.join('pt/' + nm for nm in noise))
    for nm in sorted(offs): lines.append('O %s %g %g' % (nm, offs[nm][0], offs[nm][1]))
    gui = cv.Atlas(content, cache)
    gui.meta = cv.read_meta(content, 'Gui')
    pk.add('tb/button', resize(gui.get('textboxbutton'), 1.0 / 6))
    # TalkComponent.TalkComponentUI (HUD, 1920x1080 layout drawn at 1/6): hover/idle, hover/highlight, NPC03_Oshiro_Lobby's hover/resort, and the Switch (ns) glyphs a Talk binding can show
    for nm in ('hover/idle', 'hover/highlight', 'hover/resort'):
        pk.add('tb/' + nm, resize(gui.get(nm), 1.0 / 6))
    for nm in ('a', 'b', 'x', 'y', 'leftshoulder', 'rightshoulder', 'lefttrigger', 'righttrigger', 'start', 'back', 'dpadup', 'dpaddown', 'dpadleft', 'dpadright'):
        pk.add('tb/controls/ns/' + nm, resize(gui.get('controls/ns/' + nm), 1.0 / 6))
    # OuiTitleScreen: GFX.Gui["logo"] (1920x1080 frame, drawn centred) and GFX.Gui["title"] (1468x311), both at 1/6 of the 1080p layout
    pk.add('gui/logo', resize(gui.get('logo'), HSF))
    pk.add('gui/title', resize(gui.get('title'), HSF))
    # OuiMainMenu buttons (MainMenuClimb/MainMenuSmallButton icons) and the Switch (ns) confirm/cancel glyphs: the 3DS has the Switch A/B layout
    for nm in ('menu/start', 'menu/options', 'menu/credits', 'menu/exit', 'menu/pico8', 'pico8', 'controls/ns/a', 'controls/ns/b',
               # BirdTutorialGui: the Switch (ns) Grab glyph (R), the direction arrows, tinyarrow and the two hyper-jump illustrations
               'controls/ns/rightshoulder', 'controls/directions/0x-1', 'controls/directions/1x-1', 'controls/directions/1x0', 'controls/directions/1x1', 'controls/directions/-1x-1', 'controls/directions/-1x0', 'controls/directions/-1x1', 'controls/directions/0x1', 'tinyarrow', 'hyperjump/tutorial00', 'hyperjump/tutorial01',
               # BreathingMinigame: the feather (hover / flutter frames), its box and border, the slice and the two halves, the textbox continue arrow at the 400-unit scale
               'feather/feather0', 'feather/feather1', 'feather/feather2', 'feather/feather3', 'feather/border', 'feather/box', 'feather/slice', 'feather/feather_half0', 'feather/feather_half1', 'textboxbutton', 'collectables/cassette', 'checkpoint',
               # OuiAssistMode: the page dots / arrows and the assist-mode icon
               'dot', 'dotarrow', 'assistmode',
               # AreaComplete.VersionNumberAndVariants: the assist / variant mode badges
               'cs_assistmode', 'cs_variantmode'):
        pk.add('gui/' + nm, resize(gui.get(nm), HSF))
    # CS07_Credits: GFX.Gui["creditsgradient"].GetSubtexture(0, 1, 1920, 1); the Credits polaroids (Portraits credits/a..d, drawn in the 1920x1080
    # layout); CS08_Ending: the vignette pictures final1..5 and finalbg (Portraits, centred in the 1920x1080 layout)
    pk.add('gui/creditsgradient', resize(gui.get('creditsGradient')[1:2, 0:1920], HSF))
    for nm in ('credits/a', 'credits/b', 'credits/c', 'credits/d', 'final1', 'final2', 'final3', 'final4', 'final5', 'finalbg'):
        pk.add('pt/' + nm, resize(getp(nm), HSF))
    # Credits: the Remixers' image, and the Misc atlas logos (FMOD, MonoGame, FNA, XNA)
    pk.add('gui/matthewseiji', resize(gui.get('matthewseiji'), HSF))
    misc = _NoAtlas(cv, content, cache, 'Misc')
    for nm in ('fmod', 'monogame', 'fna', 'xna'):
        pk.add('misc/' + nm, resize(misc.get(nm), HSF))
    # HiresSnow: OVR.Atlas["snow"].GetSubtexture(1, 1, 254, 254) and OVR.Atlas["overlay"] (1920x1080, scrolled with wrap)
    ovr = _NoAtlas(cv, content, cache, 'Overworld')
    pk.add('ovr/snow', resize(ovr.get('snow')[1:255, 1:255], HSF))
    pk.add('ovr/overlay', resize(ovr.get('overlay'), HSF))
    pk.add('ovr/vignette', resize(ovr.get('vignette'), HSF))
    pgb = cv.Atlas(content, cache, 'Gameplay'); key = next((k for k in pgb.meta if k.lower() == 'pico8/consolebg'), None)   # Emulator.Render: GFX.Game["pico8/consolebg"] (320x180) behind the 128x128 screen
    if key: pk.add('ovr/pico8bg', resize(pgb.get(key), 400.0 / 320.0))
    opn = _NoAtlas(cv, content, cache, 'Opening')   # GameLoader.IntroRoutine: the 'presentedby' / 'gameby' intro images (1920x1080, splash.inc)
    for nm in ('presentedby', 'gameby'):   # thin white text on transparent: at 1/4.8 the strokes fall under the 4-bit alpha of the pages and vanish, so the text box (centred on the image centre, so no offset is stored) is packed at twice the UI scale and drawn at 0.5
        img = opn.get(nm); ys, xs = np.where(img[..., 3] > 8)
        if len(xs):
            hx = max(960 - int(xs.min()), int(xs.max()) - 960) + 4; hy = max(540 - int(ys.min()), int(ys.max()) - 540) + 4
            img = img[max(0, 540 - hy):540 + hy, max(0, 960 - hx):960 + hx]
        pk.add('ovr/' + nm, resize(img, HSF * 2.0))
    # OuiFileSelectSlot / StrawberriesCounter / DeathsCounter: the FileSelect atlas (MTN.FileSelect) and the counter icons (full frames, 1/6)
    for nm in ('collectables/strawberry', 'collectables/goldberry', 'collectables/skullBlue', 'collectables/skullRed', 'collectables/skullGold', 'x', 'strawberryCountBG'):   # strawberryCountBG: the dark tag behind the counters (SpeedrunTimerDisplay / TotalStrawberriesDisplay / UnlockedRemixDisplay)
        pk.add('gui/' + nm, resize(gui.get(nm), HSF))
    # OuiChapterSelect / OuiChapterPanel / HeartGemDisplay: the area icons, panel art, menu icons, heart gem spin frames, journal cassettes
    for nm in ['areas/' + a + b for a in ('intro', 'city', 'oldsite', 'resort', 'cliffside', 'temple', 'reflection', 'Summit', 'core', 'farewell') for b in ('', '_back')] + \
              ['areas/hover', 'areas/lock', 'areas/new', 'areaselect/tab', 'areaselect/card', 'areaselect/cardtop', 'areaselect/card_golden', 'areaselect/cardtop_golden',
               'areaselect/title', 'areaselect/accent', 'areaselect/startpoint', 'areaselect/checkpoint', 'menu/play', 'menu/rmx2', 'menu/remix', 'menu/journal', 'controls/ns/lefttrigger']:
        pk.add('gui/' + nm, resize(gui.get(nm), HSF))
    pk.add('ovr/postcard', resize(gui.get('postcard'), HSF))   # LevelEnter.Postcard (Overworld pages are still resident when it shows)
    for i in range(21):   # SaveLoadIcon: GuiSpriteBank "save" (SpritesGui.xml: path save/saveIcon, frames 0-20); drawn in menus and in levels, so it is packed in the gui group
        pk.add('gui/save/%02d' % i, resize(gui.get('save/saveIcon%05d' % i), HSF))
    chk = _NoAtlas(cv, content, cache, 'Checkpoints')  # OuiChapterPanel.DrawCheckpoint: the polaroid (drawn at 0.75) and the previews (drawn 0.75 * 720 wide: packed at that size)
    for nm in sorted(chk.meta):
        if nm == 'mask': continue
        im = chk.get(nm)
        pk.add('ckpt/' + nm, resize(im, HSF if nm == 'polaroid' else 1.0))  # the 120x80 previews are drawn 540 wide (point sampled): packed as they are
    wda = cv.Atlas(content, cache, 'Gameplay'); wda.meta = cv.read_meta(content, 'WaveDashing')   # a packed atlas like Gameplay (WaveDashing0.data): Atlas.get pages by the meta's data name   # WaveDashPresentation.Gfx: drawn into the 1920x1080 pages; the playback platform strips at 4x (WaveDashPlaybackTutorial.Render scales by 4)
    for nm in sorted(wda.meta):
        pk.add('wd/' + nm, resize(wda.get(nm), HSF * (4.0 if nm.startswith('playback/') else 1.0)))
    pk.add('gui/poemside', resize(gui.get('poemside'), HSF))   # Poem.DrawPoem (the side ornaments)
    for hgn in range(4):   # 3 = the fake heart (SpritesGui.xml heartgem3: path collectables/heartgem/3/FakeHeart, frames 0*10,1-10)
        for fr in range(33 if hgn == 3 else 11):   # heartgem3 also has the 'break' frames 11-32 (Poem.Heart.Play("break"))
            pk.add('hg/%d/spin%02d' % (hgn, fr), resize(gui.get(('collectables/heartgem/3/FakeHeart%04d' % fr) if hgn == 3 else ('collectables/heartgem/%d/spin%02d' % (hgn, fr))), HSF))
    jna = cv.Atlas(content, cache)
    jna.meta = cv.read_meta(content, 'Journal')
    for nm in sorted(jna.meta):   # OuiJournal: cover/page/edge, icons (lower-case ids like the Atlas lookup)
        pk.add('jn/' + nm.lower(), resize(jna.get(nm), HSF))
    pk.add('jn/px', np.full((10, 10, 4), 255, np.uint8))   # an opaque block (Draw.Rect under the journal transform)
    for nm in ('dot_outline', 'dotarrow_outline'):
        pk.add('gui/' + nm, resize(gui.get(nm), HSF))
    fsa = cv.Atlas(content, cache)
    fsa.meta = cv.read_meta(content, 'FileSelect')
    for nm in sorted(fsa.meta):
        pk.add('fs/' + nm, resize(fsa.get(nm), HSF))   # MountainRenderer.Render: drawn at 20% over the mountain
    with open(os.path.join(out, 'portraits.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
