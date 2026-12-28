"""Repack a user's existing CAM1 music into sequential per-stem streams."""
import argparse
from pathlib import Path
from struct import unpack_from


def build(src, dest):
    index = (src / "music.idx").read_bytes()
    if index[:4] != b"CAM1":
        raise ValueError("Expected CAM1 music.idx")
    dest.mkdir(parents=True, exist_ok=True)
    with (src / "music.pack").open("rb") as music:
        def read(offset, size):
            music.seek(offset)
            data = music.read(size)
            if len(data) != size:
                raise ValueError("Incomplete music.pack")
            return data

        for stem in range(unpack_from("<I", index, 4)[0]):
            header = index[16 + stem * 96:16 + (stem + 1) * 96]
            off, frames, loop, _, stride, seek, count, rate, channels = unpack_from("<7IHB", header)
            if channels not in (1, 2) or loop > frames or loop % 14:
                raise ValueError("Invalid stem")
            path = dest / f"{stem}.mus"
            audio = read(off, stride * channels)
            history = read(seek, 4 * channels * count)
            k = 0
            with path.with_suffix(".tmp").open("wb") as out:
                out.write(header)
                for first, end in [(0, loop), (loop, frames)]:
                    for start in range(first, end, 16352):
                        size = ((min(end - start, 16352) + 13) // 14) * 8
                        for c in range(channels):
                            h = 4 * (c * count + k)
                            pos = c * stride + start // 14 * 8
                            if pos + size > (c + 1) * stride or k >= count:
                                raise ValueError("Invalid chunk")
                            out.write(history[h:h+4])
                            out.write(audio[pos:pos+size])
                        k += 1
            if count != k:
                raise ValueError("Wrong chunk count")
            path.with_suffix(".tmp").replace(path)
    print(stem + 1, "streams written to", dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audio", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.audio, args.output)
