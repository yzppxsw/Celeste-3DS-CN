# 蔚蓝 · Celeste 3DS 中文版

![雪山横幅](packaging/banner.png)

**V3 · Build 4**　|　中文版维护与打包 **yzppx**　|　非官方移植，测试版

支持简体中文、按键提示、新版下屏和关卡内裸眼 3D。上屏主菜单与章节选择在这个版本仍为 2D。关卡画面按滑杆调整背景视差，人物与落脚点保持在同一平面。

**[下载 V3 安装包](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/v3.0.0-build.4/Celeste-3DS-CN-V3-Build4.zip)** · [中文安装指南](INSTALL.md)

已有 V2 中文资源可直接升级。首次安装需自备 Steam PC 版 Celeste。本仓库及安装包不提供游戏本体数据、音乐、存档或固件。

## 版本与来源

- 基于 [NattensMadrigal / Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) 的 [600c58e](https://codeberg.org/NattensMadrigal/madeleine-3ds/commit/600c58efef379a8d0359cefa706ca80028ccc9a5)，保留上游署名和 [AGPL-3.0 许可](LICENSE)。Celeste 原作及相关权利归各自权利人所有。
- 本版在上游基础上修改按键提示、中文字库及排版、下屏布局和关卡立体渲染，另附本地中文资源工具及新制作的图标和横幅。对应本地源码快照 b27abf2。应用内沿用 Build 4 原有的通用作者字段，仓库及发行包署名 yzppx。
- 电脑端抽测 27 张地图的起始房间，尚未完成真机全流程验证。不同房间景深强度不同。全特效下第七章开场可能呈平面，音频和部分过场还存在还原差异。

## 从源码构建

在 Linux 或 WSL 安装 devkitPro 3DS 开发工具链（含 libctru、citro2d、citro3d、tex3ds）、Python 3、bannertool 和 makerom，配置 DEVKITPRO、DEVKITARM 和 PATH。在干净的源码目录运行 `bash packaging/build.sh`。产物在 out 目录，不嵌入 RomFS。中文资源工具的用法见安装指南。

