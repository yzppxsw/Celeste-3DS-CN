# 蔚蓝 3DS 中文版安装、升级与源码构建

**stable 1.8 正式版 · Build 30**　中文版维护与打包 **yzppx**

## 快速安装

- **旧版已经能玩**　[下载 CIA](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.8/Celeste-stable-1.8.cia)。备份存档，把 CIA 放进 SD 卡的 `CIAS`，用 FBI 选择 Install CIA 覆盖安装。资源格式为 6 时无需重做中文或音乐。使用 Homebrew Launcher 的玩家可[下载 3DSX](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.8/celeste3ds.3dsx)，替换 `3ds/celeste3ds/celeste3ds.3dsx`。
- **第一次玩，Windows 64 位**　[下载安装向导](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.8/Celeste-3DS-stable-1.8-Setup.exe)。内含程序和资源处理工具，无需另装 Python。这个 EXE 在电脑上运行。
- **其他系统或手动安装**　[下载手动安装包](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.8/Celeste-3DS-stable-1.8-SD-root.zip)，按[安装与目录说明](https://github.com/yzppxsw/Celeste-3DS-CN/blob/stable-1.8/INSTALL.md)操作。

## 第一次安装

1. 双击向导。第一次选择打开 [SD Card Maker](https://nattensmadrigal.codeberg.page/madeleine-3ds/)，选自己的 Steam 版 Celeste 目录，勾选 **Include audio**，点击 **Make the SD card zip**。已有格式 6 的原始 ZIP 可跳过网页。
2. 回到向导选择下载好的 ZIP，无需解压。按提示选机型和电脑上的输出位置。若未自动找到原版，选择 Celeste 或 Content 文件夹。等待生成完成。
3. 把向导打开的文件夹里的 **3ds 和 CIAS** 直接合并到 SD 卡根目录。用 FBI 安装 `CIAS/celeste3ds.cia`，或从 Homebrew Launcher 启动。需要声音时请保留本机的 `3ds/dspfirm.cdc`。

## 手动安装与开发者指南

| 你的情况 | 从哪里开始 |
| --- | --- |
| 原来能用中文玩，想保留进度升级 | [A　升级旧版](#upgrade) |
| 第一次安装，或只有 Steam 版 | [B　生成基础资源](#assets) → [C　生成中文](#chinese) → [D　安装程序](#install) |
| 已有上游格式 6 资源，想换中文版 | 先备份，再从 [C　生成中文](#chinese) 开始 |
| 想修改代码，自己生成 CIA 或 3DSX | [F　源码构建](#build) |
| 启动报错、没中文、没声音或找不到存档 | [G　排查问题](#help) |

## 准备工作

- 掌机需能使用 FBI 或 Homebrew Launcher，任选一种启动方式。电脑需能读写掌机 SD 卡。操作前关闭游戏，关机后取卡。
- 下文用 `F:\` 举例，请换成自己的盘符。打开盘符后直接看到 `Nintendo 3DS`、`3ds` 等文件夹的这一层就是**卡根目录**。不要把游戏装进 `Nintendo 3DS` 里面。
- 在电脑上新建空文件夹，例如 `C:\Celeste3DS\stable-1.8`，把下载的 ZIP **完整解压**进去。确认能同时看到 `Chinese.cmd`、`tools`、`3ds`、`CIAS`。不要在压缩软件里直接双击脚本。
- 卡上已有游戏时，先将整个 `F:\3ds\celeste3ds\` 复制到电脑的独立备份目录，确认 `save*.bin` 和已有的 `.bak` 都在。另存旧版安装包以便回退。合并目录时保留原有文件，无需格式化卡或卸载旧版。

<a id="upgrade"></a>
## A　升级旧版，保留存档

1. 用记事本打开卡上的 `3ds/celeste3ds/version.txt`。**内容为 6** 表示资源格式匹配。stable 1.8 是程序版本，文件里仍然应该写 6。
2. 若旧版中文、音乐都正常，直接按下表更新你使用的入口。**无需重新转换资源、安装 Python 或运行 Chinese.cmd**。若两种入口都用，就更新两行。
3. 如果文件缺失，先检查是否多套了一层目录。确认资源不完整或格式不匹配时，保留备份并按 [B](#assets) 重新准备匹配资源。只有中文缺失时从 [C](#chinese) 开始。

| 启动方式 | 从解压目录复制 | 放到卡上 | 插回掌机后 |
| --- | --- | --- | --- |
| HOME 菜单图标 | `CIAS/celeste3ds.cia` | `F:\CIAS\celeste3ds.cia` | **必须用 FBI 再安装一次**，详见 [D](#install) |
| Homebrew Launcher | `3ds/celeste3ds/celeste3ds.3dsx` | `F:\3ds\celeste3ds\celeste3ds.3dsx` | 覆盖同名文件后从 HBL 启动 |

**升级后先检查选档页。** 确认原来的档位、章节和进度还在，再进熟悉的房间试一次冲刺和死亡复活。若看不到旧档，先退出，不要新建同名档，按 [G](#help) 检查路径。

<a id="assets"></a>
## B　第一次安装，生成基础资源

1. 在电脑 Steam 库中右击 Celeste → 管理 → 浏览本地文件。打开的游戏目录下应有 `Content`，里面能找到 `Dialog` 和 `Graphics`。记下这个位置，下一节还要用。
2. 用电脑上的 Chrome、Edge 或 Firefox 打开上游 [SD Card Maker](https://nattensmadrigal.codeberg.page/madeleine-3ds/)。在 **Your Celeste folder** 选择刚才的 `Celeste` 或 `Content` 文件夹。不要选择 SD 卡或下载的 3DS 安装包。
3. 想要音乐和音效就勾选 **Include audio**。音频会额外占用约 650 MB，转换时间也更长。需要卡带曲目和试听时，可按上游页面的可选步骤下载辅助工具，在 Windows 运行 `make_renders.cmd`，选择自己的游戏目录，再让页面读取生成的 `celeste-audio-renders`。
4. 点击 **Make the SD card zip**，保持网页打开直到下载完成。把生成的资源 ZIP 解压到电脑上另一个空目录，例如 `C:\Celeste3DS\Assets`。上游页面提供的安装二维码对应上游程序，中文版请用本项目的 stable 1.8。
5. 先打开解压出的 `3ds/celeste3ds/version.txt`，确认是 **6**。若上游已改用其他格式，请使用与该格式匹配的程序，或找能生成格式 6 的转换器。手改数字不会转换数据。
6. 把资源目录中的 `3ds` 合并到卡根目录。确认卡上 `3ds/celeste3ds/` 里有 `atlas.bin`、`pagegroups.txt`、地图和 `gfx/`。选了音频还应有 `audio/`。接着生成中文，最后再复制中文版程序。

<a id="chinese"></a>
## C　生成简体中文文件

1. Windows 推荐使用 64 位 Python 3.10–3.13，安装时勾选将 Python 加入 PATH。新开命令提示符，运行 `python --version`，确认能看到版本号。
2. 回到 **stable-1.8 安装包解压目录**，双击 `Chinese.cmd`。首次运行会在旁边创建 `.venv` 并联网安装 NumPy、Pillow。保持窗口打开。
3. 弹出选择框后，选 Steam 的 `Celeste` 或 `Content` 文件夹。看到“中文资源已生成”后，打开 **Chinese.cmd 旁边新出现的** `SD/3ds/celeste3ds/`，确认以下四个文件齐全。

```text
SD/3ds/celeste3ds/
├── font.bin
├── font_hi.bin
├── dialog_schinese.txt
└── gfx/
    └── font_hi.t3x
```

4. 打开这个 `SD` 文件夹，把里面的 **3ds** 合并到卡根目录，允许覆盖同名字库和对话。最终应看到 `F:\3ds\celeste3ds\font.bin`。若看到 `F:\SD\3ds\…`，就多套了一层。
5. 继续 [D](#install)。若以后重新生成并覆盖了基础资源，最后再合并一次中文文件。

<details>
<summary>没有弹出选择框，或想用命令行生成</summary>

在含有 Chinese.cmd 的目录打开终端，把最后一行的路径换成自己的 Steam 安装路径。脚本会把结果写到与双击方式相同的位置。

```bat
python -m venv .venv
.venv\Scripts\python.exe -m pip install "numpy>=1.24,<3" "Pillow>=10,<13"
.venv\Scripts\python.exe tools\chinese.py "D:\SteamLibrary\steamapps\common\Celeste"
```

Linux 或 WSL 可在解压目录执行以下命令。示例使用 WSL 中挂载的 D 盘。

```bash
python3 -m venv .venv-linux
.venv-linux/bin/python -m pip install 'numpy>=1.24,<3' 'Pillow>=10,<13'
.venv-linux/bin/python tools/chinese.py "/mnt/d/SteamLibrary/steamapps/common/Celeste"
```

</details>

### 可选的机型优化

双击安装包里的 `ModelAssets.cmd`，老 3DS、老 3DS LL 和 2DS 选“是”，New 系列选“否”。选择未精简的原始格式 6 资源目录（含 version.txt）。基础资源复制后，再将生成的 `SD-old` 或 `SD-new` 内的 `3ds` 合并到卡根目录。音乐缓存约需额外 571 MiB。使用 Windows 向导的玩家可跳过此步骤。

<a id="install"></a>
## D　复制程序并启动

**首次安装按基础资源 → 中文 → 程序的顺序合并。** 公开根目录包请复制与 `Chinese.cmd` 同级的 `CIAS` 和 `3ds`。如果拿到的是 `-Share.zip` 分享包，程序在 `SD` 里面，复制里面的 `CIAS` 和 `3ds`。只使用一个入口也可以按 [A 的表格](#upgrade) 单独复制。源码、说明、工具和虚拟环境留在电脑上。

以下示例包含两个入口、中文和音频，只列出检查时最有用的文件。

```text
F:\
├── CIAS/
│   └── celeste3ds.cia
└── 3ds/
    ├── dspfirm.cdc
    └── celeste3ds/
        ├── celeste3ds.3dsx
        ├── version.txt
        ├── atlas.bin
        ├── pagegroups.txt
        ├── 1-ForsakenCity.map
        ├── font.bin
        ├── font_hi.bin
        ├── dialog_schinese.txt
        ├── gfx/
        │   └── font_hi.t3x
        └── audio/
            ├── music.idx
            ├── music.pack
            ├── sfx.idx
            └── sfx.pack
```

**声音需要两部分。** 除了转换出的音频文件，还需要本机的 DSP 固件。若卡上已有 `3ds/dspfirm.cdc` 就保留。若缺少，可按[上游声音说明](https://nattensmadrigal.codeberg.page/madeleine-3ds/)用 DSP1 在自己的掌机上导出一次。它与 `celeste3ds` 文件夹同级。

安全弹出 SD 卡，插回关机的掌机，再开机。选择以下任一入口。

### HOME 菜单用户

1. 打开 FBI → SD → CIAS → `celeste3ds.cia`。
2. 选择 **Install CIA**，确认并等待安装成功。升级也要执行这一步。只复制 CIA 时，HOME 菜单仍会启动原来安装的程序。
3. 退出 FBI，回到 HOME 菜单。若显示礼物盒，先拆开，再启动草莓图标。

### Homebrew Launcher 用户

打开 Homebrew Launcher，找到 Celeste 并启动。这个入口使用卡上的 `celeste3ds.3dsx`，无需安装 CIA。两个入口共用同一套资源和存档，更新其中一个入口不会自动更新另一个。

<a id="play"></a>
## E　第一次进游戏

在标题菜单进入 **Options → Language → 简体中文**。返回菜单后进入“攀登”，选择存档，进入第一章。看到中文界面、下屏地图和重试按钮后，试一下跳跃、冲刺和重试。

| 操作 | 按键 |
| --- | --- |
| 跳跃 | A 或 X |
| 冲刺 | B 或 Y |
| 抓墙 | 按住 L 或 R |

部分动作随剧情解锁。支持立体显示的机型可以从零位慢慢推高 3D 滑杆。下屏和 2DS 系列保持 2D。

<a id="build"></a>
## F　第一次从源码构建 CIA 和 3DSX

只想玩游戏可以跳过本节。这里编译的是程序，运行时仍需卡上的格式 6 数据。已有可用资源时，编译完成后直接按 [A](#upgrade) 更新即可。

### 1. 准备开发环境

在 Linux 或 WSL 的 Bash 终端操作。安装 Git、GNU Make、Python 3，按 [devkitPro 安装说明](https://devkitpro.org/wiki/Getting_Started) 配置 3DS 开发环境，需包含 devkitARM、libctru、citro2d、citro3d、tex3ds 和 3dsxtool。完整打包还需可在同一终端运行的 bannertool 和 makerom。下方示例假设安装在 `/opt/devkitpro`，其他位置请改第一行。

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"
for tool in git make python3 arm-none-eabi-g++ tex3ds 3dsxtool bannertool makerom; do
  command -v "$tool" || echo "缺少 $tool"
done
ls "$DEVKITARM/3ds_rules" "$DEVKITPRO/libctru/include/3ds.h"
```

每个工具都应打印可执行文件路径。若只有 Windows 版打包工具，WSL 中的脚本未必能直接找到它们。可以先按第 3 步生成 3DSX，或配置能从 Bash 调用的打包工具后再生成 CIA。

### 2. 取固定版本源码

下面的命令会把 stable 1.8 标签检出到新的目录。建议使用 Linux 家目录，避免路径空格和 Windows 换行符影响 Makefile。

```bash
cd ~
git clone --branch stable-1.8 --depth 1 https://github.com/yzppxsw/Celeste-3DS-CN.git celeste-stable-1.8
cd celeste-stable-1.8
cat tools/ASSET_FORMAT_VERSION
ls Makefile packaging/build.sh source/modules.txt
```

也可以下载 [stable 1.8 源码 ZIP](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.8/Celeste-3DS-CN-stable-1.8-source.zip)，解压后进入含有 `Makefile` 的目录，跳过克隆。资源版本应显示 `6`。

### 3. 选择构建方式

**同时生成 CIA 和 3DSX**，在源码根目录执行项目脚本。

```bash
bash packaging/build.sh
ls -lh out/celeste3ds.cia out/celeste3ds.3dsx
```

脚本会校验安装序号和游戏 ID。如果 makerom 写出的序号不正确，请使用已修复版本号处理的工具，通过 `MAKEROM=/path/to/makerom bash packaging/build.sh` 指定路径。

脚本依次编译程序、生成图标和横幅、封装两个入口。只有 ELF 或只有 3DSX 时，CIA 打包还没完成。将 `out/celeste3ds.cia` 放进卡上 `CIAS/`，将 `out/celeste3ds.3dsx` 放进 `3ds/celeste3ds/`，然后按 [D](#install) 启动。

**只生成 3DSX**，可直接执行脚本里的 Make 步骤，跳过 bannertool 和 makerom。此时产物在源码根目录。

```bash
make -j4 JUMBO=1 ROMFS= EXTRA="-DPORT_BUILD=30 -DPORT_STABLE=1.8 -DNO_TEST_SHORTCUTS" \
  ICON=packaging/icon.png APP_TITLE=Celeste APP_DESCRIPTION="Celeste 3DS CN stable 1.8" APP_AUTHOR=yzppx
ls -lh celeste3ds.3dsx
```

保留空的 `ROMFS=`，程序会从卡上读取数据。若编译器因内存不足被系统终止，可先把并行参数改为 `-j1`。修改构建参数或切换版本后，建议使用干净的源码目录重新构建，避免复用旧目标文件。

<a id="help"></a>
## G　常见问题与回退

### 测试日志与反馈

1. 记下章节、位置、触发动作和大致游玩时长。**从游戏内正常退出**，等回到 HOME 或启动器后关机取卡。请在下次启动游戏前复制日志，以免同名文件被覆盖。
2. 打开卡根目录下的 `3ds/celeste3ds/logs/`，复制同一次测试的 **`frame-time.log`** 和 **`audio-stream.log`**。前者用于分析帧率、逻辑 Hz、加载和 3D，后者用于分析音乐和音效。若反馈离开关卡时的声音问题，请同时附上本次的 `audio-exit.log`。打开两份文件，首行应含 `version=stable_1.8 build=30` 和机型。机型识别有误请手动注明。
3. 在电脑上只选中这两个文件，右键压缩为 ZIP，例如 `New3DSLL-1.8-Ch5.zip`。不同测试请分开压缩。**只上传日志**，不要上传整个游戏文件夹、存档、游戏资源、DSP 固件或设备序列号。
4. 登录 GitHub，点击 [填写众测反馈](https://github.com/yzppxsw/Celeste-3DS-CN/issues/new?template=playtest.md)。填写机型、启动方式、章节、操作、声音和 3D 状态。把 ZIP 拖进正文编辑框，等附件上传完并显示链接后点击 **Create / Submit new issue**。如果已有相同问题，也可在[现有 Issues](https://github.com/yzppxsw/Celeste-3DS-CN/issues) 下补充。帖子和附件公开可见，提交前请检查内容。
5. 崩溃或卡死可能来不及写入日志。没有新日志也可以发帖，请写清最后一步、能否复现、音乐是否继续，并附去掉个人信息的错误画面照片。旧日志请标注为上次运行。若存档异常，先保留卡上的文件和电脑备份，避免反复覆盖。

两份日志首行自动标注版本和机型。LL 和 XL 共用同一个机型编号。若系统无法提供具体机型，`model=unknown`，可参考 `family` 字段。反馈时请补充章节、触发动作和大致时间。

| 现象 | 优先检查 |
| --- | --- |
| 找不到游戏文件，或提示缺少 version.txt | 查看卡上是否多了一层 `SD/`、压缩包名称或 `3ds/3ds/`。只安装 CIA 无法生成地图和图集。 |
| 提示格式过新或过旧 | 对照卡上的 `version.txt` 和程序要求。stable 1.8 需要 6。保留存档，用匹配版本重新生成或恢复整套资源。 |
| 运行 Chinese.cmd 失败 | 在安装包目录打开命令提示符运行 `Chinese.cmd`，看第一条报错。先确认 Python 版本、网络和目录写入权限。缺少 chinese.fnt 或 Simplified Chinese.txt 时，重新选择 Steam 原版目录，检查 `Content/Dialog`。 |
| 切换语言后有方框或缺字 | 检查 C 节的四个文件，尤其是 `gfx/font_hi.t3x`。若刚覆盖过基础资源，重新合并中文。 |
| 有画面但静音 | 确认游戏音量、D 节中四个音频文件和 `3ds/dspfirm.cdc`。若转换时没有勾选音频，按 B 节重新生成并合并音频。 |
| 复活后偶尔断音 | 记录机型、章节、房间和触发动作。正常退出后请复制 `3ds/celeste3ds/logs/`（stable 1.0 及以前的音频日志位于 `3ds/celeste3ds/audio-stream.log`）。反馈时附上读取失败数 `errors`、补充前缓冲为空的次数 `empty_before_refill` 和最长读取毫秒数 `max_read_ms`。 |
| 已复制新版，HOME 图标仍启动旧版 | 在 FBI 重新安装刚复制的 CIA。若从 HBL 启动，检查实际覆盖的 3DSX 路径。 |
| 旧存档不见了 | 退出游戏，核对 `3ds/celeste3ds/save*.bin` 和备份目录。先保存当前文件，再从电脑备份恢复对应档位。重新安装 CIA 不会恢复被删的存档。 |
| 构建报 DEVKITARM 未设置，或找不到 3ds_rules | 在运行构建的同一个终端执行 F 节的环境设置，检查安装路径。若出现 `$'\\r'` 或文件名末尾带 `^M`，请在 WSL 内重新克隆一份 LF 换行的源码。 |

**回退程序**时，先备份最新存档，再从留存的旧版包恢复对应 CIA 或 3DSX。CIA 需要重新安装。若旧程序要求不同的资源格式，一并恢复与其匹配的资源备份。

[项目首页](https://github.com/yzppxsw/Celeste-3DS-CN) · [上游 Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) · AGPL-3.0

### Windows 向导构建

先生成 out 目录下的 CIA 和 3DSX，在 Windows 版 Python 3.10 环境中从项目根目录执行以下命令。程序只嵌入两个入口，原版资源由玩家在本地选择。

```powershell
python -m pip install numpy Pillow pyinstaller
python -m PyInstaller --onefile --name Celeste-3DS-stable-1.8-Setup --icon packaging/icon.png --add-data "out/celeste3ds.cia:out" --add-data "out/celeste3ds.3dsx:out" tools/setup_sd.py
```
