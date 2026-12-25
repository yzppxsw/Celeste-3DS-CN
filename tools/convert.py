#!/usr/bin/env python3
"""Convert assets from a local Celeste install into the 3DS prototype's romfs.

Reads Content/ from the user's own install. Output stays on this machine
(romfs/ is built locally and must not be redistributed).

Outputs (in OUT):
  atlas.bin            subimage table (see write_atlas)
  ../gfx/pageN.png     atlas pages (1024x1024) + .t3s, converted to romfs/gfx/*.t3x by the Makefile
  <map>.map            per-chapter tile/collision/room data (see write_map)
"""
import io, os, struct, sys, random, re, zlib
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ui_assets import write_font, write_dialog, add_portraits, add_cs_images
from sprite_bank import add_sprites

PAGE = 1024

# ---------------------------------------------------------------- .NET binary
class Reader:
    def __init__(self, data): self.d = data; self.p = 0
    def u8(self): v = self.d[self.p]; self.p += 1; return v
    def i16(self): v = struct.unpack_from('<h', self.d, self.p)[0]; self.p += 2; return v
    def i32(self): v = struct.unpack_from('<i', self.d, self.p)[0]; self.p += 4; return v
    def f32(self): v = struct.unpack_from('<f', self.d, self.p)[0]; self.p += 4; return v
    def bytes(self, n): v = self.d[self.p:self.p + n]; self.p += n; return v
    def str(self):
        n = 0; shift = 0
        while True:
            b = self.u8(); n |= (b & 0x7F) << shift; shift += 7
            if not b & 0x80: break
        return self.bytes(n).decode('utf-8')
    def eof(self): return self.p >= len(self.d)

# ---------------------------------------------------------------- BinaryPacker
def read_map(path):
    r = Reader(open(path, 'rb').read())
    r.str(); package = r.str()
    lookup = [r.str() for _ in range(r.i16())]
    def elem():
        e = {'name': lookup[r.i16()], 'attr': {}, 'children': []}
        for _ in range(r.u8()):
            k = lookup[r.i16()]; t = r.u8()
            if t == 0: v = r.u8() != 0
            elif t == 1: v = r.u8()
            elif t == 2: v = r.i16()
            elif t == 3: v = r.i32()
            elif t == 4: v = r.f32()
            elif t == 5: v = lookup[r.i16()]
            elif t == 6: v = r.str()
            elif t == 7:
                b = r.bytes(r.i16())
                v = ''.join(chr(b[i + 1]) * b[i] for i in range(0, len(b), 2))
            else: raise ValueError('bad attr type %d' % t)
            e['attr'][k] = v
        e['children'] = [elem() for _ in range(r.i16())]
        return e
    root = elem(); root['package'] = package
    return root

def child(e, name):
    for c in e['children']:
        if c['name'] == name: return c
    return None

# ---------------------------------------------------------------- atlas
META_LINKS = {}
def read_meta(content, name):
    r = Reader(open(os.path.join(content, 'Graphics', 'Atlases', name + '.meta'), 'rb').read())
    r.i32(); r.str(); r.i32()
    entries = {}
    for _ in range(r.i16()):
        data = r.str()
        for _ in range(r.i16()):
            n = r.str().replace('\\', '/')
            x, y, w, h, ox, oy, fw, fh = (r.i16() for _ in range(8))
            entries[n] = (data, x, y, w, h, -ox, -oy, fw, fh)
    META_LINKS[name] = {}
    if not r.eof() and r.str() == 'LINKS':
        for _ in range(r.i16()):
            k = r.str().replace('\\', '/'); META_LINKS[name][k] = r.str().replace('\\', '/')   # Atlas.GetLinkedTexture(key): the frame drawn under it (Farewell ending)
    return entries

def decode_data(path, cache):
    if os.path.exists(cache) and os.path.getmtime(cache) >= os.path.getmtime(path):
        return np.array(Image.open(cache).convert('RGBA'))
    d = open(path, 'rb').read()
    w, h = struct.unpack_from('<ii', d, 0); alpha = d[8] == 1; p = 9
    out = np.zeros((w * h, 4), np.uint8); i = 0; n = w * h
    while i < n:
        run = d[p]
        if alpha:
            a = d[p + 1]
            if a > 0: px = (d[p + 4], d[p + 3], d[p + 2], a); p += 5
            else: px = (0, 0, 0, 0); p += 2
        else:
            px = (d[p + 3], d[p + 2], d[p + 1], 255); p += 4
        out[i:i + run] = px; i += run
    img = out.reshape(h, w, 4)
    # data is premultiplied (XNA); undo so straight-alpha blending looks right
    a = img[..., 3:4].astype(np.float32)
    rgb = np.where(a > 0, np.clip(img[..., :3] * 255.0 / np.maximum(a, 1), 0, 255), 0)
    img = np.concatenate([rgb.astype(np.uint8), img[..., 3:4]], axis=2)
    Image.fromarray(img, 'RGBA').save(cache)
    return img

class Atlas:
    def __init__(self, content, cache, name='Gameplay'):
        self.meta = read_meta(content, name); self.name = name
        self.pages = {}
        self.content = content; self.cache = cache
    def has(self, name): return name in self.meta
    def get(self, name):
        """Full-size (untrimmed) RGBA image for an atlas entry."""
        data, x, y, w, h, dx, dy, fw, fh = self.meta[name]
        pk_ = data if self.name == 'Gameplay' else data + '_' + name   # Misc: one <name>.data per texture (Atlases/Misc/<name>.data)
        if pk_ not in self.pages:
            src = os.path.join(self.content, 'Graphics', 'Atlases', data + '.data') if self.name == 'Gameplay' else os.path.join(self.content, 'Graphics', 'Atlases', data, name + '.data')
            self.pages[pk_] = decode_data(src, os.path.join(self.cache, pk_ + '.png'))
        full = np.zeros((fh, fw, 4), np.uint8)
        full[dy:dy + h, dx:dx + w] = self.pages[pk_][y:y + h, x:x + w]
        return full

# ---------------------------------------------------------------- packing
class Packer:
    """Shelf packer into PAGE x PAGE pages. Images keep a 1px transparent gutter.
    add() only reserves the sub index; finalize() places every image (tallest first, first-fit over all shelves
    of all pages) so the pages end up dense: the 3DS keeps at most MAX_PAGES (main_3ds.cpp) atlas pages in linear memory."""
    def __init__(self):
        self.pages = []
        self.subs = []      # (name, page, x, y, w, h), placed by finalize()
        self.imgs = []
        self.index = {}
        self.used = {}              # image name -> set of areas whose maps / entities need it (page residency, see AREAS)
        self.cur_area = None        # set while a map is converted: every image added then belongs to that area
        self.sprite_frames = {}     # sprite id -> frame image names (tools/sprite_bank.py)
        self.force_all = set()      # images needed by every area (code outside any entity: tools/page_deps.d)
        self.page_mask = []         # per page: the areas (bit mask) whose maps need it resident
        # per-room residency (maps whose area pages do not fit the console's linear heap): which rooms of a map use an image
        self.cur_map = None; self.cur_room = None   # set while a map / one of its rooms is converted (cur_room None = a map-wide use, -1 = a tile outside every room: never drawn)
        self.room_use = {}          # image name -> {map name: set(room idx) | None (= used map-wide)}
        self.maps_done = set()      # maps converted in this run
        self.page_rooms = []        # per page: {map index: set(room idx)} where the page is needed only in those rooms of that map
    # Sprite frames are authored on large transparent canvases (Oshiro, Badeline boss, payphone ...): the packed copy is cropped to the opaque
    # box and the loader / drawSub shift the origin back by (tx, ty), so Sub.w/h and every pivot stay the original size. Only images drawn
    # through drawSub / Sprite may be cropped (direct plat_draw users and tile sheets rely on the full rect).
    TRIM = ('characters/', 'cutscenes/payphone/', 'objects/door/', 'objects/temple/', 'objects/campfire/')
    MAP_ORDER = ['0-Intro', '1-ForsakenCity', '2-OldSite', '3-CelestialResort', '4-GoldenRidge', '5-MirrorTemple', '6-Reflection', '7-Summit', '5H-MirrorTemple', '6H-Reflection',
                 '1H-ForsakenCity', '2H-OldSite', '3H-CelestialResort', '4H-GoldenRidge', '7H-Summit', '1X-ForsakenCity', '2X-OldSite', '3X-CelestialResort', '4X-GoldenRidge', '5X-MirrorTemple',
                 '6X-Reflection', '7X-Summit', '8-Epilogue', '9-Core', '9H-Core', '9X-Core', 'LostLevels']   # = mapNames[] of source/core/map.cpp (the loader indexes roomres.txt by it)
    def note_room(self, name, m=None, room='cur'):
        m = self.cur_map if m is None else m; room = self.cur_room if room == 'cur' else room
        if m is None or room == -1: return
        ru = self.room_use.setdefault(name, {})
        if room is None: ru[m] = None
        elif ru.get(m, 0) is not None: ru.setdefault(m, set()).add(room)
    def touch(self, name):
        """An image packed earlier is used by the map being converted too."""
        if self.cur_area is not None and name in self.index: self.used.setdefault(name, set()).add(self.cur_area); self.note_room(name)
    def add(self, name, img):
        if self.cur_area is not None: self.used.setdefault(name, set()).add(self.cur_area); self.note_room(name)
        if name in self.index: return self.index[name]
        h, w = img.shape[:2]
        tx = ty = 0; tw, th = w, h
        if name.startswith(self.TRIM):
            ys = np.where(img[:, :, 3].any(axis=1))[0]; xs = np.where(img[:, :, 3].any(axis=0))[0]
            if len(ys) and len(xs):
                ty, th = int(ys.min()), int(ys.max() - ys.min() + 1); tx, tw = int(xs.min()), int(xs.max() - xs.min() + 1)
                img = np.ascontiguousarray(img[ty:ty + th, tx:tx + tw])
            else: tw = th = 1; img = np.ascontiguousarray(img[:1, :1])
        self.subs.append((name, 0, 0, 0, tw, th, tx, ty, w, h)); self.imgs.append(img)
        self.index[name] = len(self.subs) - 1
        return self.index[name]
    # Residency groups of the 3DS (main_3ds.cpp plat_pages_phase): the linear heap cannot hold the whole atlas, a style-page set and the Overworld's mountain at once.
    # 0 = common (always resident), 1 = Overworld only (chapter panel checkpoint art, file select, journal, overlays), 2 = gameplay only (everything else).
    # 3 = dialogue portraits ('pt/...'): never resident, loaded page by page when a textbox draws one and freed when it closes (main_3ds.cpp pagesDemand / plat_pages_portraits_release)
    PAGE_GROUP = {'gui': 0, 'cs': 0, 'hg': 0, 'collectables': 0, 'misc': 0, 'ckpt': 1, 'fs': 1, 'fsp': 1, 'jn': 1, 'ovr': 1, 'pt': 3}
    @classmethod
    def group_of(cls, name):
        if name.startswith(cls.BADELINE_PREFIX): return 4
        return cls.PAGE_GROUP.get(name.split('/')[0], 2)
    # 4 = the PlayAsBadeline player art (Sprites.xml player_badeline, atlas path characters/player_badeline/): resident only while the Variant Mode option is on
    # (main_3ds.cpp plat_pages_badeline), so the default memory budget of every area is unchanged.
    BADELINE_PREFIX = 'characters/player_badeline/'
    ALL_AREAS = (1 << 11) - 1
    def mask_of(self, name):
        """Gameplay-only images are resident only while a map of one of their areas runs (bit = area 0..10: Prologue, 1-7, Epilogue 8, Core 9, Farewell 10). An image no map or entity attributes to an
        area, one the code outside any entity uses, and one used by 6 or more areas are resident always (mask = all)."""
        a = self.used.get(name)
        if not a or name in self.force_all or len(a) >= 6: return self.ALL_AREAS
        m = 0
        for x in a: m |= 1 << x
        return m
    def mask_maps(self, mask):
        return [mp for mp in self.MAP_ORDER if (mask >> map_area(mp)) & 1]
    def room_set(self, name, mp):
        """The rooms of map mp that use image `name`, or None when the image is needed map-wide there (or the map was not converted in this run)."""
        if mp not in self.maps_done: return None
        ru = self.room_use.get(name, {})
        if mp in ru and ru[mp] is None: return None
        return ru.get(mp, set())
    def _stored_est(self, idx):
        """Estimated stored bytes of the pages that hold the images idx (80% fill; the last page is a strip of 64..512 rows, see finalize)."""
        px = sum((self.subs[i][4] + 1) * (self.subs[i][5] + 1) for i in idx)
        full = px / (PAGE * PAGE * 0.80); pages = int(full); rem = full - pages
        rows = 0
        if rem > 1e-9 or pages == 0:
            need = max(1.0, rem * PAGE)
            rows = next((c for c in (64, 128, 256, 512) if need <= c), PAGE)
        return (pages * PAGE + rows) * PAGE * 4
    def _merge_masks(self, by, base_bytes):
        """Every distinct area set gets its own run of pages and a run ends in a strip of at least 64 rows, so dozens of tiny sets cost much more resident memory than their pixels.
        Merge two sets into their union while that lowers the sum over the areas of (resident MB)^2: the heaviest areas (Summit, Farewell) gain most, a merge never loses an image's residency, it only adds areas."""
        by = {m: list(ix) for m, ix in by.items()}
        est = {m: self._stored_est(ix) for m, ix in by.items()}
        def resident():
            res = [float(base_bytes)] * 11
            for m, b in est.items():
                for a in range(11):
                    if (m >> a) & 1: res[a] += b
            return res
        def cost(r): return sum((x / 1048576.0) ** 2 for x in r)
        merges = 0; c0 = cost(resident()); n0 = len(by)
        while True:
            res = resident(); cur = cost(res); best = None
            ms = sorted(m for m in by if m != self.ALL_AREAS)
            for ai in range(len(ms)):
                for bi in range(ai + 1, len(ms)):
                    A, B = ms[ai], ms[bi]; U = A | B
                    if U in by and U != A and U != B: continue   # merging into an existing set is considered through that pair
                    ab = self._stored_est(by[A] + by[B] + (by[U] if U in by else []))
                    r2 = list(res)
                    for a in range(11):
                        if (A >> a) & 1: r2[a] -= est[A]
                        if (B >> a) & 1: r2[a] -= est[B]
                        if (U >> a) & 1: r2[a] += ab - (est[U] if U in by and U not in (A, B) else 0)
                    c = cost(r2)
                    if c < cur - 1e-6 and (best is None or c < best[0]): best = (c, A, B, U, ab)
            if best is None: break
            _, A, B, U, ab = best
            ix = by.pop(A) + (by.pop(B) if B != A else [])
            if U in by: ix = ix + by.pop(U)
            by[U] = ix; est.pop(A, None); est.pop(B, None); est[U] = ab; merges += 1
        print('packer: %d area sets, %d merges -> %d sets (sum of squared per-area resident MB %.0f -> %.0f)' % (n0, merges, len(by), c0, cost(resident())))
        return by
    @staticmethod
    def _place(order, subs, imgs, w, h, pages_out, free_out, add_pages, tag):
        """MaxRects (best short side fit) of the sub indices in `order` into pages of w x h; returns {i: (page, x, y)} or None when add_pages is False and something does not fit."""
        placed = {}
        for i in order:
            sw, sh = subs[i][4], subs[i][5]
            rw, rh = sw + 1, sh + 1
            best = None
            for pg, fl in enumerate(free_out):
                for fi, (fx, fy, fw, fh) in enumerate(fl):
                    if rw <= fw and rh <= fh:
                        sc = (min(fw - rw, fh - rh), max(fw - rw, fh - rh))
                        if best is None or sc < best[0]: best = (sc, pg, fx, fy)
                if best is not None: break      # first page that fits: pages fill in order
            if best is None:
                if not add_pages: return None
                free_out.append([(0, 0, w, h)]); best = ((0, 0), len(free_out) - 1, 0, 0)
            _, pg, x, y = best
            placed[i] = (pg, x, y)
            nf = []
            for (fx, fy, fw, fh) in free_out[pg]:
                if x >= fx + fw or x + rw <= fx or y >= fy + fh or y + rh <= fy: nf.append((fx, fy, fw, fh)); continue
                if x > fx: nf.append((fx, fy, x - fx, fh))
                if x + rw < fx + fw: nf.append((x + rw, fy, fx + fw - (x + rw), fh))
                if y > fy: nf.append((fx, fy, fw, y - fy))
                if y + rh < fy + fh: nf.append((fx, y + rh, fw, fy + fh - (y + rh)))
            keep = []
            for r in nf:   # drop rects contained in another
                if not any(o != r and o[0] <= r[0] and o[1] <= r[1] and o[0] + o[2] >= r[0] + r[2] and o[1] + o[3] >= r[1] + r[3] for o in nf): keep.append(r)
            free_out[pg] = list(dict.fromkeys(keep))
        return placed
    def finalize(self):
        """Images are packed per residency group (group_of), each group into its own run of pages; the last page of a group is repacked into the shortest
        power-of-two height that still holds it (the pixels stay identical, only the unused rows are not stored: self.page_h / self.page_group)."""
        self.pages = []; self.page_h = []; self.page_group = []; self.page_mask = []
        placed = [None] * len(self.subs)
        total = 0
        pmem = {}; pmask = {}
        classes = []
        base0 = self._stored_est([i for i in range(len(self.subs)) if self.group_of(self.subs[i][0]) == 0])   # the always resident common pages
        for g in (0, 1, 2, 3, 4):
            idx_g = [i for i in range(len(self.subs)) if self.group_of(self.subs[i][0]) == g]
            if g == 3:   # dialogue portraits: one run of pages per portrait folder (pt/ghost, pt/madeline ...), so a textbox only ever pulls the pages of the speakers it shows
                by3 = {}
                for i in idx_g: by3.setdefault('/'.join(self.subs[i][0].split('/')[:2]), []).append(i)
                bucket, bpx = [], 0   # folders are packed greedily into runs of at most ~0.7 Mpx (~2.8 MB): few pages (the page table is limited) but a textbox never pulls more than the speakers it shows plus a neighbour
                for k3 in sorted(by3, key=lambda k: (-sum(self.subs[i][4] * self.subs[i][5] for i in by3[k]), k)):
                    px = sum(self.subs[i][4] * self.subs[i][5] for i in by3[k3])
                    if bucket and bpx + px > 700000: classes.append((3, self.ALL_AREAS, bucket)); bucket, bpx = [], 0
                    bucket = bucket + by3[k3]; bpx += px
                if bucket: classes.append((3, self.ALL_AREAS, bucket))
                continue
            if g != 2: classes.append((g, self.ALL_AREAS, idx_g)); continue
            by = {}
            for i in idx_g: by.setdefault(self.mask_of(self.subs[i][0]), []).append(i)
            by = self._merge_masks(by, base0)
            for m in sorted(by, key=lambda m: (m != self.ALL_AREAS, bin(m).count('1'), m)):
                if m == self.ALL_AREAS: classes.append((g, m, by[m])); continue
                # images that only some rooms of a map use are clustered by their first room, so that a page is needed by few rooms (per-room residency, roomres.txt)
                maps_ = self.mask_maps(m)
                sel = [i for i in by[m] if any(self.room_set(self.subs[i][0], mp) is not None for mp in maps_ if map_area(mp) in (7, 10))]   # per-room residency only for the chapters that do not fit an original 3DS (Summit, Farewell): every other class keeps its dense packing
                if os.environ.get("NOCLUSTER"): sel = []
                rest = [i for i in by[m] if i not in set(sel)]
                if rest: classes.append((g, m, rest))
                def rkey(i, maps_=maps_):
                    k = []
                    for mp in maps_:
                        s = self.room_set(self.subs[i][0], mp)
                        k.append(min(s) if s else 9999)
                    return (tuple(k), i)
                sel.sort(key=rkey); cur = []; px = 0
                for i in sel:
                    a = (self.subs[i][4] + 1) * (self.subs[i][5] + 1)
                    if cur and px + a > PAGE * PAGE * 0.86: classes.append((g, m, cur)); cur = []; px = 0
                    cur.append(i); px += a
                if cur: classes.append((g, m, cur))
        for g, mask, idx in classes:
            if not idx: continue
            order = sorted(idx, key=lambda i: (-max(self.subs[i][4], self.subs[i][5]), -self.subs[i][4] * self.subs[i][5], i))
            free = []
            pl = self._place(order, self.subs, self.imgs, PAGE, PAGE, None, free, True, g)
            npg = len(free)
            # the last page of the group: the shortest strip that holds its images
            last = [i for i in order if pl[i][0] == npg - 1]
            h = PAGE
            for cand in (64, 128, 256, 512):
                tmp = []
                q = self._place(last, self.subs, self.imgs, PAGE, cand, None, [[(0, 0, PAGE, cand)]], False, g)
                if q is not None: h = cand; lp = q; break
            if h != PAGE:
                for i in last: pl[i] = (npg - 1, lp[i][1], lp[i][2])
            base = len(self.pages)
            for k in range(npg):
                self.pages.append(np.zeros((PAGE, PAGE, 4), np.uint8)); self.page_h.append(h if k == npg - 1 else PAGE); self.page_group.append(g); self.page_mask.append(mask)
            for i in idx:
                name, _, _, _, w, hh, tx0, ty0, fw0, fh0 = self.subs[i]
                pg, x, y = pl[i]
                self.pages[base + pg][y:y + hh, x:x + w] = self.imgs[i]
                placed[i] = (name, base + pg, x, y, w, hh, tx0, ty0, fw0, fh0)
                pmem.setdefault(base + pg, []).append(name); pmask[base + pg] = (g, mask)
                total += (w + 1) * (hh + 1)
        if os.environ.get('ROOMWHY'):   # debug: the images that keep a map resident as a whole (not room-local), by size
            mp = os.environ['ROOMWHY']; rows_ = []
            for p_ in placed:
                nm = p_[0]
                if self.group_of(nm) != 2: continue
                mk = self.mask_of(nm)
                if mk == self.ALL_AREAS or not (mk >> map_area(mp)) & 1: continue
                if self.room_set(nm, mp) is None: rows_.append((p_[4] * p_[5] * 4, nm, 'WHOLE' if self.room_use.get(nm, {}).get(mp, 0) is None else 'nomap'))
            rows_.sort(reverse=True); print('ROOMWHY %s: %.2f MB whole-map in %d images' % (mp, sum(r[0] for r in rows_) / 1048576.0, len(rows_)))
            for sz, nm, why in rows_[:60]: print('  %7.3f MB %s %s' % (sz / 1048576.0, why, nm))
        self.page_rooms = []
        self.page_rooms_tmp = {}
        for p in range(len(self.pages)):
            d = {}
            g, mask = pmask.get(p, (0, self.ALL_AREAS))
            if g == 2 and mask != self.ALL_AREAS:
                for mp in self.mask_maps(mask):
                    rs = [self.room_set(n, mp) for n in pmem.get(p, [])]
                    if rs and all(r is not None for r in rs): d[self.MAP_ORDER.index(mp)] = set().union(*rs)
            self.page_rooms.append(d); self.page_rooms_tmp[p] = d
        if os.environ.get('ROOMWHY'):
            mp = os.environ['ROOMWHY']; mi_ = self.MAP_ORDER.index(mp)
            for p in range(len(self.pages)):
                g, mask = pmask.get(p, (0, self.ALL_AREAS))
                if g != 2 or not (mask >> map_area(mp)) & 1: continue
                bad = [n for n in pmem.get(p, []) if self.room_set(n, mp) is None]
                print('  PAGE %2d mask %5x %4d rows %s %s' % (p, mask, self.page_h[p] if p < len(self.page_h) else -1, 'ALL' if mask == self.ALL_AREAS else ('room' if mi_ in self.page_rooms_tmp.get(p, {}) else 'FIXED'), ('whole: %d e.g. %s' % (len(bad), bad[:3])) if bad else ''))
        print('packer: %d images, %.2f pages of reserved area, %d pages (%s KB resident)' % (len(self.subs), total / (PAGE * PAGE), len(self.pages), sum(self.page_h) * PAGE * 4 // 1024))
        if os.environ.get('PACKER_WHY'):   # why each always-resident gameplay image is not area specific (debug)
            why = {}
            for p_ in placed:
                nm = p_[0]
                if self.group_of(nm) != 2 or self.mask_of(nm) != self.ALL_AREAS: continue
                r = 'force_all' if nm in self.force_all else ('no area' if not self.used.get(nm) else '%d areas' % len(self.used[nm]))
                why.setdefault(r, []).append((p_[4] * p_[5] * 4, nm))
            for r, l in sorted(why.items(), key=lambda kv: -sum(x[0] for x in kv[1])):
                print('  ALL <- %-10s %6.2f MB  %s' % (r, sum(x[0] for x in l) / 1048576.0, ' '.join('%s(%.2f)' % (n, b / 1048576.0) for b, n in sorted(l, reverse=True)[:14])))
        self.subs = placed; self.imgs = []

# ---------------------------------------------------------------- autotiler
class Autotiler:
    def __init__(self, path):
        self.types = {}
        xml = {}
        for ts in ET.parse(path).getroot().iter('Tileset'):
            tid = ts.get('id')
            t = {'id': tid, 'path': 'tilesets/' + ts.get('path'), 'ignores': set(),
                 'masked': [], 'center': [], 'padded': []}
            self._read(t, ts)
            if ts.get('copy'): self._read(t, xml[ts.get('copy')])
            if ts.get('ignores'):
                t['ignores'] = {s[0] for s in ts.get('ignores').split(',') if s}
            xml[tid] = ts; self.types[tid] = t
    def _read(self, t, ts):
        for s in ts.findall('set'):
            mask = s.get('mask')
            tiles = [tuple(int(v) for v in p.split(',')) for p in s.get('tiles').split(';')]
            sprites = s.get('sprites').split(',') if s.get('sprites') else []
            if mask == 'center': t['center'] += tiles
            elif mask == 'padding': t['padded'] += tiles
            else:
                m = [0 if c == '0' else 1 if c == '1' else 2 for c in mask if c in '01xX']
                t['masked'].append((m, tiles, sprites))
        t['masked'].sort(key=lambda mt: mt[0].count(2))

    @staticmethod
    def _ignore(t, c): return t['id'] != c and (c in t['ignores'] or '*' in t['ignores'])

    def generate(self, grid, W, H, level_bounds, padding_ignore_out, rng, edges_extend=True):
        """grid: list of lists of chars [y][x]. Returns {(x,y): (tilesetpath, tx, ty)}."""
        def get(x, y):
            if not edges_extend and not (0 <= x < W and 0 <= y < H): return '0'
            return grid[min(max(y, 0), H - 1)][min(max(x, 0), W - 1)]
        def check(t, x, y):
            c = get(x, y)
            return c not in '0\0' and not self._ignore(t, c)
        def same_level(x1, y1, x2, y2):
            for (lx, ly, lw, lh) in level_bounds:
                if lx <= x1 < lx + lw and ly <= y1 < ly + lh and lx <= x2 < lx + lw and ly <= y2 < ly + lh:
                    return True
            return False
        out = {}
        self.sprites = {}   # (x, y) -> AnimatedTilesBank name of the cell's overlay sprite
        for y in range(H):
            row = grid[y]
            for x in range(W):
                c = row[x]
                if c in '0\0': continue
                t = self.types.get(c)
                if t is None: continue
                adj = []
                full = True
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        ok = check(t, x + dx, y + dy)
                        adj.append(1 if ok else 0)
                        if not ok: full = False
                tiles = None; spr = []
                if full:
                    if padding_ignore_out:
                        pad = any(not check(t, x + ax, y + ay) and same_level(x, y, x + ax, y + ay)
                                  for ax, ay in ((-2, 0), (2, 0), (0, -2), (0, 2)))
                    else:
                        pad = any(not check(t, x + ax, y + ay) for ax, ay in ((-2, 0), (2, 0), (0, -2), (0, 2)))
                    tiles = t['padded'] if pad else t['center']
                else:
                    for m, ts, sp in t['masked']:
                        if all(m[k] == 2 or m[k] == adj[k] for k in range(9)):
                            tiles = ts; spr = sp; break
                if tiles:
                    tx, ty = rng.choice(tiles)
                    out[(x, y)] = (t['path'], tx, ty)
                    if spr: self.sprites[(x, y)] = spr[0] if len(spr) == 1 else spr[(x * 31 + y * 17) % len(spr)]
        return out

    def box(self, tid, tw, th, rng):
        return self.generate([[tid] * tw for _ in range(th)], tw, th, [], False, rng, edges_extend=False)

# ---------------------------------------------------------------- map building
NL = re.compile(r'\r\n|\n\r|\n|\r')

def build_map(path, fg_auto, bg_auto):
    root = read_map(path)
    levels = []; filler = []
    for c in root['children']:
        if c['name'] == 'levels':
            for lv in c['children']:
                a = lv['attr']
                h = a['height']; h = 180 if h == 184 else h
                L = {'name': str(a['name'])[4:] if str(a['name']).startswith('lvl_') else str(a['name']),
                     'x': a['x'], 'y': a['y'], 'w': a['width'], 'h': h,
                     'solids': '', 'bg': '', 'fgtiles': '', 'bgtiles': '', 'spawns': [],
                     'fgdecals': [], 'bgdecals': [], 'spikes': [], 'ents': [], 'audtrig': [],
                     'cox': float(a.get('cameraOffsetX', 0)), 'coy': float(a.get('cameraOffsetY', 0)), 'wind': str(a.get('windPattern', 'None')), 'dark': bool(a.get('dark', False))}
                for ch in lv['children']:
                    n = ch['name']
                    if n == 'solids': L['solids'] = ch['attr'].get('innerText', '')
                    elif n == 'bg': L['bg'] = ch['attr'].get('innerText', '')
                    elif n == 'fgtiles': L['fgtiles'] = ch['attr'].get('innerText', '')
                    elif n == 'bgtiles': L['bgtiles'] = ch['attr'].get('innerText', '')
                    elif n == 'objtiles': L['objtiles'] = ch['attr'].get('innerText', '')   # Level.LoadLevel: scenery tiles stamped into the TileGrid of the TileInterceptor entity under each cell
                    elif n == 'triggers':
                        for en in ch['children']:
                            if en['name'] in ('musicTrigger', 'altMusicTrigger', 'musicFadeTrigger', 'ambienceParamTrigger'):  # audio triggers (-> <map>.aud)
                                ea = en['attr']
                                L['audtrig'].append((en['name'], L['x'] + int(round(float(ea['x']))), L['y'] + int(round(float(ea['y']))), int(ea.get('width', 8)), int(ea.get('height', 8)),
                                                     {k: v for k, v in ea.items() if k in ('track', 'resetOnLeave', 'progress', 'direction', 'fadeA', 'fadeB', 'parameter', 'from', 'to')}))
                            if en['name'] in ENT_TYPES:  # every converted trigger type (windTrigger..., changeRespawnTrigger, noRefillTrigger, ...)
                                ea = en['attr']
                                nodes = [(L['x'] + int(nd['attr']['x']), L['y'] + int(nd['attr']['y'])) for nd in en['children'] if nd['name'] == 'node']
                                L['ents'].append((en['name'], L['x'] + int(round(float(ea['x']))), L['y'] + int(round(float(ea['y']))), ea, nodes))
                    elif n == 'entities':
                        for en in ch['children']:
                            ea = en['attr']
                            if en['name'] == 'npc' and ea.get('npc') == 'oshiro_03_lobby': en = dict(en, name='oshiroLobbyNpc')
                            if en['name'] == 'npc' and ea.get('npc') in CS_NPCS: ea = dict(ea, kind=CS_NPCS[ea['npc']]); en = dict(en, name='csNpc', attr=ea)
                            if en['name'] == 'npc' and ea.get('npc') == 'gravestone_10': ea = dict(ea, kind=33); en = dict(en, name='csNpc', attr=ea)  # NPC10_Gravestone: the map entity is `npc` with npc="gravestone_10" (the old `name == 'gravestone_10'` test never matched): csNpc kind 33 (its node = the BadelineBoost target), cutscenes/farewell.cpp
                            if en['name'] == 'npc' and ea.get('npc') in OTHER_NPCS: en = dict(en, name=OTHER_NPCS[ea['npc']])
                            if en['name'] in ENT_TYPES:
                                nodes = [(L['x'] + int(nd['attr']['x']), L['y'] + int(nd['attr']['y'])) for nd in en['children'] if nd['name'] == 'node']
                                L['ents'].append((en['name'], L['x'] + int(round(float(ea['x']))), L['y'] + int(round(float(ea['y']))), ea, nodes))
                            if en['name'] == 'player':
                                L['spawns'].append((L['x'] + int(ea['x']), L['y'] + int(ea['y'])))
                            elif en['name'] in ('spikesUp', 'spikesDown', 'spikesLeft', 'spikesRight'):
                                d = en['name'][6:].lower()
                                size = int(ea.get('width' if d in ('up', 'down') else 'height', 8))
                                L['spikes'].append((d, L['x'] + int(ea['x']), L['y'] + int(ea['y']), size,
                                                    str(ea.get('type', 'default'))))
                    elif n in ('fgdecals', 'bgdecals'):
                        for de in ch['children']:
                            da = de['attr']
                            L[n].append((str(da['texture']), L['x'] + float(da['x']), L['y'] + float(da['y']),
                                         float(da.get('scaleX', 1)), float(da.get('scaleY', 1))))
                L['tb'] = (L['x'] // 8, L['y'] // 8, -(-L['w'] // 8), -(-L['h'] // 8))
                L['aud'] = [str(a.get('music', '')), str(a.get('alt_music', '')), str(a.get('ambience', '')),
                            ''.join('1' if a.get('musicLayer%d' % k, False) else '0' for k in (1, 2, 3, 4)), str(a.get('musicProgress', '')),
                            str(a.get('ambienceProgress', '')), '1' if a.get('whisper', False) else '0', '1' if a.get('delayAltMusicFade', False) else '0',
                            '1' if a.get('underwater', False) else '0', '1' if a.get('disableDownTransition', False) else '0',
                            '1' if a.get('space', False) else '0']  # columns 11 / 12: LevelData.DisableDownTransition, LevelData.Space (Level.InSpace)
                levels.append(L)
        elif c['name'] == 'Filler':
            for r in c['children']:
                a = r['attr']; filler.append((a['x'], a['y'], a['w'], a['h']))
    # MapData.Bounds (pixels, 64px pad; filler rects compared raw, as the game does)
    lx = min([l['x'] for l in levels] + [f[0] for f in filler])
    ly = min([l['y'] for l in levels] + [f[1] for f in filler])
    rx = max([l['x'] + l['w'] for l in levels] + [f[0] + f[2] for f in filler])
    ry = max([l['y'] + l['h'] for l in levels] + [f[1] + f[3] for f in filler])
    bx, by, bw, bh = lx - 64, ly - 64, rx - lx + 128, ry - ly + 128
    TX, TY, W, H = bx // 8, by // 8, -(-bw // 8), -(-bh // 8)
    bg = [['0'] * W for _ in range(H)]
    sol = [['0'] * W for _ in range(H)]
    inlvl = [[False] * W for _ in range(H)]
    bounds = []
    for L in levels:
        left, top, tw, th = L['tb']
        for grid, text in ((bg, L['bg']), (sol, L['solids'])):
            for i, line in enumerate(NL.split(text)):
                for j, ch in enumerate(line):
                    yy, xx = top + i - TY, left + j - TX
                    if 0 <= yy < H and 0 <= xx < W: grid[yy][xx] = ch
        for xx in range(left, left + tw):
            for yy in range(top, top + th):
                inlvl[yy - TY][xx - TX] = True
        bounds.append((left - TX, top - TY, tw, th))
    for (fx, fy, fw, fh) in filler:
        for m in range(fx, fx + fw):
            for n in range(fy, fy + fh):
                c = '0'
                if fy - TY > 0 and sol[fy - TY - 1][m - TX] != '0': c = sol[fy - TY - 1][m - TX]
                if c == '0' and fx - TX > 0 and sol[n - TY][fx - TX - 1] != '0': c = sol[n - TY][fx - TX - 1]
                if c == '0' and fx + fw - TX < W - 1 and sol[n - TY][fx + fw - TX] != '0': c = sol[n - TY][fx + fw - TX]
                if c == '0' and fy + fh - TY < H - 1 and sol[fy + fh - TY][m - TX] != '0': c = sol[fy + fh - TY][m - TX]
                sol[n - TY][m - TX] = '1' if c == '0' else c
                inlvl[n - TY][m - TX] = True
    def extend(grid):
        for L in levels:
            left, top, tw, th = L['tb']
            for x in range(left, left + tw):
                v = grid[top - TY][x - TX]
                for k in range(1, 4):
                    if inlvl[top - TY - k][x - TX]: break
                    grid[top - TY - k][x - TX] = v
                v = grid[top + th - 1 - TY][x - TX]
                for k in range(1, 4):
                    if inlvl[top + th - 1 - TY + k][x - TX]: break
                    grid[top + th - 1 - TY + k][x - TX] = v
            for y in range(top - 4, top + th + 4):
                v = grid[y - TY][left - TX]
                for k in range(1, 4):
                    if inlvl[y - TY][left - TX - k]: break
                    grid[y - TY][left - TX - k] = v
                v = grid[y - TY][left + tw - 1 - TX]
                for k in range(1, 4):
                    if inlvl[y - TY][left + tw - 1 - TX + k]: break
                    grid[y - TY][left + tw - 1 - TX + k] = v
    extend(bg)
    for L in levels:
        left, top, tw, th = L['tb']
        for x in range(left, left + tw):
            if sol[top - TY][x - TX] == '0':
                for k in range(1, 8): inlvl[top - TY - k][x - TX] = True
            if sol[top + th - 1 - TY][x - TX] == '0':
                for k in range(1, 8): inlvl[top + th - 1 - TY + k][x - TX] = True
    extend(sol)
    rng = random.Random(1)
    bg_tiles = bg_auto.generate(bg, W, H, [], False, rng)
    fg_tiles = fg_auto.generate(sol, W, H, bounds, True, rng)
    fg_sprites = dict(fg_auto.sprites)
    # scenery overlays (CSV, -1 = none)
    for L in levels:
        left, top, tw, th = L['tb']
        for key, dest in (('bgtiles', bg_tiles), ('fgtiles', fg_tiles)):
            if not L[key]: continue
            for i, line in enumerate(NL.split(L[key])):
                if i >= th: break
                for j, v in enumerate(line.split(',')):
                    if j >= tw or not v.strip(): continue
                    v = int(v)
                    if v != -1: dest[(left + j - TX, top + i - TY)] = ('tilesets/scenery', ('idx', v))
    return {'name': os.path.splitext(os.path.basename(path))[0], 'TX': TX, 'TY': TY, 'W': W, 'H': H,
            'levels': levels, 'sol': sol, 'fg': fg_tiles, 'fgspr': fg_sprites, 'bg': bg_tiles, 'bounds': bounds}

# ---------------------------------------------------------------- entities
# SurfaceIndex.TileToIndex (Celeste/SurfaceIndex.cs): tile character -> footstep/landing surface index
TILE_SURFACE = {'1': 3, '3': 4, '4': 7, '5': 8, '6': 8, '7': 8, '8': 8, '9': 13, 'a': 8, 'b': 23, 'c': 8, 'd': 8, 'e': 8, 'f': 8, 'g': 8, 'h': 33, 'i': 4, 'j': 8, 'k': 255, 'l': 25, 'm': 44, 'n': 40, 'o': 43}
# type codes shared with source/core/map.h (the entity enum)
ENT_TYPES = {'jumpThru': 1, 'zipMover': 2, 'crumbleBlock': 3, 'refill': 4, 'spring': 5, 'wallSpringLeft': 6,
             'wallSpringRight': 7, 'fallingBlock': 8, 'dashBlock': 9, 'fakeWall': 10, 'spikesUp': 11,
             'spikesDown': 12, 'spikesLeft': 13, 'spikesRight': 14, 'strawberry': 15,
             'spinner': 16, 'rotateSpinner': 17, 'trackSpinner': 18, 'cloud': 19, 'redBlocks': 20, 'greenBlocks': 20,
             'yellowBlocks': 20, 'invisibleBarrier': 21, 'killbox': 22, 'exitBlock': 23, 'dreamBlock': 24,
             'booster': 25, 'infiniteStar': 26, 'bigSpinner': 27, 'starJumpBlock': 28, 'water': 29, 'dreammirror': 30, 'touchSwitch': 31, 'switchGate': 32, 'decalSolid': 33, 'key': 34, 'lockBlock': 35, 'oshirodoor': 36, 'oshiroLobbyNpc': 37, 'sinkingPlatform': 38, 'csNpc': 39, 'movingPlatform': 40, 'clutterNpc': 41, 'clutterDoor': 42, 'colorSwitch': 43, 'friendlyGhost': 44, 'cameraOffset': 45, 'windTrigger': 46, 'windPattern': 47, 'moveBlock': 48, 'windAttackTrigger': 49, 'swapBlock': 51, 'dashSwitchH': 52, 'dashSwitchV': 52, 'templeGate': 53, 'darkRoom': 54, 'cassetteBlock': 55, 'cassette': 56, 'templeMirrorPortal': 57, 'seeker': 59, 'seekerBarrier': 60, 'templeCrackedBlock': 61, 'theoCrystal': 62, 'blackGem': 63, 'bonfire': 64, 'plateau': 65,
             # M2 additions (66..160): every remaining in-scope entity name, preserved
             # in .map files and ported one at a time. Numbers are permanent.
             'SummitBackgroundManager': 66, 'altMusicTrigger': 67, 'ambienceParamTrigger': 68, 'badelineBoost': 69, 'bigWaterfall': 70,
             'bird': 71, 'birdForsakenCityGem': 72, 'blockField': 73, 'bloomFadeTrigger': 74, 'bounceBlock': 75,
             'bridge': 76, 'bridgeFixed': 77, 'cameraAdvanceTargetTrigger': 78, 'cameraOffsetTrigger': 79, 'cameraTargetTrigger': 80,
             'changeRespawnTrigger': 81, 'checkpoint': 82, 'checkpointBlockerTrigger': 83, 'cliffflag': 84, 'cliffside_flag': 85,
             'clothesline': 86, 'clutterCabinet': 87, 'cobweb': 88, 'conditionBlock': 89, 'coreMessage': 90,
             'coreModeToggle': 91, 'coverupWall': 92, 'creditsTrigger': 93, 'crushBlock': 94, 'darkChaser': 95,
             'door': 96, 'eventTrigger': 97, 'finalBoss': 98, 'finalBossFallingBlock': 99, 'finalBossMovingBlock': 100,
             'fireBall': 101, 'fireBarrier': 102, 'floatingDebris': 103, 'flutterbird': 104, 'foregroundDebris': 105,
             'goldenBerry': 106, 'goldenBerryCollectTrigger': 107, 'gondola': 108, 'hahaha': 109, 'hanginglamp': 110,
             'heartGemDoor': 111, 'iceBlock': 112, 'interactTrigger': 113, 'introCar': 114, 'introCrusher': 115,
             'lamp': 116, 'lightFadeTrigger': 117, 'lightbeam': 118, 'lookoutBlocker': 119, 'memorial': 120,
             'memorialTextController': 121, 'minitextboxTrigger': 122, 'musicFadeTrigger': 123, 'noRefillTrigger': 124, 'oshiroTrigger': 125,
             'payphone': 126, 'picoconsole': 127, 'playerSeeker': 128, 'reflectionHeartStatue': 129, 'resortLantern': 130,
             'resortRoofEnding': 131, 'resortmirror': 132, 'respawnTargetTrigger': 133, 'ridgeGate': 134, 'risingLava': 135,
             'sandwichLava': 136, 'seekerStatue': 137, 'soundSource': 138, 'spawnFacingTrigger': 139, 'summitGemManager': 140,
             'summitcheckpoint': 141, 'summitcloud': 142, 'summitgem': 143, 'templeBigEyeball': 144, 'templeEye': 145,
             'templeMirror': 146, 'tentacles': 147, 'theoCrystalHoldingBarrier': 148, 'theoCrystalPedestal': 149, 'torch': 150,
             'towerviewer': 151, 'trapdoor': 152, 'triggerSpikesDown': 153, 'triggerSpikesLeft': 154, 'triggerSpikesRight': 155,
             'triggerSpikesUp': 156, 'wallBooster': 157, 'waterfall': 158, 'whiteblock': 159, 'wire': 160,
             # Farewell (LostLevels)
             'lightning': 161, 'crumbleWallOnRumble': 162, 'rumbleTrigger': 163, 'lightningBlock': 164, 'floatySpaceBlock': 165,
             # Farewell entities (port/fw-entities; 240..252: map record types are uint8, 200/201 are runtime-only a6boss entities): source/entities/glider.cpp, puffer.inc, flingbird.inc, mooncreature.inc, playback.inc
             'glider': 240, 'eyebomb': 241, 'flingBird': 242, 'flingBirdIntro': 243, 'birdPath': 244, 'birdPathTrigger': 245, 'moonCreature': 246,
             'playbackBillboard': 247, 'playbackTutorial': 248, 'kevins_pc': 249, 'wavedashmachine': 250, 'powerSourceNumber': 251, 'detachFollowersTrigger': 252, 'moonGlitchBackgroundTrigger': 253, 'cutsceneNode': 254, 'blackholeStrength': 255}
ENT_TEXTURES = ['util/pixel', 'objects/jumpthru/wood', 'objects/zipmover/block', 'objects/zipmover/cog', 'objects/zipmover/light00',
                'objects/zipmover/light01', 'objects/crumbleBlock/default', 'objects/spring/00', 'objects/refill/idle00',
                'objects/refill/outline', 'collectables/strawberry/normal00', 'danger/crystal/fg_blue00',
                'danger/crystal/fg_red00', 'danger/crystal/fg_purple00', 'danger/dustcreature/base00',
                'objects/clouds/cloud00', 'objects/clouds/fragile00', 'objects/booster/booster00',
                'objects/booster/boosterRed00', 'objects/flyFeather/idle00', 'objects/Bumper/Idle22',
                'objects/woodPlatform/default', 'objects/woodPlatform/cliffside']

# retro sweep: the Old Site memorial, the Golden Ridge gates and the Resort clutter cabinets
ENT_TEXTURES += ['scenery/memorial/memorial', 'objects/ridgeGate', 'objects/farewellGate']
ENT_TEXTURES += ['scenery/memorial/floatytext%02d' % i for i in range(3)]
ENT_TEXTURES += ['objects/checkpoint/bg/' + n for n in ('1', '2', '3', '4', '5', '5b', '6', '7', '8', '9', '10')]  # Checkpoint background image (bg attribute or the area id)
ENT_TEXTURES += ['objects/whiteblock']  # WhiteBlock
ENT_TEXTURES += ['objects/dreamblock/particles']  # DreamBlock star particles (3 frames of 7x7, entities/render_special_blocks.cpp dreamDraw): was never packed, so the blocks drew no stars
ENT_TEXTURES += ['scenery/iceSurface00', 'scenery/iceSurface01']  # IceTileOverlay (the Core's cold mode)
ENT_TEXTURES += ['objects/crumbleBlock/outline', 'objects/crumbleBlock/cliffside']  # CrumblePlatform outline and the cliffside (ch4) sheet
ENT_TEXTURES += ['objects/zipmover/light02', 'objects/zipmover/light03'] + ['objects/zipmover/innercog%02d' % i for i in range(12)]  # ZipMover streetlight frames 2 / 3 and the inner cogs (ZipMover.Render)
ENT_TEXTURES += ['particles/bubble'] + ['danger/lava/bubble_a%02d' % i for i in range(4)]  # LavaRect bubbles
ENT_TEXTURES += ['objects/heartdoor/edge', 'objects/heartdoor/top', 'objects/heartdoor/mist'] + ['objects/heartdoor/icon%02d' % i for i in range(12)]  # HeartGemDoor edge / top cap / mist / gem icon frames
ENT_TEXTURES += ['objects/resortclutter/cabinet%02d' % i for i in range(16)]
ENT_TEXTURES += ['objects/BumpBlockNew/%s_rubble%02d' % (k, i) for k in ('fire', 'ice') for i in range(16)]  # BounceBlock BreakDebris / RespawnDebris
# CrystalStaticSpinner / DustGraphic (source/entities/spinners.cpp): every fg / bg crystal frame of the three colours used by the maps, the dust creature parts and the Core's blue / red pair
ENT_TEXTURES += ['danger/crystal/fg_%s%02d' % (c, i) for c in ('blue', 'red', 'purple') for i in range(4)] + ['danger/crystal/bg_%s00' % c for c in ('blue', 'red', 'purple')]
ENT_TEXTURES += ['danger/dustcreature/base%02d' % i for i in range(3)] + ['danger/dustcreature/overlay%02d' % i for i in range(3)] + ['danger/dustcreature/center00', 'danger/dustcreature/deadEyes']
ENT_TEXTURES += ['danger/dustcreature/eyes%02d' % i for i in range(3)] + ['danger/dustcreature/templeeyes%02d' % i for i in range(3)]
ENT_TEXTURES += ['animatedTiles/%s/top_a%02d' % (k, i) for k in ('grass', 'dead') for i in range(4)]  # AnimatedTiles (Graphics/AnimatedTiles.xml): the grass tops of tilesets h / l
# retro sweep: ForsakenCitySatellite images + its screen noise frames (birds.inc looks them up by name)
ENT_TEXTURES += ['objects/citysatellite/' + n for n in ['dish', 'light', 'computer', 'computerscreen', 'computerscreenShine', 'computerScreenNoise00', 'computerScreenNoise01', 'computerScreenNoise02']]

WIND_PATTERNS = {n: i for i, n in enumerate(['None', 'Left', 'Right', 'LeftStrong', 'RightStrong', 'LeftOnOff', 'RightOnOff', 'LeftOnOffFast', 'RightOnOffFast', 'Alternating', 'LeftGemsOnly', 'RightCrazy', 'Down', 'Up', 'Space'])}
CS_NPCS = {'oshiro_03_hallway': 2, 'oshiro_03_hallway2': 3, 'theo_03_escaping': 9, 'oshiro_03_breakdown': 10, 'oshiro_03_suite': 11, 'oshiro_03_rooftop': 12, 'granny_04_cliffside': 13, 'theo_05_inmirror': 14, 'theo_06_plateau': 16,
           # M2: remaining in-scope cutscene NPCs (17..32; port CS_KINDS is still 17, so these spawn inert until M3).
           'badeline_06_crying': 17, 'evil_05': 18, 'granny_00_house': 19, 'granny_06_ending': 20, 'granny_06_intro': 21,
           'granny_07x': 22, 'granny_08_inside': 23, 'granny_09_inside': 24, 'granny_09_outside': 25, 'theo_01_campfire': 26,
           'theo_02_campfire': 27, 'theo_03_vents': 28, 'theo_04_cliffside': 29, 'theo_05_entrance': 30, 'theo_06_ending': 31,
           'theo_08_inside': 32}
OTHER_NPCS = {'oshiro_03_bigroom': 'clutterNpc'}
# entities whose identifying string attribute is stored in the record's tile list (read with entString() in C++)
STR_ATTRS = {'soundSource': 'sound', 'eventTrigger': 'event', 'minitextboxTrigger': 'dialog_id', 'memorial': 'dialog', 'interactTrigger': 'event', 'payphone': 'dialog', 'creditsTrigger': 'event',
             'musicFadeTrigger': 'direction', 'altMusicTrigger': 'track', 'ambienceParamTrigger': 'parameter', 'lookoutBlocker': 'dialog', 'memorialTextController': 'dialog',
             'ridgeGate': 'strawberries', 'lockBlock': 'unlock_sfx', 'checkpoint': 'bg', 'templeGate': 'sprite', 'cutsceneNode': 'nodeName'}  # templeGate.sprite picks templegate_<default|mirror|theo> (web converter: same STR_ATTRS entry)
POSITION_MODES = {n.lower(): i for i, n in enumerate(['NoEffect', 'HorizontalCenter', 'VerticalCenter', 'TopToBottom', 'BottomToTop', 'LeftToRight', 'RightToLeft'])}  # Trigger.PositionModes
def f32bits(v): return list(struct.unpack('<HH', struct.pack('<f', float(v))))
def ent_flags(name, a):
    if name == 'fakeWall': return 1 if str(a.get('playTransitionReveal', False)).lower() == 'true' else 0  # FakeWall.playRevealWhenTransitionedInto (bit 0: the secret_revealed sfx when the player starts inside)
    if name == 'zipMover': return 1 if str(a.get('theme', 'Normal')).lower() == 'moon' else 0  # ZipMover.Themes (Normal = 0, Moon = 1): moon block / light / cog / innercog art, no black border, the Farewell zip_mover sfx
    if name == 'seekerStatue': return 1 if str(a.get('hatch', 'Distance')) .lower() == 'playerrightofx' else 0  # SeekerStatue.Hatch (Distance = 0, PlayerRightOfX = 1)
    if name == 'cameraTargetTrigger': return POSITION_MODES.get(str(a.get('positionMode', 'NoEffect')).lower(), 0) | (int(bool(a.get('xOnly', False))) << 3) | (int(bool(a.get('yOnly', False))) << 4)  # bits0-2 PositionMode, 3 XOnly, 4 YOnly
    if name in ('lightFadeTrigger', 'bloomFadeTrigger'): return POSITION_MODES.get(str(a.get('positionMode', 'NoEffect')).lower(), 0)  # Trigger.PositionModes of LightFadeTrigger / BloomFadeTrigger
    if name == 'cameraAdvanceTargetTrigger': return POSITION_MODES.get(str(a.get('positionModeX', 'NoEffect')).lower(), 0) | (POSITION_MODES.get(str(a.get('positionModeY', 'NoEffect')).lower(), 0) << 3) | (int(bool(a.get('xOnly', False))) << 6) | (int(bool(a.get('yOnly', False))) << 7)
    if name == 'csNpc': return int(a['kind'])
    if name == 'bird': return ({'ClimbingTutorial': 0, 'DashingTutorial': 1, 'DreamJumpTutorial': 2, 'SuperWallJumpTutorial': 3, 'HyperJumpTutorial': 4, 'FlyAway': 5, 'None': 6, 'Sleeping': 7, 'MoveToNodes': 8, 'WaitForLightningOff': 9}.get(str(a.get('mode', 'None')), 6)) | (16 if str(a.get('onlyOnce', False)).lower() == 'true' else 0) | (32 if str(a.get('onlyIfPlayerLeft', False)).lower() == 'true' else 0)  # BirdNPC: Modes enum (default None) + onlyOnce/onlyIfPlayerLeft
    if name in ('redBlocks', 'greenBlocks', 'yellowBlocks'): return {'redBlocks': 0, 'greenBlocks': 1, 'yellowBlocks': 2}[name]
    if name in ('windTrigger', 'windPattern'): return WIND_PATTERNS.get(str(a.get('pattern', 'None')), 0)
    if name in ('clutterDoor', 'colorSwitch'): return {'Red': 0, 'Green': 1, 'Yellow': 2}.get(str(a.get('type', 'Green')), 1)
    if name == 'swapBlock': return 1 if str(a.get('theme', 'Normal')).lower() == 'moon' else 0  # SwapBlock.Themes (Normal = 0, Moon = 1): entities/render_misc.cpp picks the moon textures / sprites
    if name == 'water': return 1 if str(a.get('hasBottom', False)).lower() == 'true' else 0  # Water.hasBottom: the second (bottom) surface
    if name == 'templeMirror': return (int(round(max(-128.0, min(127.0, float(a.get('reflectX', 0)))))) & 255) | ((int(round(max(-128.0, min(127.0, float(a.get('reflectY', 0)))))) & 255) << 8)  # TempleMirror MirrorSurface.ReflectionOffset: two int8 (low = reflectX, high = reflectY)
    b = lambda k, d=False: bool(a.get(k, d))
    if name in ('spikesUp', 'spikesDown', 'spikesLeft', 'spikesRight'): return {'default': 0, 'tentacles': 1, 'cliffside': 2}.get(str(a.get('type', 'default')), 0)  # Spikes type override (0 = AreaData.Spike of the chapter); the entity record has a free flags byte, so no layout change
    if name == 'strawberry': return int(b('winged')) | (int(b('moon')) << 1)  # Strawberry.Winged (profile.inc reads bit 0), Strawberry.Moon (bit 1: moonberry / moonghostberry sprites, P_MoonGlow)
    if name == 'jumpThru': return {'default': 0, 'wood': 1, 'dream': 2, 'temple': 3, 'templeb': 4, 'cliffside': 5, 'reflection': 6, 'core': 7, 'moond': 8}.get(str(a.get('texture', 'default')).lower(), 0)  # JumpthruPlatform overrideTexture (0 = AreaData.Jumpthru)
    mir = int(str(a.get('sprite', 'default')) != 'default') << 4  # DashSwitch spriteName != "default": mirrorMode (dashSwitch_mirror sprite, mirror particles)
    if name == 'dashSwitchH': return (2 if b('leftSide') else 3) | (int(b('persistent')) << 2) | (int(b('allGates')) << 3) | mir
    if name == 'dashSwitchV': return (0 if b('ceiling') else 1) | (int(b('persistent')) << 2) | (int(b('allGates')) << 3) | mir
    if name == 'lockBlock': return {'wood': 0, 'temple_a': 1, 'temple_b': 2, 'moon': 3}.get(str(a.get('sprite', 'wood')), 0) | (int(b('stepMusicProgress')) << 2)  # LockBlock sprite id, bit 2 stepMusicProgress (Session.Audio.Music.Progress++ when the key is used); the unlock_sfx handle rides the tile string (STR_ATTRS)
    if name == 'templeCrackedBlock': return int(bool(a.get('persistent', False)))
    if name == 'tentacles': return {'close': 1, 'medium': 2, 'far': 3}.get(str(a.get('fear_distance', '')), 0) | ((int(a.get('slide_until', 0)) & 0x3F) << 2)  # ReflectionTentacles: fear_distance (close 16 / medium 40 / far 80), slide_until
    if name == 'gondola': return 0 if b('active', True) else 1  # Gondola: inCliffside = data.Bool("active", true); bit 0 = the inactive end-of-ride gondola
    if name == 'finalBoss': return (int(a.get('patternIndex', 0)) & 0xF) | (int(b('dialog')) << 4) | (int(b('startHit')) << 5) | (int(b('cameraLockY', True)) << 6)
    if name == 'finalBossMovingBlock': return int(a.get('nodeIndex', 0))
    if name == 'cassetteBlock': return int(a.get('index', 0)) | ({0.7: 1, 0.8: 2, 1.25: 3}.get(round(float(a.get('tempo', 1.0)), 2), 0) << 2)  # index (bits 0-1) | tempo code (bits 2-3: 1 = 0.7, 2 = 0.8, 3 = 1.25; Level.CassetteBlockTempo = the first block of the room with tempo != 1)
    if name == 'templeGate': return {'NearestSwitch': 0, 'CloseBehindPlayer': 1, 'CloseBehindPlayerAlways': 2, 'HoldingTheo': 3, 'TouchSwitches': 4, 'CloseBehindPlayerAndTheo': 5}.get(str(a.get('type', 'NearestSwitch')), 0)
    if name == 'moveBlock': return {'Left': 0, 'Right': 1, 'Up': 2, 'Down': 3}.get(str(a.get('direction', 'Left')), 0) | (int(b('canSteer', True)) << 2) | (int(b('fast')) << 3)
    if name == 'crushBlock': return {'both': 0, 'horizontal': 1, 'vertical': 2}.get(str(a.get('axes', 'both')).lower(), 0) | (int(b('chillout')) << 2)
    if name == 'SummitBackgroundManager': return int(b('intro_launch')) | (int(b('dark')) << 1) | ((int(a.get('index', 0)) + 1) << 2) | (int(b('ch9_ending')) << 12)
    if name == 'badelineBoost': return int(b('lockCamera', True)) | (int(b('canSkip')) << 1) | (int(b('finalCh9Boost')) << 2) | (int(b('finalCh9GoldenBoost')) << 3) | (int(b('finalCh9Dialog')) << 4)
    if name == 'heartGemDoor': return (int(a.get('requires', 0)) & 0x7F) | (int(b('startHidden')) << 7)  # HeartGemDoor.Requires (bits0-6), startHidden (bit 7); OpenDistance = |node.y - y| from nx/ny (32 without a node: nx/ny == x/y)
    if name == 'conditionBlock': return {'Key': 0, 'Button': 1, 'Strawberry': 2}.get(str(a.get('condition', 'Key')), 0)  # Level.ConditionBlockModes
    if name == 'coreMessage': return int(a.get('line', 0))  # CoreMessage: the line of Dialog app_ending
    if name == 'minitextboxTrigger': return {'OnPlayerEnter': 0, 'OnLevelStart': 1, 'OnTheoEnter': 2}.get(str(a.get('mode', 'OnPlayerEnter')), 0) | (int(b('only_once')) << 2) | ((int(a.get('death_count', -1)) + 1) << 3)  # mode, only_once, death_count + 1
    if name == 'towerviewer': return int(b('summit')) | (int(b('onlyY')) << 1)  # Lookout.summit / onlyY (nodes: tiles)
    if name == 'door': return 0 if str(a.get('type', 'wood')) == 'wood' else 1  # Door.cs: wood -> sprite "door"; any other type -> "<type>door" (only "metal" occurs)
    if name == 'summitgem': return int(a.get('gem', 0))  # SummitGem.GemID
    if name == 'summitcheckpoint': return int(a.get('number', 0))  # SummitCheckpoint.Number
    if name == 'coverupWall': return ord(str(a.get('tiletype', '3'))[0])  # CoverupWall fill tile char
    if name == 'noRefillTrigger': return int(b('state'))
    if name == 'oshiroTrigger': return 0 if b('state', True) else 1  # bit 0 = leave (port load inverts; state defaults to true)
    if name == 'spawnFacingTrigger': return 1 if str(a.get('facing', 'Right')).lower() == 'left' else 0
    if name == 'coreModeToggle': return int(b('onlyFire')) | (int(b('onlyIce')) << 1) | (int(b('persistent')) << 2)
    if name == 'wallBooster': return int(b('left')) | (int(b('notCoreMode')) << 1)
    if name == 'crumbleWallOnRumble': return int(b('persistent')) | (int(b('blendin')) << 1)  # CrumbleWallOnRumble: permanent, blendIn (tiletype default 'm')
    if name == 'floatySpaceBlock': return int(b('disableSpawnOffset'))  # FloatySpaceBlock: disableSpawnOffset (the tile type rides the .surf entity list, the group grid the tiles)
    if name == 'lightningBlock': return int(b('flipX')) | (int(b('flag')) << 1) | (int(b('music_session')) << 2) | ((int(a.get('music_progress', -1)) + 1) << 3)  # LightningBreakerBox: flipX, flag, music_session, music_progress + 1 (music handle = tiles)
    if name == 'blackGem': return int(b('fake')) | (int(b('removeCameraTriggers')) << 1)  # HeartGem: IsFake (the Farewell fake heart), removeCameraTriggers
    if name == 'blackholeStrength': return {'mild': 0, 'medium': 1, 'high': 2, 'wild': 3}.get(str(a.get('strength', 'Mild')).lower(), 0)  # BlackholeStrengthTrigger: BlackholeBG.Strengths (Mild default)
    if name == 'moonGlitchBackgroundTrigger': return {'short': 0, 'medium': 1, 'long': 2}.get(str(a.get('duration', 'Short')).lower(), 0) | (int(b('stay')) << 2) | ((0 if str(a.get('glitch', True)).lower() == 'false' else 1) << 3)  # MoonGlitchBackgroundTrigger: duration (Short default), stay, glitch (default true)
    if name == 'rumbleTrigger': return int(b('manualTrigger')) | (int(b('persistent')) << 1)  # RumbleTrigger (nodes 0 / 1: left / right bound)
    if name == 'glider': return int(b('bubble')) | (int(b('tutorial')) << 1)  # Glider(bubble, tutorial)
    if name == 'eyebomb': return int(b('right'))  # Puffer(faceRight)
    if name == 'flingBird': return int(b('waiting'))  # FlingBird(nodes, skippable = data.Bool("waiting")); nodes ride d.tiles (int32 pairs)
    if name == 'flingBirdIntro': return int(b('crashes'))  # FlingBirdIntro(crashes); nodes ride d.tiles
    if name == 'birdPath': return int(b('only_once')) | (int(b('onlyIfLeft')) << 1)  # BirdPath(onlyOnce, onlyIfLeft); speedMult * 1000 then the nodes ride d.tiles
    if name == 'moonCreature': return int(a.get('number', 1))  # MoonCreature spawn count
    if name == 'powerSourceNumber': return int(a.get('number', 1))  # PowerSourceNumber(index)
    if name == 'detachFollowersTrigger': return int(b('global', True))  # DetachStrawberryTrigger.Global (Target = nodes[0] = nx, ny)
    if name == 'lightning': return (int(round(float(a.get('moveTime', 0)) * 1000)) & 0x7FFF) | (0x8000 if b('perLevel') else 0)  # Lightning: moveTime in ms, perLevel (the node is nx/ny)
    if name == 'fireBall': return int(a.get('amount', 1)) | (int(b('notCoreMode')) << 8)
    if name == 'risingLava': return int(b('intro'))
    if name == 'refill': return b('twoDash') | b('oneUse') << 1
    if name == 'fallingBlock': return b('climbFall', True) | b('behind') << 1
    if name == 'dashBlock': return b('permanent', True) | b('canDash', True) << 1 | b('blendin') << 2
    if name in ('spring', 'wallSpringLeft', 'wallSpringRight'): return int(b('playerCanUse', True))
    if name == 'spinner': return int(b('attachToSolid'))
    if name == 'rotateSpinner': return int(b('clockwise'))
    if name == 'trackSpinner':
        return {'Slow': 0, 'Normal': 1, 'Fast': 2}.get(str(a.get('speed', 'Normal')), 1) | b('startCenter') << 2
    if name == 'cloud': return int(b('fragile'))
    if name == 'dreamBlock': return b('fastMoving') | b('oneUse') << 1
    if name == 'booster': return int(b('red')) | (int(b('ch9_hub_booster')) << 1)  # bit 0 red, bit 1 Booster.Ch9HubBooster (the Farewell hub exit: timeline_bubble_to_remembered sfx 2 s after an upward boost once every lock block is unlocked)
    if name == 'infiniteStar': return b('shielded') | b('singleUse') << 1
    if name == 'starJumpBlock': return int(b('sinks'))
    # decoration sweep
    if name == 'torch': return int(b('startLit'))
    if name == 'lamp': return int(b('broken'))  # bit0 broken (the image is 16px per half)
    if name == 'cliffside_flag': return int(a.get('index', 0))  # bits0-3: flag texture index 0..10
    if name == 'bigWaterfall': return 1 if str(a.get('layer', 'BG')).upper() == 'FG' else 0  # bit0 FG
    if name == 'wire': return int(b('above'))  # bit0: drawn above the player (depth -8500)
    if name == 'lightbeam':
        # bits0-1: ((rotation/90) mod 4); bit3: flag == badeline_connection (beam inert until the flag is set)
        rot = int(round(float(a.get('rotation', 0)) / 90.0))
        return ((rot % 4) + 4) % 4 | (8 if str(a.get('flag', '')) == 'badeline_connection' else 0)
    return 0

# ---------------------------------------------------------------- output
PLAYER_ANIMS = ['idle', 'idleA', 'idleB', 'idleC', 'lookUp', 'walk', 'push', 'runSlow', 'runFast',
                'runStumble', 'dash', 'slide', 'jumpSlow', 'jumpFast', 'tired', 'climb', 'duck',
                'flip', 'edge', 'edge_back', 'fallPose', 'death_h', 'startStarFly', 'starFly']

def frame_names(atlas, prefix):
    out = []
    i = 0
    while True:
        n = '%s%02d' % (prefix, i)
        if not atlas.has(n): break
        out.append(n); i += 1
    return out

# Decal.Added: Name = "decals/" + texture without extension / trailing digits, lower-cased without "decals/"; the cases the A / B / C maps use.
# kind 1 = Banner (MakeBanner: speed, amplitude, sliceSize, sliceSinIncrement, easeDown, offset, onlyIfWindy), 2 = MakeParallax(amount) with scale * 1.15 (summit clouds),
# 7 = 10-farewell/finalflag (AnimationSpeed 6; the image is drawn justified (0.5, 1) at Position + (0, h / 2) with the wiggle rotation),
# 6 = MakeMirror / MakeMirrorSpecialCase (frames = the mirrormasks/<name> atlas textures; params: mode 0 = shards (random offset per mask), 1 = keepOffsetsClose (one offset +- 2), 2 = crystal_reflection special case; [1] = 1: Decal scale.Y forced to 1),
# 3 = CoreSwapImage (hot, cold names), 4 = plain animation (textures.Count > 1: frame += AnimationSpeed 12 * dt), 5 = scale forced to (1, 1) (heart_bevel)
# 8 = CreateSmoke (offset x, offset y, inBG: a ParticleTypes.Chimney emitter; animated like 4 when it has several frames)
DECAL_BANNERS = {}
for _n in ('generic/grass_a', 'generic/grass_b', 'generic/grass_c', 'generic/grass_d'): DECAL_BANNERS[_n] = (2.0, 2.0, 1, 0.05, 0, -2.0, 0)
for _n in ('1-forsakencity/rags', '1-forsakencity/ragsb', '3-resort/curtain_side_a', '3-resort/curtain_side_d'): DECAL_BANNERS[_n] = (2.0, 3.5, 2, 0.05, 1, 0.0, 0)
for _n in ('4-cliffside/flower_a', '4-cliffside/flower_b', '4-cliffside/flower_c', '4-cliffside/flower_d'): DECAL_BANNERS[_n] = (2.0, 2.0, 1, 0.05, 0, 2.0, 1)
DECAL_CLOUDS = {'7-summit/cloud_' + x for x in ('a', 'b', 'bb', 'bc', 'bd', 'c', 'cb', 'cc', 'cd', 'ce', 'd', 'db', 'dc', 'dd', 'e', 'f', 'g', 'h', 'j', 'i')}
DECAL_CLOUDS |= {'10-farewell/clouds/cloud_' + x for x in ('a', 'b', 'bb', 'bc', 'bd', 'c', 'cb', 'cc', 'cd', 'ce', 'd', 'db', 'dc', 'dd', 'e', 'f', 'g', 'h', 'j', 'i')}  # the Farewell clouds: Depth -13001, MakeParallax(0.1), scale * 1.15
DECAL_CORE = {'9-core/ball_a': ('9-core/ball_a', '9-core/ball_a_ice'), '9-core/ball_a_ice': ('9-core/ball_a', '9-core/ball_a_ice'),
              '9-core/rock_e': ('9-core/rock_e', '9-core/rock_e_ice'), '9-core/rock_e_ice': ('9-core/rock_e', '9-core/rock_e_ice')}
DECAL_MIRROR = {'5-temple/' + n: 0 for n in ('bg_mirror_a', 'bg_mirror_b', 'bg_mirror_shard_a', 'bg_mirror_shard_b', 'bg_mirror_shard_c', 'bg_mirror_shard_d', 'bg_mirror_shard_e', 'bg_mirror_shard_f', 'bg_mirror_shard_g',
                'bg_mirror_shard_h', 'bg_mirror_shard_i', 'bg_mirror_shard_j', 'bg_mirror_shard_k', 'bg_mirror_shard_group_a', 'bg_mirror_shard_group_a_b', 'bg_mirror_shard_group_a_c', 'bg_mirror_shard_group_b',
                'bg_mirror_shard_group_c', 'bg_mirror_shard_group_d', 'bg_mirror_shard_group_e')}
DECAL_MIRROR['5-temple/bg_mirror_c'] = 1; DECAL_MIRROR['5-temple/statue_d'] = 1; DECAL_MIRROR['6-reflection/crystal_reflection'] = 2
def decal_fx(atlas, tex):
    """(kind, [7 params], [atlas frame names]) for a decal that is more than a static image, else None."""
    t = re.sub(r'\.png$', '', tex.replace(chr(92), '/'))
    name = re.sub(r'\d+$', '', 'decals/' + t)                 # Decal.Name
    low = name.lower().replace('decals/', '')
    frames = frame_names(atlas, name) or ([name] if atlas.has(name) else [])
    if not frames: return None
    if low in DECAL_MIRROR:
        mk = 'mirrormasks/' + low; mf = frame_names(atlas, mk) or ([mk] if atlas.has(mk) else [])
        if mf: return (6, [float(DECAL_MIRROR[low]), 1.0 if DECAL_MIRROR[low] == 0 else 0.0, 0, 0, 0, 0, 0], mf)
    if low == '0-prologue/house': return (8, [36.0, -28.0, 1.0, 0, 0, 0, 0], frames)   # Decal.CreateSmoke(offset (36, -28), inbg: true)
    if low == '3-resort/vent': return (8, [0.0, 0.0, 0.0, 0, 0, 0, 0], frames)          # Decal.CreateSmoke(Vector2.Zero, inbg: false)
    if low.startswith('10-farewell/creature_'): return (10, [-0.1, 0, 0, 0, 0, 0, 0], frames)   # Depth 10001, MakeParallax(-0.1), MakeFloaty
    if low in ('10-farewell/coral_', '10-farewell/coral_a', '10-farewell/coral_b', '10-farewell/coral_c', '10-farewell/coral_d') and len(frames) >= 13: return (11, [0] * 7, frames)  # MakeScaredAnimation
    if low in ('10-farewell/glitch_a_', '10-farewell/glitch_b_', '10-farewell/glitch_c') and len(frames) > 1: return (4, [1.0, 0, 0, 0, 0, 0, 0], frames)  # frame = Random.NextFloat(textures.Count)
    if low == '5-temple-dark/mosaic_b': return (9, [0.0, 5.0, 0.75, 16.0, 0, 0, 0], frames)  # Add(new BloomPoint((0, 5), 0.75, 16))
    if low == '10-farewell/finalflag': return (7, [6.0, 0, 0, 0, 0, 0, 0], frames)   # Decal: AnimationSpeed 6 + FinalFlagDecalImage (rotation by FinalFlagTrigger)
    if low in DECAL_BANNERS: return (1, list(DECAL_BANNERS[low]), frames)
    if low in DECAL_CLOUDS: return (2, [0.1, 1.15, 0, 0, 0, 0, 0], frames)
    if low in DECAL_CORE:
        hot, cold = DECAL_CORE[low]
        h = frame_names(atlas, 'decals/' + hot) or ['decals/' + hot]; c = frame_names(atlas, 'decals/' + cold) or ['decals/' + cold]
        if atlas.has(h[0]) and atlas.has(c[0]): return (3, [0] * 7, [h[0], c[0]])
        return None
    if low.startswith('9-core/heart_bevel_'): return (5, [0] * 7, frames[:1])
    if len(frames) > 1: return (4, [0] * 7, frames)
    return None

def decal_key(atlas, tex):
    base = 'decals/' + tex.replace(chr(92), '/')
    base = re.sub(r'\.png$', '', base)
    if atlas.has(base): return base
    if atlas.has(base + '00'): return base + '00'
    m = re.match(r'(.*?)(\d+)$', base)
    if m and atlas.has(m.group(1)): return m.group(1)
    return None

def wstr(f, s):
    b = s.encode('utf-8'); f.write(struct.pack('<B', len(b))); f.write(b)

# ---------------------------------------------------------------- stylegrounds (MapData.CreateBackdrops / ParseBackdrop)
# <map>.sty (tab separated text): the Style element of the map resolved the way ParseBackdrop reads it (a child attribute wins over its <apply>
# parent), plus the textures of its parallax layers packed into the map's own style pages (gfx/sty_<key>_<k>.t3x; loaded when the map starts,
# see source/render/styleground.cpp). An rgb `color` of a parallax layer is baked into its packed copy (the 3DS tint is a flat colour, not a modulate).
def style_attrs(el):
    d = {}
    for k, v in el['attr'].items():
        if isinstance(v, bool): v = 'true' if v else 'false'
        elif isinstance(v, float): v = ('%.6f' % v).rstrip('0').rstrip('.') or '0'
        d[k] = str(v).replace('\t', ' ').replace('\n', ' ')
    return d

def style_levels(m, text):
    names = [lv['attr']['name'][4:] if lv['attr']['name'].startswith('lvl_') else lv['attr']['name'] for lv in child(m, 'levels')['children']]
    out = []
    for t in text.split(','):
        if '*' in t:
            pat = re.compile('^' + re.escape(t).replace('\\*', '.*') + '$')
            out += [n for n in names if pat.match(n)]
        else: out.append(t)
    return ','.join(out)

STYLE_TYPE_TEXTURES = {'windsnow': ['particles/snow'], 'petals': ['particles/petal'], 'heatwave': ['mist'], 'northernlights': ['northernlights'],
                       'stars': ['bgs/02/stars/%s%02d' % (s, i) for s in 'abc' for i in range(4)]}
# Farewell's: Starfield (GetAtlasSubtextures("particles/starfield/")), Planets (GetAtlasSubtextures("bgs/10/" + size), size small|big), BlackholeBG ("bgs/10/blackhole/particle")
STYLE_TYPE_TEXTURES['starfield'] = ['particles/starfield/%02d' % i for i in range(4)]
STYLE_TYPE_TEXTURES['blackhole'] = ['bgs/10/blackhole/particle%02d' % i for i in range(6)] + ['objects/temple/portal/portal']   # + BlackholeBG.bgTexture
STYLE_PLANET_FRAMES = {'small': 7, 'big': 3}
def style_type_textures(name, a):
    name = name.lower()
    if name == 'planets':
        size = a.get('size', 'small')
        return ['bgs/10/%s%02d' % (size, i) for i in range(STYLE_PLANET_FRAMES.get(size, 0))]
    return STYLE_TYPE_TEXTURES.get(name, [])
STYLE_WRAP = {'northernlights'}   # drawn with LinearWrap: packed alone on a page of exactly its size (power of two), the GPU repeats the page
STYLE_EXTRA = {'4-GoldenRidge': ['bgs/04/bgCloudLoop', 'bgs/04/bgCloud']}
STY_PAGES = {}   # key -> number of pages already written
def export_style(content, mname, out, cache, gfx, atlases):
    m = read_map(os.path.join(content, 'Maps', mname + '.bin'))
    st = child(m, 'Style')
    lines = []; textures = {}   # sub name -> (image)
    bgcolor = '000000'
    recs = []
    if st:
        if 'color' in st['attr']: bgcolor = str(st['attr']['color'])
        def one(el, above):
            a = style_attrs(above) if above else {}
            a.update(style_attrs(el))
            for key in ('only', 'exclude'):
                if key in a: a[key] = style_levels(m, a[key])
            return el['name'], a
        for part in st['children']:
            side = 'B' if part['name'] == 'Backgrounds' else 'F' if part['name'] == 'Foregrounds' else None
            if side is None: continue
            for el in part['children']:
                if el['name'].lower() == 'apply':
                    for c in el['children']: recs.append((side,) + one(c, el))
                else: recs.append((side,) + one(el, None))
    for side, name, a in recs:   # textures the concrete backdrop classes draw
        for t in style_type_textures(name, a):
            src = atlases['gameplay'] if atlases['gameplay'].has(t) else atlases['misc']
            if t not in textures and src.has(t): textures[t] = src.get(t)
    for t in STYLE_EXTRA.get(mname, []):   # textures a cutscene adds to Level.Background at runtime (CS04_Gondola's clouds)
        if atlases['gameplay'].has(t): textures[t] = atlases['gameplay'].get(t)
        else: print('  style: extra texture %s missing' % t)
    # textures
    for side, name, a in recs:
        if name.lower() != 'parallax': continue
        tex = a['texture']; atl = a.get('atlas', 'game')
        src = atlases['gameplay'] if (atl == 'game' and atlases['gameplay'].has(tex)) else atlases['misc']
        if not src.has(tex): print('  style: texture %s missing' % tex); continue
        col = a.get('color', 'ffffff').lower().lstrip('#')
        if len(col) < 6: col = 'ffffff'   # Calc.HexToColor: '#' prefix skipped, fewer than 6 hex digits -> White
        sub = tex if col in ('ffffff', '') else '%s#%s' % (tex, col)
        if col not in ('ffffff', '', '000000'):
            # a texture whose opaque pixels are all white (Farewell's mist) tinted by a flat colour equals its tinted copy exactly: keep the one white image and draw it with a flat tint (Parallax.tintRGB), not one 600x600 copy per colour
            img0 = src.get(tex); op = img0[..., 3] > 0
            if op.any() and bool((img0[..., :3][op] == 255).all()): sub = tex; a['_tint'] = col[:6]
        if sub not in textures:
            img = src.get(tex)
            if col not in ('ffffff', '') and '_tint' not in a:
                rgb = [int(col[i:i + 2], 16) for i in (0, 2, 4)]
                img = img.copy(); img[..., :3] = (img[..., :3].astype(np.uint16) * np.array(rgb, np.uint16) // 255).astype(np.uint8)
            textures[sub] = img
        a['_sub'] = sub; a['color'] = 'ffffff'
        if bool((textures[sub][..., 3] == 255).all()): a['_opaque'] = '1'   # every pixel of the frame opaque: the game may leave out the layers under it (styleground.h Parallax::coversScreen)
    key = 'none'; subs = []
    if textures:
        key = '%08x' % (zlib.crc32('|'.join(sorted(textures)).encode()) & 0xFFFFFFFF)
        wraps = {t: textures.pop(t) for t in sorted(textures) if t in STYLE_WRAP}
        sp = Packer(); sp.TRIM = ('',)
        for n in sorted(textures): sp.add(n, textures[n])
        if textures: sp.finalize()
        subs = list(sp.subs)
        pages = []   # (the rows stored in the t3x, the full 1024x1024 buffer the host reads)
        for i, pg in enumerate(sp.pages):
            used = max([y + h for (_, p, x, y, w, h, *_r) in subs if p == i] + [1]); H = 64
            while H < used: H *= 2
            pages.append((pg[:H], pg))
        for t, img in wraps.items():   # a wrap texture owns a page of exactly its size
            h, w = img.shape[:2]; assert (w & (w - 1)) == 0 and (h & (h - 1)) == 0, t
            full = np.zeros((1024, 1024, 4), np.uint8); full[:h, :w] = img
            subs.append((t, len(pages), 0, 0, w, h, 0, 0, w, h)); pages.append((img, full))
        if key not in STY_PAGES:
            STY_PAGES[key] = len(pages)
            for i, (rows, full) in enumerate(pages):
                Image.fromarray(rows, 'RGBA').save(os.path.join(gfx, 'sty_%s_%d.png' % (key, i)))
                open(os.path.join(gfx, 'sty_%s_%d.t3s' % (key, i)), 'w').write('-f rgba8888 -z auto\nsty_%s_%d.png\n' % (key, i))
                open(os.path.join(cache, 'sty_%s_%d.rgba' % (key, i)), 'wb').write(full.tobytes())
    with open(os.path.join(out, mname + '.sty'), 'w') as f:
        f.write('CSTY\t1\n')
        f.write('C\t%s\n' % bgcolor)
        f.write('P\t%s\t%d\n' % (key, STY_PAGES.get(key, 0)))
        for (name, pg, x, y, w, h, tx, ty, fw, fh) in subs:
            f.write('T\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n' % (name, pg, x, y, w, h, tx, ty, fw, fh))
        for side, name, a in recs:
            f.write('%s\t%s\t%s\n' % (side, name, '\t'.join('%s=%s' % (k, v) for k, v in sorted(a.items()))))
    print('  style: %d layers, %d textures, pages %s' % (len(recs), len(textures), key))

# ---------------------------------------------------------------- page residency by area
# The 3DS linear heap cannot hold the whole gameplay atlas next to a map's style pages, so gameplay-only atlas pages are loaded per area (main_3ds.cpp plat_pages_area): the images are packed into
# pages by the set of areas that need them (Packer.mask_of). The need comes from the map data (tilesets, decals: images added while a map is converted) and from the code of the entity types
# the map contains (tools/page_deps.d/entity_assets.txt, generated by tools/page_deps.py from source/*.inc). A miss is not fatal: the loader loads a page on demand.
AREA_OVERRIDES = [('ex/', (7, 8)), ('wd/', (10,)), ('pt/credits', (7,)), ('pt/final', (8,)),
                  # sprites whose frames the case fix (sprite_bank.names_for) brought into the bank: the bumper pinball (Reflection, Core), Farewell's breaker box / FlingBird poses / fake heart, the temple gates (Mirror Temple, Summit, Farewell), the Badeline boosts
                  ('objects/Bumper/', (6, 9)), ('objects/breakerBox/', (10,)), ('characters/bird/Hurt', (10,)), ('characters/bird/Throw', (10,)), ('characters/bird/Recover', (10,)), ('characters/bird/Hold', (10,)),
                  ('characters/bird/HoverStressed', (10,)), ('objects/door/TempleDoor', (5, 7, 10)), ('objects/badelineboost/', (6, 7, 9, 10)), ('collectables/heartGem/3/', (10,)), ('characters/monsters/Shockwave', (5,))]   # credits / title extras (Summit credits flight, Epilogue), the WaveDash presentation (Farewell), the CS07 credits polaroids (credits_flight.inc), the Epilogue ending pictures (endings.inc e8)
def map_area(mname):
    m = re.match(r'(\d+)', mname)
    if m: return int(m.group(1))
    return 10 if mname == 'LostLevels' else None
def map_entity_names(path):
    names = set()
    for room in child(read_map(path), 'levels')['children']:
        for sec in ('entities', 'triggers'):
            s_ = child(room, sec)
            for e in (s_['children'] if s_ else []): names.add(e['name'])
    return names
# Per-room residency (maps that do not fit the linear heap): art that tools/page_deps.py attributes to a whole area because a cutscene / mechanic of the area draws it, but that is only
# on screen where the entity that triggers it exists. area -> ((image prefix, {entity names}), ...). An image no entry matches stays resident for the whole map.
ROOM_TIES = {7: (('cutscenes/payphone/', {'payphone'}), ('objects/door/trap', {'trapdoor'}), ('scenery/bridge_fixed', {'bridgeFixed'}), ('scenery/summitcheckpoints/', {'summitcheckpoint'}),
                 ('collectables/summitgems/', {'summitgem', 'summitGemManager'}), ('characters/oshiro/', {'creditsTrigger'}),
                 ('ex/', {'creditsTrigger'}), ('pt/credits', {'creditsTrigger'}), ('scenery/summitclouds/', {'summitcloud'})),
              10: (('wd/', {'wavedashmachine', 'playbackBillboard', 'playbackTutorial'}),)}
def map_room_entity_names(path):
    out = []
    for room in child(read_map(path), 'levels')['children']:
        names = set()
        for sec in ('entities', 'triggers'):
            s_ = child(room, sec)
            for e in (s_['children'] if s_ else []): names.add(e['name'])
        out.append(names)
    return out
def attribute_entities(pk, area_ents, room_ents=None):
    room_ents_ = room_ents or {}
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'page_deps.d', 'entity_assets.txt')
    if not os.path.exists(p): return
    U = set(); per = {}; files = []
    for line in open(p):
        if not line.strip() or line.startswith('#'): continue
        t = line.split()
        if t[0] == 'U': U.update(t[1:])
        elif t[0] == 'F': files.append(([int(x) for x in t[1].split(',')], t[2:]))
        else: per[t[0]] = t[1:]
    names = sorted(pk.index)
    def expand(tok):
        kind, v = tok[:2], tok[2:]
        if kind == 'S:': return pk.sprite_frames.get(v, ())
        if v.endswith('/'): return [n for n in names if n.startswith(v)]
        if '%' in v:
            rx = re.compile('^' + re.sub(r'%0?\d*d', r'\\d+', re.escape(v).replace('\\%', '%')) + '$')
            return [n for n in names if rx.match(n)]
        return [v] if v in pk.index else []
    for tok in U: pk.force_all.update(expand(tok))
    def whole_in_areas(img, areas_):   # code that runs anywhere in these areas: needed map-wide in every map of them ...
        for mp in pk.MAP_ORDER:
            if map_area(mp) not in areas_: continue
            ties = next((t for pre, t in ROOM_TIES.get(map_area(mp), ()) if img.startswith(pre)), None)
            if ties is not None and mp in room_ents_:   # ... except art of a cutscene / object that only exists where its entity is: needed in the rooms that hold that entity
                pk.room_use.setdefault(img, {}).setdefault(mp, set())
                for ri, nms in enumerate(room_ents_[mp]):
                    if nms & ties: pk.note_room(img, mp, ri)
            else: pk.note_room(img, mp, None)
    for areas_, toks in files:   # area-specific non-entity code (cutscenes ...)
        for tok in toks:
            for img in expand(tok): pk.used.setdefault(img, set()).update(areas_); whole_in_areas(img, areas_)
    for area, ents in area_ents.items():
        for nm in ents:
            for tok in per.get(nm, ()):
                for img in expand(tok): pk.used.setdefault(img, set()).add(area)
    for mname, rooms in (room_ents or {}).items():   # an entity's art is needed in the rooms that hold it (per-room residency)
        for ri, nms in enumerate(rooms):
            for nm in nms:
                for tok in per.get(nm, ()):
                    for img in expand(tok): pk.note_room(img, mname, ri)
    for prefix, areas in AREA_OVERRIDES:
        for n in names:
            if n.startswith(prefix): pk.used[n] = set(areas); pk.force_all.discard(n); pk.room_use[n] = {}; whole_in_areas(n, set(areas))
    # the crystal outline sprites are drawn exactly where their crystal frame is: same areas, same rooms, same forced residency
    for col, f, k, src, name in crystal_outline_names():
        if name not in pk.index or src not in pk.index: continue
        if src in pk.used: pk.used[name] = set(pk.used[src])
        if src in pk.force_all: pk.force_all.add(name)
        if src in pk.room_use: pk.room_use[name] = {m: (None if r is None else set(r)) for m, r in pk.room_use[src].items()}
    # the dust creature parts (base / overlay / centre / eyes) are drawn together, node by node (base then overlay, alternating): they share one residency set so they pack onto one atlas page
    # instead of alternating between two pages (a page switch = a flushed batch per node: 172 x 2 per frame in the Celestial Resort B-side room 08)
    dust = [n for n in names if n.startswith('danger/dustcreature/')]
    if dust:
        du = set().union(*[pk.used.get(n, set()) for n in dust])
        if any(n in pk.force_all or not pk.used.get(n) for n in dust): pk.force_all.update(dust)   # one of them is resident always (forced, or no area attributed = all): all of them are
        for n in dust: pk.used[n] = set(du)
        rm = {}
        for n in dust:
            for m, r in pk.room_use.get(n, {}).items():
                if r is None or rm.get(m, 0) is None: rm[m] = None
                else: rm.setdefault(m, set()).update(r)
        for n in dust: pk.room_use[n] = {m: (None if r is None else set(r)) for m, r in rm.items()}

CRYSTAL_OUTLINE_COLORS = ('blue', 'red', 'purple', 'white')
def crystal_outline(img, qx, qy):
    """The black border of one 14x14 quarter of a crystal spinner frame (source/entities/spinners.cpp pass 0): the quarter drawn in black at the four offsets (0,-1) (0,1) (-1,0) (1,0).
    The crystal art has only alpha 0 / 255, so those four opaque black draws cover exactly the union of the four shifted masks: one 16x16 black sprite (origin = quarter - 1 px) replaces 4 draws.
    The centre (offset 0) is not included, as in the game (the coloured image is drawn on top of it anyway)."""
    h, w = img.shape[:2]
    reg = np.zeros((14, 14), dtype=bool)
    for y in range(14):
        for x in range(14):
            sy, sx = qy + y, qx + x
            if sy < h and sx < w: reg[y, x] = img[sy, sx, 3] == 255
    out = np.zeros((16, 16, 4), dtype=np.uint8)
    for ox, oy in ((0, -1), (0, 1), (-1, 0), (1, 0)):
        for y in range(14):
            for x in range(14):
                if reg[y, x]: out[y + oy + 1, x + ox + 1, 3] = 255   # black: rgb stays 0
    return out
def crystal_outline_names():
    for col in CRYSTAL_OUTLINE_COLORS:
        for f in range(4):
            for k in range(4): yield col, f, k, 'danger/crystal/fg_%s%02d' % (col, f), 'danger/crystal/o_%s%02d_%d' % (col, f, k)
def add_crystal_outlines(atlas, pk):
    qxy = ((0, 0), (10, 0), (10, 10), (0, 10))
    for col, f, k, src, name in crystal_outline_names():
        if not atlas.has(src): continue
        img = atlas.get(src)
        if img.shape[:2] != (24, 24): continue
        if not set(np.unique(img[:, :, 3])) <= {0, 255}: continue    # only an exact (binary alpha) frame gets a pre-merged outline; the game falls back to the four draws without it
        pk.add(name, crystal_outline(img, *qxy[k]))
def main():
    content, out = sys.argv[1], sys.argv[2]
    maps = sys.argv[3:] or ['1-ForsakenCity']
    cache = os.path.join(os.path.dirname(os.path.abspath(out)), 'cache')
    os.makedirs(out, exist_ok=True); os.makedirs(cache, exist_ok=True)
    atlas = Atlas(content, cache)
    fg_auto = Autotiler(os.path.join(content, 'Graphics', 'ForegroundTiles.xml'))
    bg_auto = Autotiler(os.path.join(content, 'Graphics', 'BackgroundTiles.xml'))
    pk = Packer()
    tile_cols = {}

    def add_tex(name):
        img = atlas.get(name)
        if name.startswith('tilesets/'): tile_cols[name] = img.shape[1] // 8
        return pk.add(name, img)

    # player first (always needed)
    anims = []
    for a in PLAYER_ANIMS:
        frames = [add_tex(n) for n in frame_names(atlas, 'characters/player/' + a)]
        if not frames and atlas.has('characters/player/' + a):
            frames = [add_tex('characters/player/' + a)]  # single-frame entries without an index suffix (vanilla 'duck')
        anims.append((a, frames))
    for a in PLAYER_ANIMS:   # Sprites.xml player_no_backpack (Session.Inventory.Backpack == false: Prologue, Summit, Epilogue, Farewell)
        nf = [add_tex(n) for n in frame_names(atlas, 'characters/player_no_backpack/' + a)]
        if not nf and atlas.has('characters/player_no_backpack/' + a): nf = [add_tex('characters/player_no_backpack/' + a)]
        if nf: anims.append(('nb/' + a, nf))
    for a in PLAYER_ANIMS:   # Sprites.xml player_badeline (copy of player, path characters/player_badeline/): Assists.PlayAsBadeline -> PlayerSpriteMode.MadelineAsBadeline
        bf = [add_tex(n) for n in frame_names(atlas, 'characters/player_badeline/' + a)]
        if not bf and atlas.has('characters/player_badeline/' + a): bf = [add_tex('characters/player_badeline/' + a)]
        if bf: anims.append(('bd/' + a, bf))
    add_tex('characters/player/hair00')
    bangs = [add_tex(n) for n in frame_names(atlas, 'characters/player/bangs')]
    for t in ENT_TEXTURES:
        if atlas.has(t): add_tex(t)
    add_crystal_outlines(atlas, pk)
    # summit sweep: clouds, gems (+ managers' bg), checkpoint signs, the fixed bridge, checkpoint confetti, the payphone's lamp blink
    for t in sorted(atlas.meta):
        if t.startswith(('scenery/summitclouds/', 'collectables/summitgems/', 'scenery/summitcheckpoints/')) or t in ('scenery/bridge_fixed', 'particles/confetti', 'cutscenes/payphone/blink'):
            add_tex(t)
    # decoration sweep textures (torches, lamps, lanterns, temple eyes, flags, debris, light beam)
    DECO_TEXTURES = ['scenery/lamp', 'objects/hanginglamp', 'util/lightbeam', 'scenery/debris',
                     'objects/resortLantern/holder', 'objects/resortLantern/lantern00',
                     'objects/resortLantern/lantern01', 'objects/resortLantern/lantern02',
                     'scenery/temple/eye/bg_eye', 'scenery/temple/eye/fg_eye',
                     'scenery/temple/eye/bg_pupil', 'scenery/temple/eye/fg_pupil']
    DECO_TEXTURES += ['scenery/temple/eye/%s_lid%02d' % (s, i) for s in ('bg', 'fg') for i in range(4)]
    DECO_TEXTURES += ['scenery/cliffside/flag%02d' % i for i in range(11)]
    DECO_TEXTURES += ['scenery/fgdebris/rock_a%02d' % i for i in range(3)]
    DECO_TEXTURES += ['scenery/fgdebris/rock_b%02d' % i for i in range(2)]
    DECO_TEXTURES += ['objects/reflectionHeart/statue', 'objects/reflectionHeart/gem']
    DECO_TEXTURES += ['objects/reflectionHeart/hint%02d' % i for i in range(4)]
    DECO_TEXTURES += ['objects/reflectionHeart/torch%02d' % i for i in range(7)]
    for t in DECO_TEXTURES:
        if atlas.has(t): add_tex(t)
    # prologue set pieces: Bridge/BridgeTile, IntroCar (+ pavement, barrier), Hahaha's laugh frames
    for t in ('scenery/bridge', 'scenery/car/body', 'scenery/car/wheels', 'scenery/car/pavement', 'scenery/car/barrier'):
        if atlas.has(t): add_tex(t)
    for t in frame_names(atlas, 'characters/oldlady/ha'):
        add_tex(t)
    # transposed light beam for the vertical (rotation 0/-180) beams: the port cannot rotate sprites
    if atlas.has('util/lightbeam'):
        pk.add('deco/lightbeam_v', np.ascontiguousarray(atlas.get('util/lightbeam').transpose(1, 0, 2)))
    add_portraits(pk, content, cache, out)
    add_cs_images(pk, content, cache)
    from extra_tex import add_extra; add_extra(pk, content, cache)   # tools/tex_ids.d/*.txt: extra atlas images for the cutscene / Farewell ports (cs_e, fw_entities, fw_playback, fw_heart); the call had been lost, so none of them were packed
    # Gameplay-atlas textures the cutscene ports draw: tools/cs_textures.d/*.txt, one name per line (a trailing * adds every NN-numbered frame of that prefix)
    cd = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cs_textures.d')
    if os.path.isdir(cd):
        for fn in sorted(os.listdir(cd)):
            for line in open(os.path.join(cd, fn)):
                t = line.split('#')[0].strip()
                if not t: continue
                names = frame_names(atlas, t[:-1]) if t.endswith('*') else [t]
                for nm in names:
                    if atlas.has(nm): add_tex(nm)
                    else: print('cs_textures.d: missing', nm)
    sprite_ids = ['player', 'badeline', 'granny', 'theo', 'theo_crystal', 'oshiro', 'bird', 'campfire', 'payphone', 'torch', 'litTorch', 'flutterBird']
    sd = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sprite_ids.d')   # one file per port file: whitespace separated Sprites.xml ids
    if os.path.isdir(sd):
        for fn in sorted(os.listdir(sd)):
            for sid in open(os.path.join(sd, fn)).read().split():
                if sid not in sprite_ids: sprite_ids.append(sid)
    add_sprites(pk, atlas, content, sprite_ids, out)
    for d in ('up', 'down', 'left', 'right'):
        if atlas.has('danger/spikes/default_%s00' % d): add_tex('danger/spikes/default_%s00' % d)
    for ty in ('cliffside', 'outline', 'reflection'):  # AreaData.Spike (ch4 cliffside, ch6 reflection, ch7 outline) / the "cliffside" override: every frame Spikes.Added chooses from
        for d in ('up', 'down', 'left', 'right'):
            for i in range(8):
                if atlas.has('danger/spikes/%s_%s%02d' % (ty, d, i)): add_tex('danger/spikes/%s_%s%02d' % (ty, d, i))

    area_ents = {}; room_ents = {}
    for mname in maps:
        m = build_map(os.path.join(content, 'Maps', mname + '.bin'), fg_auto, bg_auto)
        pk.cur_area = map_area(mname); pk.cur_map = mname; pk.cur_room = None; pk.maps_done.add(mname)
        room_ents[mname] = map_room_entity_names(os.path.join(content, 'Maps', mname + '.bin'))
        if pk.cur_area is not None: area_ents.setdefault(pk.cur_area, set()).update(map_entity_names(os.path.join(content, 'Maps', mname + '.bin')))
        print('%s: %d rooms, %dx%d tiles, fg %d bg %d' % (mname, len(m['levels']), m['W'], m['H'], len(m['fg']), len(m['bg'])))
        # tile table
        table = {}; tlist = []
        def tid(v):
            path, a, *b = v
            if path not in pk.index: add_tex(path)
            else: pk.touch(path)   # a tileset packed by an earlier map: this map's area needs its page too
            if isinstance(a, tuple):
                i = a[1]; cols = tile_cols[path]; tx, ty = i % cols, i // cols
            else:
                tx, ty = a, b[0]
            key = (pk.index[path], tx, ty)
            if key not in table: table[key] = len(tlist); tlist.append(key)
            return table[key]
        W, H = m['W'], m['H']
        fg = np.full(W * H, 0xFFFF, np.uint16); bg = np.full(W * H, 0xFFFF, np.uint16)
        rot = {}   # grid tile -> room index (a tile outside every room is never on screen: -1, no residency note)
        for ri, L in enumerate(m['levels']):
            rx, ry, rw, rh = L['x'] // 8 - m['TX'], L['y'] // 8 - m['TY'], L['w'] // 8, -(-L['h'] // 8)
            for yy in range(max(ry, 0), min(ry + rh, H)):
                for xx in range(max(rx, 0), min(rx + rw, W)): rot.setdefault((xx, yy), ri)
        for (x, y), v in m['fg'].items(): pk.cur_room = rot.get((x, y), -1); fg[y * W + x] = tid(v)
        for (x, y), v in m['bg'].items(): pk.cur_room = rot.get((x, y), -1); bg[y * W + x] = tid(v)
        pk.cur_room = None
        sol = np.array([[0 if c in '0\0' else 1 for c in row] for row in m['sol']], np.uint8).reshape(-1)
        # audio: SurfaceIndex.TileToIndex per solid tile (sidecar <map>.surf, see source/audio/audio.cpp), and the tile type of tile-box entities
        surf = np.array([[TILE_SURFACE.get(c, 0) for c in row] for row in m['sol']], np.uint8).reshape(-1)
        ent_tt = []
        for ri_, L in enumerate(m['levels']):
            pk.cur_room = ri_
            recs = []
            # FloatySpaceBlock groups (AddToGroupAndFindChildren): same-tiletype blocks that touch (1 px expanded rects), also joined through JumpThrus; one tile grid per group
            floaty = {}
            fl = [(i, e) for i, e in enumerate(L['ents']) if e[0] == 'floatySpaceBlock']
            if fl:
                jt = [(i, e) for i, e in enumerate(L['ents']) if e[0] == 'jumpThru']
                def rect(e): return (e[1], e[2], int(e[3].get('width', 0)), int(e[3].get('height', 0)))
                def hit(r1, r2): return r1[0] < r2[0] + r2[2] and r1[0] + r1[2] > r2[0] and r1[1] < r2[1] + r2[3] and r1[1] + r1[3] > r2[1]
                def exp_h(r): return (r[0] - 1, r[1], r[2] + 2, r[3])
                def exp_v(r): return (r[0], r[1] - 1, r[2], r[3] + 2)
                tt_of = lambda e: str(e[3].get('tiletype', '3'))[0]
                parent = {i: i for i, _ in fl}
                def find(i):
                    while parent[i] != i: parent[i] = parent[parent[i]]; i = parent[i]
                    return i
                for i, e in fl:
                    for j, f in fl:
                        if j > i and tt_of(e) == tt_of(f) and (hit(exp_h(rect(e)), rect(f)) or hit(exp_v(rect(e)), rect(f))): parent[find(j)] = find(i)
                for ji, je in jt:   # a JumpThru touching two blocks of one type joins them
                    touching = [i for i, e in fl if hit(exp_h(rect(je)), rect(e)) or hit(exp_h(rect(e)), rect(je)) or hit(exp_v(rect(e)), rect(je))]
                    for k in touching[1:]:
                        if tt_of(fl[[q for q, _ in fl].index(touching[0])][1]) == tt_of(fl[[q for q, _ in fl].index(k)][1]): parent[find(k)] = find(touching[0])
                groups = {}
                for i, e in fl: groups.setdefault(find(i), []).append((i, e))
                for gid, (root, members) in enumerate(sorted(groups.items())):
                    x0 = min(e[1] for _, e in members); y0 = min(e[2] for _, e in members)
                    x1 = max(e[1] + int(e[3].get('width', 0)) for _, e in members); y1 = max(e[2] + int(e[3].get('height', 0)) for _, e in members)
                    gw, gh = (x1 - x0) // 8 + 1, (y1 - y0) // 8 + 1
                    grid = [['0'] * gw for _ in range(gh)]
                    for _, e in members:
                        for yy in range(int(e[3].get('height', 0)) // 8):
                            for xx in range(int(e[3].get('width', 0)) // 8): grid[(e[2] - y0) // 8 + yy][(e[1] - x0) // 8 + xx] = tt_of(e)
                    ov = fg_auto.generate(grid, gw, gh, [], False, random.Random(x0 * 31 + y0), edges_extend=False)
                    for i, e in members:
                        mw, mh = int(e[3].get('width', 0)) // 8, int(e[3].get('height', 0)) // 8; ox, oy = (e[1] - x0) // 8, (e[2] - y0) // 8
                        floaty[i] = [tid(ov[(ox + xx, oy + yy)]) if (ox + xx, oy + yy) in ov else 0xFFFF for yy in range(mh) for xx in range(mw)] + [gid]
            # objtiles (Level.cs ~1690): every cell != -1 goes through TileInterceptor.TileCheck: the last interceptor entity whose hitbox holds (cell + 4, 4) wins unless a HighPriority one (DashBlock,
            # CrumbleWallOnRumble) also holds it; no interceptor = the cell is dropped. The scenery tile (tilesets/scenery, index v) replaces that entity's cell.
            ot_assign = {}
            if L.get('objtiles'):
                ICPT = {'fallingBlock': False, 'dashBlock': True, 'fakeWall': False, 'exitBlock': False, 'conditionBlock': False, 'coverupWall': False, 'crumbleWallOnRumble': True}
                gw, gh = L['tb'][2], L['tb'][3]
                for l_, line in enumerate(NL.split(L['objtiles'])):
                    if l_ >= gh: break
                    for k_, vv in enumerate(line.split(',')):
                        if k_ >= gw or not vv.strip() or int(vv) == -1: continue
                        px, py = L['x'] + k_ * 8 + 4, L['y'] + l_ * 8 + 4
                        pick = None
                        for ei2 in range(len(L['ents']) - 1, -1, -1):
                            nm2, x2, y2, a2, _n2 = L['ents'][ei2]
                            if nm2 not in ICPT: continue
                            if x2 <= px < x2 + int(a2.get('width', 0)) and y2 <= py < y2 + int(a2.get('height', 0)):
                                if pick is None or ICPT[nm2]: pick = ei2
                                if ICPT[nm2]: break
                        if pick is not None: ot_assign.setdefault(pick, []).append((L['x'] + k_ * 8, L['y'] + l_ * 8, int(vv)))
            for ei, (name, x, y, a, nodes) in enumerate(L['ents']):
                w = int(a.get('width', 0)); h = int(a.get('height', 0))
                nx, ny = nodes[0] if nodes else (x, y)
                tiles = []
                if name == 'fireBall': w, h = int(round(float(a.get('offset', 0)) * 1000)), int(round(float(a.get('speed', 1.0)) * 1000))
                if name == 'finalBoss': w = int(round(float(a.get('cameraPastY', 120.0)) * 10.0))  # CameraYPastMax * 10 (C++ divides by 10)
                if name in ('rumbleTrigger', 'csNpc', 'clutterNpc', 'seeker', 'badelineBoost', 'fireBall', 'reflectionHeartStatue', 'finalBoss', 'bridge', 'tentacles', 'seekerStatue', 'towerviewer', 'cassette', 'strawberry'): tiles = [v & 0xFFFF for nd in nodes for v in nd]  # every node as (x, y) int16 pairs (finalBoss retreat path)
                if name in ('flingBird', 'flingBirdIntro'): tiles = [v for nd in nodes for xy in nd[:2] for v in (xy & 0xFFFF, (xy >> 16) & 0xFFFF)]  # nodes as (x, y) int32 pairs (4 x u16 each)
                if name == 'playbackTutorial': tiles = [ord(ch) for ch in str(a.get('tutorial', ''))] + [0] + [v for xx in [x] + [nd[0] for nd in nodes] for v in (xx & 0xFFFF, (xx >> 16) & 0xFFFF)]  # PlayerPlayback: tutorial name, 0, then x (int32 as 2 x u16) of the entity and of every node (rangeMinX / rangeMaxX)
                if name == 'bird': tiles = [v for nd in nodes for xy in nd[:2] for v in (xy & 0xFFFF, (xy >> 16) & 0xFFFF)]  # BirdNPC.nodes (MoveToNodes) as (x, y) int32 pairs
                if name == 'birdPath': tiles = [int(round(float(a.get('speedMult', 1.0)) * 1000))] + [v for nd in nodes for xy in nd[:2] for v in (xy & 0xFFFF, (xy >> 16) & 0xFFFF)]
                if name == 'powerSourceNumber': tiles = [ord(ch) for ch in str(a.get('keys', ''))] + [0] + [ord(ch) for ch in str(a.get('strawberries', ''))]  # GotCollectables: keys, 0, strawberries
                if name == 'lightningBlock': tiles = [ord(ch) for ch in str(a.get('music', ''))]  # the music handle chars
                if name == 'rumbleTrigger': tiles = [v for nd in nodes[:2] for xy in nd[:2] for v in (xy & 0xFFFF, (xy >> 16) & 0xFFFF)]  # RumbleTrigger: nodes 0 / 1 as (x, y) int32 pairs (world x exceeds int16 in Farewell)
                if name == 'cameraTargetTrigger': tiles = f32bits(a.get('lerpStrength', 0)) + [ord(ch) for ch in str(a.get('deleteFlag', ''))]  # CameraTargetTrigger: LerpStrength (float32 as 2 x u16), DeleteFlag chars; Target = nodes[0] (nx, ny)
                if name == 'cameraAdvanceTargetTrigger': tiles = f32bits(a.get('lerpStrengthX', 0)) + f32bits(a.get('lerpStrengthY', 0))  # CameraAdvanceTargetTrigger.LerpStrength.X / .Y
                if name == 'lightFadeTrigger': tiles = f32bits(a.get('lightAddFrom', 0)) + f32bits(a.get('lightAddTo', 0))  # LightFadeTrigger.LightAddFrom / LightAddTo (float32 as 2 x u16 each)
                if name == 'bloomFadeTrigger': tiles = f32bits(a.get('bloomAddFrom', 0)) + f32bits(a.get('bloomAddTo', 0))  # BloomFadeTrigger.BloomAddFrom / BloomAddTo
                if name == 'cameraOffsetTrigger': tiles = f32bits(a.get('cameraX', 0)) + f32bits(a.get('cameraY', 0))  # CameraOffsetTrigger: raw cameraX / cameraY (C++ multiplies by 48 / 32)
                if name in STR_ATTRS: tiles = [ord(ch) for ch in str(a.get(STR_ATTRS[name], ''))]  # key attribute chars (C++: entString)
                if name == 'birdForsakenCityGem': tiles = [v & 0xFFFF for nd in nodes[1:] for v in nd]  # gem spawn (nodes[0] rides d.nx/ny as the bird-fly point)
                if name == 'cobweb': tiles = [v & 0xFFFF for nd in nodes[1:] for v in nd]  # offshoot anchors (nodes[0] is the far anchor)
                if name == 'SummitBackgroundManager': tiles = [ord(ch) for ch in str(a.get('cutscene', ''))]  # cutscene key chars
                if name == 'summitGemManager': tiles = [v & 0xFFFF for nd in nodes for v in nd]  # every node (the six gem slots) as (x, y) int16 pairs
                if (name == 'coverupWall' or (name == 'crumbleWallOnRumble' and a.get('blendin', False))) and w >= 8 and h >= 8:  # Autotiler.GenerateOverlay: the box forced solid over the real solids' neighbourhood
                    tt = str(a.get('tiletype', 'm' if name == 'crumbleWallOnRumble' else '3'))[0]
                    if name == 'crumbleWallOnRumble': ent_tt.append((x, y, ord(tt)))
                    tx0, ty0, tw0, th0 = x // 8 - m['TX'], y // 8 - m['TY'], w // 8, h // 8
                    wx0, wy0 = max(tx0 - 2, 0), max(ty0 - 2, 0)
                    wx1, wy1 = min(tx0 + tw0 + 2, m['W']), min(ty0 + th0 + 2, m['H'])
                    win = [[m['sol'][yy][xx] for xx in range(wx0, wx1)] for yy in range(wy0, wy1)]
                    for yy in range(ty0, ty0 + th0):
                        for xx in range(tx0, tx0 + tw0): win[yy - wy0][xx - wx0] = tt
                    wb = [(bx - wx0, by - wy0, bw, bh) for (bx, by, bw, bh) in m['bounds']]
                    ov = fg_auto.generate(win, wx1 - wx0, wy1 - wy0, wb, True, random.Random(x * 31 + y))
                    tiles = [tid(ov[(i + tx0 - wx0, j + ty0 - wy0)]) if (i + tx0 - wx0, j + ty0 - wy0) in ov else 0xFFFF for j in range(th0) for i in range(tw0)]
                if name in ('fallingBlock', 'dashBlock', 'fakeWall', 'exitBlock', 'introCrusher', 'conditionBlock') or (name == 'crumbleWallOnRumble' and not a.get('blendin', False)):
                    tt = str(a.get('tiletype', a.get('tileType', 'm' if name == 'crumbleWallOnRumble' else '3')))[0]
                    ent_tt.append((x, y, ord(tt)))
                    bx = fg_auto.box(tt, w // 8, h // 8, random.Random(x * 31 + y))
                    tiles = [tid(bx[(i, j)]) if (i, j) in bx else 0xFFFF for j in range(h // 8) for i in range(w // 8)]
                if name == 'floatySpaceBlock':
                    ent_tt.append((x, y, ord(str(a.get('tiletype', '3'))[0]))); tiles = floaty.get(ei, [])  # the group tile grid's cells for this block, then its group id
                if name == 'conditionBlock': tiles = tiles + [ord(ch) for ch in str(a.get('conditionID', ''))]  # the ExitBlock box, then the "level:id" chars of conditionID (Level.cs conditionBlock)
                if name == 'finalBossFallingBlock':  # 6A: tiletype 'g' box (FallingBlock.CreateFinalBossBlock)
                    bx = fg_auto.box('g', w // 8, h // 8, random.Random(x * 31 + y))
                    tiles = [tid(bx[(i, j)]) if (i, j) in bx else 0xFFFF for j in range(h // 8) for i in range(w // 8)]
                if name == 'finalBossMovingBlock':  # 6A: tiletype 'g' box, then the move path as (x, y) int16 pairs (nodes[0] is the start position)
                    bx = fg_auto.box('g', w // 8, h // 8, random.Random(x * 31 + y))
                    box = [tid(bx[(i, j)]) if (i, j) in bx else 0xFFFF for j in range(h // 8) for i in range(w // 8)]
                    tiles = box + [v & 0xFFFF for nd in nodes for v in nd]
                if ei in ot_assign and len(tiles) >= (w // 8) * (h // 8):   # objtiles: the scenery tile replaces the interceptor's own tile in that cell
                    for cx_, cy_, v_ in ot_assign[ei]: tiles[((cy_ - y) // 8) * (w // 8) + (cx_ - x) // 8] = tid(('tilesets/scenery', ('idx', v_)))
                recs.append((ENT_TYPES[name], x, y, w, h, nx, ny, ent_flags(name, a), int(a.get('id', 0)), tiles))
            # decals that add a Solid (Decal.Added -> MakeSolid): x, y, w, h relative to the decal position
            import re
            DS = {'3-resort/roofcenter': [(-8, -4, 16, 8)], '3-resort/bridgecolumntop': [(-8, -8, 16, 8), (-5, 0, 10, 8)],
                  '3-resort/bridgecolumn': [(-5, -8, 10, 16)], '3-resort/brokenelevator': [(-16, -20, 32, 48)],
                  '4-cliffside/bridge_a': [(-24, 0, 48, 8)]}
            for key in ('bgdecals', 'fgdecals'):
                for tex, dx, dy, sx, sy in L[key]:
                    nm = re.sub(r"\d+$", "", os.path.splitext(tex.replace(chr(92), "/"))[0]).lower()
                    if re.fullmatch(r'3-resort/roofcenter(_[bcd])?', nm): lst = DS['3-resort/roofcenter']
                    elif re.fullmatch(r'3-resort/roofedge(_[bcd])?', nm): lst = [(0 if sx < 0 else -8, -4, 8, 8)]
                    else: lst = DS.get(nm, [])
                    for ox, oy, w, h in lst:
                        px, py = int(dx) + ox, int(dy) + oy
                        recs.append((33, px, py, w, h, px, py, 0, 0, []))
            if L['cox'] or L['coy']: recs.append((45, 0, 0, int(L['cox'] * 48), int(L['coy'] * 32), 0, 0, 0, 0, []))  # Level.CameraOffset
            if L['wind'] != 'None': recs.append((47, 0, 0, 0, 0, 0, 0, WIND_PATTERNS.get(L['wind'], 0), 0, []))  # room WindPattern
            if L['dark']: recs.append((54, 0, 0, 0, 0, 0, 0, 0, 0, []))  # Level.DarkRoom
            L['recs'] = recs
        with open(os.path.join(out, mname + '.map'), 'wb') as f:
            f.write(b'CMP2'); f.write(struct.pack('<iiii', m['TX'], m['TY'], W, H))
            f.write(struct.pack('<i', len(tlist)))
            for (s, tx, ty) in tlist: f.write(struct.pack('<HBB', s, tx, ty))
            # sparse 16x16-tile chunks: index table (-1 = empty), then fg/bg/solid per stored chunk
            CW, CH = -(-W // 16), -(-H // 16)
            pad = lambda a, fill: np.pad(a.reshape(H, W), ((0, CH * 16 - H), (0, CW * 16 - W)), constant_values=fill)
            fgp, bgp, solp = pad(fg, 0xFFFF), pad(bg, 0xFFFF), pad(sol, 0)
            index = np.full(CW * CH, -1, np.int32); chunks = []; schunks = []
            surfp = pad(surf, 0)
            for cy in range(CH):
                for cx in range(CW):
                    sl = (slice(cy * 16, cy * 16 + 16), slice(cx * 16, cx * 16 + 16))
                    a, b, c = fgp[sl], bgp[sl], solp[sl]
                    if (a != 0xFFFF).any() or (b != 0xFFFF).any() or c.any():
                        index[cy * CW + cx] = len(chunks)
                        chunks.append(a.astype(np.uint16).tobytes() + b.astype(np.uint16).tobytes() + c.astype(np.uint8).tobytes())
                        schunks.append(surfp[sl].astype(np.uint8).tobytes())
            f.write(struct.pack('<iii', CW, CH, len(chunks))); f.write(index.tobytes())
            for ch in chunks: f.write(ch)
            # <map>.surf: 'CSF1', u32 nChunks, nChunks x 256 B (surface index per tile, chunk order of the .map),
            # u32 nEnt, nEnt x { i32 x, i32 y, u8 tiletype } for fallingBlock/dashBlock/fakeWall/exitBlock
            # <map>.aud: one line per room, tab separated: name music alt_music ambience layers(1-4 as 0/1) musicProgress ambienceProgress whisper delayAlt underwater disableDownTransition space
            # (LevelData audio attributes; handles resolve through SFX.EventnameByHandle, see source/audio/sfx_names.cpp)
            with open(os.path.join(out, mname + '.aud'), 'w') as af:
                for L in m['levels']: af.write('\t'.join([L['name']] + L['aud']) + '\n')
                for L in m['levels']:   # audio triggers: T <room> <type> x y w h key=value...
                    for tn, tx, ty, tw, th, kv in L['audtrig']:
                        af.write('\t'.join(['T', L['name'], tn, str(tx), str(ty), str(tw), str(th)] + ['%s=%s' % (k, v) for k, v in kv.items()]) + '\n')
            # <map>.sb: MapData.ModeData.StrawberriesByCheckpoint, one line per non-moon strawberry: 'S <checkpointID> <order> <room index> <entity index>' (the ids the save profile stores)
            with open(os.path.join(out, mname + '.sb'), 'w') as sbf:
                for ri, L in enumerate(m['levels']):
                    for ei, (name, x, y, a, nodes) in enumerate(L['ents']):
                        if name == 'strawberry' and not a.get('moon', False):
                            sbf.write('S %d %d %d %d\n' % (int(a.get('checkpointID', 0)), int(a.get('order', 0)), ri, ei))
            # <map>.rte: the chapter route for the bottom-screen route ladder / minimap (tools/route.py; only maps with checkpoints)
            from route import build_route
            rte = build_route(mname, m['levels'])
            if rte is not None: open(os.path.join(out, mname + '.rte'), 'w').write(rte)
            # <map>.ani: 'CAN1', u32 nAnim, nAnim x { u8 len, name, f32 delay, f32 posX, posY, origX, origY, u8 nFrames, nFrames x { u8 len, atlas name } },
            # u32 nTiles, nTiles x { i32 x, i32 y (tile grid coordinates, as the .map), u8 anim }: AnimatedTiles of the map-wide SolidTiles (ForegroundTiles.xml sprites=)
            anim_xml = ET.fromstring(open(os.path.join(content, 'Graphics', 'AnimatedTiles.xml'), 'rb').read())
            ani_defs = []
            for sp in anim_xml.iter('sprite'):
                pk.cur_room = None; fr = frame_names(atlas, sp.get('path')); [add_tex(n) if n not in pk.index else pk.touch(n) for n in fr]
                ani_defs.append((sp.get('name'), float(sp.get('delay', 0)), float(sp.get('posX', 0)), float(sp.get('posY', 0)), float(sp.get('origX', 0)), float(sp.get('origY', 0)), fr))
            with open(os.path.join(out, mname + '.ani'), 'wb') as nf:
                nf.write(b'CAN1' + struct.pack('<I', len(ani_defs)))
                for nm, dl, px, py, ox, oy, fr in ani_defs:
                    nf.write(bytes([len(nm)]) + nm.encode() + struct.pack('<fffff', dl, px, py, ox, oy) + bytes([len(fr)]))
                    for n in fr: nf.write(bytes([len(n)]) + n.encode())
                names = [a[0] for a in ani_defs]
                nf.write(struct.pack('<I', len(m['fgspr'])))
                for (x, y), nm in sorted(m['fgspr'].items()): nf.write(struct.pack('<iiB', x, y, names.index(nm)))
            with open(os.path.join(out, mname + '.surf'), 'wb') as sf:
                sf.write(b'CSF1' + struct.pack('<I', len(schunks))); sf.write(b''.join(schunks))
                sf.write(struct.pack('<I', len(ent_tt)))
                for ex, ey, ec in ent_tt: sf.write(struct.pack('<iiB', ex, ey, ec))
            print('  %d of %d chunks stored' % (len(chunks), CW * CH))
            f.write(struct.pack('<i', len(m['levels'])))
            dcl = []; dcl_rooms = []
            for L in m['levels']:
                dcl_rooms.append(L['name']); pk.cur_room = len(dcl_rooms) - 1
                wstr(f, L['name']); f.write(struct.pack('<iiii', L['x'], L['y'], L['w'], L['h']))
                f.write(struct.pack('<i', len(L['spawns'])))
                for sx, sy in L['spawns']: f.write(struct.pack('<ii', sx, sy))
                for key in ('bgdecals', 'fgdecals'):
                    ds = []
                    for tex, x, y, sx, sy in L[key]:
                        k = decal_key(atlas, tex)
                        if k:
                            fx = decal_fx(atlas, tex)
                            if fx: dcl.append((len(dcl_rooms) - 1, 0 if key == 'bgdecals' else 1, len(ds), fx[0], fx[1], [add_tex(n) for n in fx[2]]))
                            ds.append((add_tex(k), x, y, sx, sy))
                    f.write(struct.pack('<i', len(ds)))
                    for s, x, y, sx, sy in ds: f.write(struct.pack('<Hffff', s, x, y, sx, sy))
                f.write(struct.pack('<i', len(L['spikes'])))
                for d, x, y, size, _ in L['spikes']:
                    f.write(struct.pack('<Biii', 'udlr'.index(d[0]), x, y, size))
                f.write(struct.pack('<i', len(L['recs'])))
                for t, x, y, w, h, nx, ny, fl, rid, tiles in L['recs']:
                    f.write(struct.pack('<BiiiiiiHHi', t, x, y, w, h, nx, ny, fl, len(tiles), rid))
                    for tt in tiles: f.write(struct.pack('<H', tt))
        # <map>.dcl: 'CDL1', u32 n, n x { u16 room, u8 layer (0 bg, 1 fg), u16 index in that room's decal list, u8 kind, 7 x f32 params, u8 nFrames, nFrames x u16 atlas sub }
        # the decals of Decal.cs that are more than a static image (see decal_fx); source/render/decalfx.cpp
        with open(os.path.join(out, mname + '.dcl'), 'wb') as df:
            df.write(b'CDL1' + struct.pack('<I', len(dcl)))
            for ro, ly, ix, kd, pr, fr in dcl:
                df.write(struct.pack('<HBHB', ro, ly, ix, kd) + struct.pack('<7f', *pr) + bytes([len(fr)]) + b''.join(struct.pack('<H', v) for v in fr))

    pk.cur_area = None; pk.cur_map = None; pk.cur_room = None
    attribute_entities(pk, area_ents, room_ents)
    pk.finalize()
    # atlas table + pages
    with open(os.path.join(out, 'atlas.bin'), 'wb') as f:
        f.write(b'CATL'); f.write(struct.pack('<ii', len(pk.pages), len(pk.subs)))
        for (name, pg, x, y, w, h, tx, ty, fw, fh) in pk.subs:   # x,y = the packed (cropped) copy; w,h = the ORIGINAL size; tx,ty,w,h(cropped) follow
            wstr(f, name); f.write(struct.pack('<Hhhhh', pg, x, y, fw, fh)); f.write(struct.pack('<hhhh', tx, ty, w, h))
        f.write(struct.pack('<i', len(anims)))
        for a, frames in anims:
            wstr(f, a); f.write(struct.pack('<i', len(frames)))
            for s in frames: f.write(struct.pack('<H', s))
        f.write(struct.pack('<i', len(bangs)))
        for s in bangs: f.write(struct.pack('<H', s))
        # player hair offsets from Sprites.xml metadata: path -> [(x,y,frame)]
        meta = {}
        for fr in ET.parse(os.path.join(content, 'Graphics', 'Sprites.xml')).getroot().iter('Frames'):
            p = fr.get('path'); hair = fr.get('hair')
            if not hair or p in meta: continue
            lst = []
            for part in hair.split('|'):
                if part == 'x': lst.append((0, 0, 0, 0)); continue
                xy, _, fno = part.partition(':')
                hx, hy = (int(v) for v in xy.split(','))
                lst.append((hx, hy, int(fno) if fno else 0, 1))
            meta[p] = lst
        have_nb = {a for a, _ in anims if a.startswith('nb/')}
        have_bd = {a for a, _ in anims if a.startswith('bd/')}
        for p in sorted(meta):
            if 'nb/' + p in have_nb: meta['nb/' + p] = meta[p]
            if 'bd/' + p in have_bd: meta['bd/' + p] = meta[p]   # player_badeline has no Metadata of its own: it copies the player's (Sprites.xml copy="player")
        for fr in ET.parse(os.path.join(content, 'Graphics', 'Sprites.xml')).getroot().iter('player_no_backpack'):
            for mf in fr.iter('Frames'):   # the sprite's own Metadata wins over the copied player's
                lst = []
                for part in mf.get('hair', '').split('|'):
                    xy, _, fno = part.strip().partition(':'); hx, hy = (int(v) for v in xy.split(','))
                    lst.append((hx, hy, int(fno) if fno else 0, 1))
                if 'nb/' + mf.get('path') in have_nb: meta['nb/' + mf.get('path')] = lst
        f.write(struct.pack('<i', len(meta)))
        for p, lst in meta.items():
            wstr(f, p); f.write(struct.pack('<i', len(lst)))
            for hx, hy, fno, vis in lst: f.write(struct.pack('<bbBB', hx, hy, fno, vis))
    gfx = os.path.join(os.path.dirname(os.path.abspath(out)), 'gfx')
    os.makedirs(gfx, exist_ok=True)
    for f in os.listdir(gfx):
        if f.startswith(('page', 'sty_')): os.remove(os.path.join(gfx, f))
    atlases = {'gameplay': atlas, 'misc': Atlas(content, cache, 'Misc')}
    for mname in maps: export_style(content, mname, out, cache, gfx, atlases)
    with open(os.path.join(out, 'pagegroups.txt'), 'w') as f:   # per atlas page: residency group (Packer.PAGE_GROUP) and the stored height; main_3ds.cpp plat_pages_phase
        f.write(''.join('%d %d %d\n' % (g, h, mk) for g, h, mk in zip(pk.page_group, pk.page_h, pk.page_mask)))
    with open(os.path.join(out, 'roomres.txt'), 'w') as f:   # per atlas page: "<map index>:<hex room mask>" for every map in which the page is needed only in those rooms (the loader swaps such pages per room when the map's pages do not fit)
        for d in pk.page_rooms:
            f.write(' '.join('%d:%x' % (mi, sum(1 << r for r in rs)) for mi, rs in sorted(d.items())) + chr(10))
    with open(os.path.join(out, 'pagebudget.txt'), 'w') as f:   # per area: the atlas bytes resident while one of its maps runs (common + the gameplay pages whose mask has the area)
        for a in range(11):
            f.write('%d %d\n' % (a, sum(PAGE * h * 4 for g, h, mk in zip(pk.page_group, pk.page_h, pk.page_mask) if g == 0 or (g == 2 and (mk >> a) & 1))))
    for i, pg in enumerate(pk.pages):
        Image.fromarray(pg[:pk.page_h[i]], 'RGBA').save(os.path.join(gfx, 'page%d.png' % i))
        open(os.path.join(gfx, 'page%d.t3s' % i), 'w').write('-f rgba8888 -z auto\npage%d.png\n' % i)
        open(os.path.join(cache, 'page%d.rgba' % i), 'wb').write(pg.tobytes())
    print('atlas: %d pages, %d images' % (len(pk.pages), len(pk.subs)))
    write_font(content, out); write_dialog(content, out)
    # the page budget (tools/ASSET_LIMITS: page table, linear heap, style pages, demand-load headroom): a set the game would silently truncate or not keep resident is an error, not a report.
    # It runs BEFORE version.txt is written, so a failed check leaves a set the game refuses ("no version.txt"). Native regen.sh and the browser converter (Pyodide) both run this.
    from asset_budget import check_or_exit
    check_or_exit(out, gfx)
    # shared with the game (Makefile -DASSET_FORMAT_VERSION, main_3ds.cpp checkAssets): bump tools/ASSET_FORMAT_VERSION when the file formats change
    open(os.path.join(out, 'version.txt'), 'w').write(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ASSET_FORMAT_VERSION')).read().strip() + '\n')

if __name__ == '__main__':
    main()
