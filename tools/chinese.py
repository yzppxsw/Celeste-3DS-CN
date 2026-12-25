"""Generate just the Simplified Chinese overlay from a local Steam installation."""
from pathlib import Path
import shutil
import sys
import tempfile
import numpy as np
from PIL import Image
import ui_assets


def font_texture(src):
    # Format 6 uses an uncompressed 1024 x 512 A8 texture in 8 x 8 Morton tiles.
    alpha = np.asarray(Image.open(src).getchannel("A"))
    if alpha.shape != (512, 1024):
        raise ValueError("字库尺寸不匹配，请检查原版 Steam 文件")
    tiles = alpha.reshape(64, 8, 128, 8).transpose(0, 2, 1, 3).reshape(-1, 64)
    order = [sum(((i >> (2*j)) & 1) << j | ((i >> (2*j+1)) & 1) << (j+3)
                 for j in range(3)) for i in range(64)]
    header = bytes.fromhex("0100 37 08 00 0004 0002 0000 0004 0004 0000 00 000008")
    return header + tiles[:, order].tobytes()


def generate(content, dest):
    if (content / "Content").is_dir():
        content = content / "Content"
    for name in ("Fonts/chinese.fnt", "Fonts/chinese_0.png", "Simplified Chinese.txt"):
        if not (content / "Dialog" / name).is_file():
            raise FileNotFoundError(f"缺少 {name}，请选择 Steam 原版 Celeste 或 Content 文件夹")
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        out = root / "romfs"
        out.mkdir()
        (root / "cache").mkdir()
        ui_assets.write_font(str(content), str(out))
        ui_assets.write_dialog(str(content), str(out))
        texture = font_texture(root / "gfx/font_hi.png")
        (dest / "gfx").mkdir(parents=True, exist_ok=True)
        for name in ("font.bin", "font_hi.bin"):
            shutil.copyfile(out / name, dest / name)
        dialog = "dialog_schinese.txt"
        (dest / dialog).write_bytes((out / dialog).read_bytes().replace(b"\r\n", b"\n"))
        (dest / "gfx/font_hi.t3x").write_bytes(texture)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        folder = sys.argv[1]
    else:
        from tkinter import filedialog
        folder = filedialog.askdirectory(title="选择 Steam 的 Celeste 或 Content 文件夹")
        if not folder:
            sys.exit("已取消")
    target = Path(__file__).resolve().parents[1] / "SD/3ds/celeste3ds"
    generate(Path(folder), target)
    print("中文资源已生成，请按安装指南合并 SD 文件夹。", target)

