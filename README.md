# 蔚蓝 · Celeste 3DS 中文版

![雪山横幅](packaging/banner.png)

**V3.3 · Build 10**　|　中文版维护与打包 **yzppx**　|　非官方移植，测试版

支持简体中文、按键提示、新版下屏及上屏裸眼 3D。标题、主菜单、章节选择、暂停与结算画面都可使用 3D 滑杆。关卡画面按滑杆调整背景视差，人物与落脚点保持在同一平面。整合包只含程序和中文工具，首次使用仍须用玩家自己的 Steam 版生成游戏资源。

**[下载 SD 根目录整合包](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/v3.3.0-build.10/Celeste-3DS-V3.3-SD-root.zip)** · [中文安装指南](INSTALL.md)

已有 V2 或 V3 中文资源可直接升级。首次安装需自备 Steam PC 版 Celeste。本仓库及安装包不提供游戏本体数据、音乐、存档或固件。

## 版本与来源

- 基于 [NattensMadrigal / Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) 的 [600c58e](https://codeberg.org/NattensMadrigal/madeleine-3ds/commit/600c58efef379a8d0359cefa706ca80028ccc9a5)，保留上游署名和 [AGPL-3.0 许可](LICENSE)。Celeste 原作及相关权利归各自权利人所有。
- 本版在 V3.2 的加载、下屏和转场恢复修正基础上，优化菜单文字批处理、布局缓存与首进菜单的文件预热；多层配乐不再挤占音效通道，超密配乐以居中单声道保留全部段落并保证至少 8 个音效通道，音频读取线程在 New 3DS 上移到第二应用核心。Build 9 修复 Build 8 进入游戏后选档页面不显示的问题。
- Build 10 将音乐补充移到独立线程，优先读取配乐并使用三缓冲，减少复活和切换房间时的音乐卡顿。
- 电脑端已回归标题、主菜单、选项、选档、章节选择与暂停菜单，并测得中文选项页绘制调用 1639→931、桌面测试渲染耗时约减半；Build 10 已在掌机上抽测音乐播放，尚未覆盖全部章节和机型。不同房间景深强度不同，音频和部分过场还存在还原差异。

## 从源码构建

在 Linux 或 WSL 安装 devkitPro 3DS 开发工具链（含 libctru、citro2d、citro3d、tex3ds）、Python 3、bannertool 和 makerom，配置 DEVKITPRO、DEVKITARM 和 PATH。在干净的源码目录运行 `bash packaging/build.sh`。产物在 out 目录，不嵌入 RomFS。中文资源工具的用法见安装指南。
