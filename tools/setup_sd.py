"""Windows setup for a user-generated format 6 ZIP. Never edit the source or SD."""
from pathlib import Path
from tkinter import Tk, filedialog, messagebox
from zipfile import ZipFile
import os
import re
import shutil
import sys
import tempfile
import webbrowser

import chinese
import model_assets
import music_streams

MAKER = "https://nattensmadrigal.codeberg.page/madeleine-3ds/"
PROGRAM = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parents[1])) / "out"
ALLOWED = re.compile(
    r"gfx/[\w.-]+\.t3x|audio/(?:music|sfx)\.(?:idx|pack)|"
    r"(?:atlas|font|font_hi|fx|mtn_models|pico8|tutorials)\.bin|"
    r"[\w.-]+\.(?:ani|aud|dcl|map|rte|sb|sty|surf|txt)"
)


def steam():
    import winreg
    roots = []
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
            roots.append(Path(winreg.QueryValueEx(key, "SteamPath")[0]))
        libs = roots[0] / "steamapps/libraryfolders.vdf"
        for path in re.findall(r'"path"\s+"([^"]+)"', libs.read_text(encoding="utf8")):
            roots.append(Path(path.replace("\\\\", "\\")))
    except OSError:
        pass
    for root in roots:
        game = root / "steamapps/common/Celeste"
        if (game / "Content/Dialog/Fonts/chinese.fnt").is_file():
            return game
    path = filedialog.askdirectory(title="选择 Steam 版 Celeste 或 Content 文件夹")
    if not path:
        raise SystemExit
    return Path(path)


def unpack(archive, dest):
    with ZipFile(archive) as z:
        markers = [n for n in z.namelist() if n.endswith("3ds/celeste3ds/version.txt")]
        if len(markers) != 1 or z.read(markers[0]).strip() != b"6":
            raise ValueError("请选择 SD Card Maker 生成的格式 6 资源 ZIP。")
        prefix = markers[0][:-len("version.txt")]
        for entry in z.infolist():
            name = entry.filename.removeprefix(prefix)
            if name == entry.filename or not ALLOWED.fullmatch(name) or name.lower().startswith("save") or Path(name).is_reserved():
                continue
            target = dest / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(entry) as src, target.open("xb") as out:
                shutil.copyfileobj(src, out, 1024 * 1024)
    for name in ["atlas.bin", "pagegroups.txt", "gfx/page0.t3x", "1-ForsakenCity.map"]:
        if not (dest / name).is_file():
            raise ValueError("基础资源缺失 " + name)


def build(archive, folder, old):
    folder = Path(folder)
    output = folder / "SD"
    if output.exists():
        raise FileExistsError("此处已有 SD 文件夹，请另选空目录以保护旧文件。")
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        root = Path(temp) / "SD"
        game = root / "3ds/celeste3ds"
        print("1/4 读取玩家资源包", flush=True)
        unpack(archive, game)
        print("2/4 检查中文资源", flush=True)
        if not all((game / n).is_file() for n in ["font.bin", "font_hi.bin", "gfx/font_hi.t3x", "dialog_schinese.txt"]):
            chinese.generate(steam(), game)
        print("3/4 准备机型资源和音乐缓存", flush=True)
        pages = (game / "pagegroups.txt").read_text().splitlines()
        gfx = game / "gfx"
        for tex in [gfx / f"page{i}.t3x" for i in range(len(pages))] + list(gfx.glob("sty_*.t3x")):
            data = tex.read_bytes()
            if data[3] != 0:
                raise ValueError("请使用原始 RGBA8 资源 ZIP，勿重复转换机型补丁。")
            if old:
                tex.write_bytes(model_assets.convert(data))
        sound = game / "audio"
        if (sound / "music.idx").exists() and (sound / "music.pack").exists():
            music_streams.build(sound, sound / "streams")
        print("4/4 放入中文版程序", flush=True)
        (root / "CIAS").mkdir()
        shutil.copyfile(PROGRAM / "celeste3ds.cia", root / "CIAS/celeste3ds.cia")
        shutil.copyfile(PROGRAM / "celeste3ds.3dsx", game / "celeste3ds.3dsx")
        root.rename(output)
    return output


def main():
    Tk().withdraw()
    title = "蔚蓝 3DS · 首次安装"
    if messagebox.askyesno(title, "需要打开基础资源生成网页吗？\n选择 Steam 的 Celeste 目录，勾选 Include audio，生成 ZIP 后回到这里。\n已有资源 ZIP 请点否。"):
        webbrowser.open(MAKER)
        if not messagebox.askokcancel(title, "资源 ZIP 下载完成后点确定，无需解压。"):
            return
    archive = filedialog.askopenfilename(title="选择 SD Card Maker 生成的 ZIP", filetypes=[("ZIP", "*.zip")])
    if not archive:
        return
    old = messagebox.askyesnocancel(title, "你使用的是老机型吗？\n是 → 老 3DS、老 3DS LL、2DS\n否 → New 3DS、New 3DS LL、New 2DS LL")
    if old is None:
        return
    folder = filedialog.askdirectory(title="选择电脑上的输出位置，程序会新建 SD 文件夹")
    if not folder:
        return
    try:
        output = build(archive, folder, old)
    except Exception as error:
        messagebox.showerror(title, str(error))
        sys.exit(1)
    audio = output / "3ds/celeste3ds/audio"
    warning = "" if all((audio / n).exists() for n in ("music.idx", "music.pack", "sfx.idx", "sfx.pack")) else "\n音频不完整，需要声音请勾选 Include audio 重新生成。"
    messagebox.showinfo(title, "完成！把打开的文件夹里的 3ds 和 CIAS 复制到 SD 卡根目录。\n在 FBI 安装 CIAS/celeste3ds.cia。" + warning)
    os.startfile(output)


if __name__ == "__main__":
    main()
