# 蔚蓝 3DS 中文版安装指南

**V3.3 · Build 10**　　中文版维护与打包 **yzppx**

先将安装包完整解压到电脑。掌机需要能运行 FBI 或 Homebrew Launcher。更新前请将卡上整个 `/3ds/celeste3ds/` 目录备份到电脑，尤其是 `save*.bin` 及其备份。请勿删除旧程序或格式化 SD 卡。

## V3.3 更新内容

Build 10 将音乐补充移到独立线程，优先读取配乐并使用三缓冲，减少复活和切换房间时的音乐卡顿。Build 9 修复了 Build 8 进入游戏后选档页面不显示的问题。本版减少了菜单文字绘制与选项页首次读取文件的停顿，为音效保留独立声道，并让 New 3DS 的音频读取线程使用第二应用核心。电脑端已抽测，真机帧率与听感仍以实机为准。

## 已安装格式 6 中文资源

保留卡上格式 6 的资源、中文文件及存档，直接跳到第 3 步。卡上已有上游格式 6 数据但缺少中文时，从第 2 步开始。

整合包里的程序不含游戏本体。首次安装前，先用自己的 Steam Celeste 生成格式 6 游戏资源，再生成中文文件。

## 1　首次安装，生成基础资源

1. 准备自己的 Steam PC 版 Celeste。打开 Steam 库，右击游戏，选择「管理 → 浏览本地文件」。
2. 用电脑浏览器打开上游 [SD Card Maker](https://nattensmadrigal.codeberg.page/madeleine-3ds/)。确认页面标明 **asset format 6**。选择游戏目录，按需勾选音频，点击 **Make the SD card zip**。保持页面打开直至完成。页面推荐的 CIA 是上游版本，请使用本安装包内的程序。
3. 将生成的资源 ZIP 解压到 SD 卡根目录。确认 `/3ds/celeste3ds/` 内有 `atlas.bin`、地图、`gfx/` 和内容为 6 的 `version.txt`。若转换器已更新为其他格式，请停止并使用匹配版本，手改版本号会造成数据不兼容。

## 2　从自己的 Steam 版生成简体中文资源

在 Windows 电脑安装 64 位 Python 3.10 至 3.13，安装时勾选加入 PATH。双击安装包中的 `Chinese.cmd`，首次运行会在本目录创建虚拟环境并联网安装 NumPy 和 Pillow。弹窗中选择原版 Celeste 或 Content 文件夹。生成过程只在电脑本地读取游戏文件。

成功后，安装包的 `SD/3ds/celeste3ds/` 中会新增 `font.bin`、`font_hi.bin`、`gfx/font_hi.t3x`、`dialog_schinese.txt`。四个文件需要一起复制。先完成基础资源转换，再合并中文文件。

也可在已安装 NumPy 和 Pillow 的 Python 环境中运行 `python tools/chinese.py "游戏目录路径"`。

## 3　复制与启动

根目录包和个人包请把解压出的 **3ds 和 CIAS** 合并到卡根目录。分享包请复制 **SD 里面的 3ds 和 CIAS**。首次生成中文文件后，还要把 SD 里的 3ds 合并到卡根目录。允许替换同名程序及本次生成的字库和对话文件。不要把 SD 文件夹本身套到卡根目录下。安全弹出并插回掌机。

- **HOME 菜单**　打开 FBI，依次选择 SD → CIAS → celeste3ds.cia → Install CIA。完成后回到 HOME 菜单，选择草莓图标。旧版直接覆盖安装即可。仅复制 CIA 文件不会更新 HOME 菜单中的程序。
- **Homebrew Launcher**　启动 `/3ds/celeste3ds/celeste3ds.3dsx` 即可，无需安装 CIA。两种入口共用资源和存档。
- **声音**　确认已生成音频数据，并使用本机导出的 `/3ds/dspfirm.cdc`。缺少音频或 DSP 固件可能静音。

## 4　首次运行

在 Options → Language 中选择简体中文。A 或 X 跳跃，B 或 Y 冲刺，L 或 R 抓墙，部分动作随剧情解锁。

从标题画面开始慢慢推高 3D 滑杆，观察菜单、章节地图、暂停、结算和关卡。滑杆归零即可关闭，下屏和 2DS 系列保持 2D。若出现重影或帧率不稳，先把滑杆拉回零位。

若音乐仍卡顿，可在正常退出后查看 /3ds/celeste3ds/audio-stream.log 中的读取错误、缓冲耗尽次数及最长读取时间。中文缺字时请重新执行第 2 步，检查四个文件是否复制完整。启动时报告资源版本不匹配，请检查目录层级及资源格式。需要回退时可重装原版本程序，保留最新存档。

[项目与源码](https://github.com/yzppxsw/Celeste-3DS-CN) · 基于 [Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) · AGPL-3.0
