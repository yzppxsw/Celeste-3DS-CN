"""Build a model-specific texture overlay from an extracted format 6 SD set."""
from pathlib import Path
import argparse
import numpy as np


def unpack(data, size):
    kind = data[0]
    if kind not in (16, 17) or int.from_bytes(data[1:4], "little") != size:
        raise ValueError("Expected LZ10/LZ11 and matching texture dimensions")
    out = bytearray()
    i = 4
    while len(out) < size:
        flags = data[i]
        i += 1
        for bit in range(7, -1, -1):
            if not flags & (1 << bit):
                out.append(data[i])
                i += 1
            else:
                token = data[i] * 256 + data[i+1]
                i += 2
                n = token >> 12
                if kind == 16:
                    length = n + 3
                elif n >= 2:
                    length = n + 1
                elif n == 0:
                    token = token * 256 + data[i]
                    i += 1
                    length = (token >> 12) + 17
                else:
                    token = (token & 4095) * 65536 + data[i] * 256 + data[i+1]
                    i += 2
                    length = (token >> 12) + 273
                distance = (token & 4095) + 1
                if distance > len(out) or len(out) + length > size:
                    raise ValueError("Invalid texture back-reference")
                pattern = out[-distance:][:length]
                out.extend((pattern * ((length + distance - 1) // distance))[:length])
            if len(out) == size:
                break
    return out


def pack(raw):
    # LZ11 uses a 4 KiB sliding window and groups of eight tokens.
    out = bytearray(b"\x11" + len(raw).to_bytes(3, "little"))
    last = [-4097] * 65536
    i = 0
    while i < len(raw):
        flag = len(out)
        out.append(0)
        for bit in range(7, -1, -1):
            if i == len(raw):
                break
            n = 0
            if i + 2 < len(raw):
                key = ((raw[i] * 257 + raw[i+1]) ^ (raw[i+2] << 8)) & 65535
                j, last[key] = last[key], i
                if i - j <= 4096:
                    limit = min(65808, len(raw) - i)
                    while n + 64 <= limit and raw[j+n:j+n+64] == raw[i+n:i+n+64]:
                        n += 64
                    while n < limit and raw[i+n] == raw[j+n]:
                        n += 1
            if n < 3:
                out.append(raw[i])
                i += 1
                continue
            out[flag] |= 1 << bit
            dist = i - j - 1
            if n <= 16:
                code, count = n - 1, 2
            elif n <= 272:
                code, count = n - 17, 3
            else:
                code, count = 65536 + n - 273, 4
            out.extend(((code << 12) | dist).to_bytes(count, "big"))
            i += n
    out.extend(bytes(-len(out) % 4))
    return out


def convert(blob):
    header = bytearray(blob[:17])
    if header[:2] != b"\x01\x00" or header[2] >= 64 or header[3:5] != b"\0\0":
        raise ValueError("请选择原始格式 6 的 RGBA8 图集")
    size = 256 << ((header[2] & 7) + (header[2] >> 3))
    pixels = np.frombuffer(unpack(blob[17:], size), dtype=np.uint8).reshape(-1, 4)
    # Preserve GPU tile order and pack little-endian A,B,G,R into RGBA4.
    a, b, g, r = ((pixels.astype(np.uint16) + 8) // 17).T
    raw = (a | (b << 4) | (g << 8) | (r << 12)).astype("<u2").tobytes()
    header[3] = 4
    return header + pack(raw)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", choices=["new", "old"], nargs="?")
    parser.add_argument("folder", type=Path, nargs="?")
    args = parser.parse_args()
    if not args.model:
        from tkinter import messagebox, filedialog
        old = messagebox.askyesnocancel("选择机型", "是 = 老 3DS / LL / 2DS（精简）\n否 = New 3DS / LL / New 2DS LL（原画质）")
        if old is None:
            return
        args.model = "old" if old else "new"
        folder = filedialog.askdirectory(title="选择原始格式 6 的 3ds/celeste3ds 文件夹")
        if not folder:
            return
        args.folder = Path(folder)
    src = args.folder
    if not src or not (src / "version.txt").is_file() or (src / "version.txt").read_text().strip() != "6":
        parser.error("请选择含 version.txt 的格式 6 资源目录")
    gfx = src / "gfx"
    pages = (src / "pagegroups.txt").read_text().splitlines()
    files = [gfx / f"page{i}.t3x" for i in range(len(pages))] + sorted(gfx.glob("sty_*.t3x"))
    dest = Path.cwd() / ("SD-" + args.model) / "3ds/celeste3ds/gfx"
    if dest.resolve() == gfx.resolve() or dest.exists():
        parser.error("请先移走旧输出目录，勿覆盖输入资源")
    dest.mkdir(parents=True)
    for index, path in enumerate(files, 1):
        print(index, "/", len(files), path.name, flush=True)
        blob = path.read_bytes()
        if blob[3] != 0:
            raise ValueError("请使用未精简的原始资源")
        (dest / path.name).write_bytes(convert(blob) if args.model == "old" else blob)
    if (src / "audio/music.pack").exists() and (src / "audio/music.idx").exists():
        from music_streams import build
        build(src / "audio", dest.parent / "audio/streams")
    print("生成完成，请在基础资源之后合并机型补丁", dest.parent)


if __name__ == "__main__":
    main()

