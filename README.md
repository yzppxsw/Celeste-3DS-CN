# 蔚蓝 · Celeste 3DS 中文版

![雪山横幅](packaging/banner.png)

**stable 1.2**　|　中文版维护与打包 **yzppx**　|　非官方移植，测试版

支持简体中文、双屏界面及 New 3DS 系列上屏裸眼 3D。关卡目标为 30 FPS。

## 下载

- **旧版已经能玩**　[下载 CIA](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.2/Celeste-stable-1.2.cia)。备份存档，把 CIA 放进 SD 卡的 `CIAS`，用 FBI 选择 Install CIA 覆盖安装。资源格式为 6 时无需重做中文或音乐。使用 Homebrew Launcher 的玩家可[下载 3DSX](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.2/celeste3ds.3dsx)，替换 `3ds/celeste3ds/celeste3ds.3dsx`。
- **第一次玩，Windows 64 位**　[下载安装向导](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.2/Celeste-3DS-stable-1.2-Setup.exe)。内含程序和资源处理工具，无需另装 Python。这个 EXE 在电脑上运行。
- **其他系统或手动安装**　[下载手动安装包](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/stable-1.2/Celeste-3DS-stable-1.2-SD-root.zip)，按[安装与目录说明](https://github.com/yzppxsw/Celeste-3DS-CN/blob/stable-1.2/INSTALL.md)操作。

## 第一次安装

1. 双击向导。第一次选择打开 [SD Card Maker](https://nattensmadrigal.codeberg.page/madeleine-3ds/)，选自己的 Steam 版 Celeste 目录，勾选 **Include audio**，点击 **Make the SD card zip**。已有格式 6 的原始 ZIP 可跳过网页。
2. 回到向导选择下载好的 ZIP，无需解压。按提示选机型和电脑上的输出位置。若未自动找到原版，选择 Celeste 或 Content 文件夹。等待生成完成。
3. 把向导打开的文件夹里的 **3ds 和 CIAS** 直接合并到 SD 卡根目录。用 FBI 安装 `CIAS/celeste3ds.cia`，或从 Homebrew Launcher 启动。需要声音时请保留本机的 `3ds/dspfirm.cdc`。

## 手动安装与构建

| 你要做什么 | 具体步骤 |
| --- | --- |
| [升级旧版，保留存档](INSTALL.md#upgrade) | 备份存档，确认 `version.txt` 内容为 6。HOME 用户用 FBI 重新安装 CIA，HBL 用户覆盖 3DSX。 |
| [第一次安装，构建游戏资源](INSTALL.md#assets) | 从 Steam 版生成地图和音频 → 运行 `Chinese.cmd` → 合并到 SD 卡 → 安装中文版。 |
| [已有资源，只补中文](INSTALL.md#chinese) | 选中 Steam 游戏目录，生成四个中文文件，复制 `SD` 里面的 `3ds`。 |
| [自己编译 CIA 或 3DSX](INSTALL.md#build) | 准备 Linux 或 WSL 环境，下载 stable 1.2 源码，按教程编译和打包。 |

[SD 卡目录示例与启动步骤](INSTALL.md#install) · [按键与中文设置](INSTALL.md#play) · [无声、缺字、存档与构建报错](INSTALL.md#help)

- 基于 [NattensMadrigal / Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) 的 [600c58e](https://codeberg.org/NattensMadrigal/madeleine-3ds/commit/600c58efef379a8d0359cefa706ca80028ccc9a5)，保留上游署名和 [AGPL-3.0 许可](LICENSE)。Celeste 原作及相关权利归各自权利人所有。
- stable 1.2 扩大 GPU 指令缓冲区，优化地图预读和短音效缓存。部分场景仍有音效抢占和转场停顿。正常退出后可提交 `3ds/celeste3ds/logs/` 两份日志。
