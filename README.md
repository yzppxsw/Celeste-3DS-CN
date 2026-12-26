# 蔚蓝 · Celeste 3DS 中文版

![雪山横幅](packaging/banner.png)

**V3.2 · Build 7**　|　中文版维护与打包 **yzppx**　|　非官方移植，测试版

支持简体中文、按键提示、新版下屏及上屏裸眼 3D。标题、主菜单、章节选择、暂停与结算画面都可使用 3D 滑杆。关卡画面按滑杆调整背景视差，人物与落脚点保持在同一平面。整合包只含程序和中文工具，首次使用仍须用玩家自己的 Steam 版生成游戏资源。

**[下载 SD 根目录整合包](https://github.com/yzppxsw/Celeste-3DS-CN/releases/download/v3.2.0-build.7/Celeste-3DS-V3.2-SD-root.zip)** · [中文安装指南](INSTALL.md)

已有 V2 或 V3 中文资源可直接升级。首次安装需自备 Steam PC 版 Celeste。本仓库及安装包不提供游戏本体数据、音乐、存档或固件。

## 版本与来源

- 基于 [NattensMadrigal / Madeleine 3DS](https://codeberg.org/NattensMadrigal/madeleine-3ds) 的 [600c58e](https://codeberg.org/NattensMadrigal/madeleine-3ds/commit/600c58efef379a8d0359cefa706ca80028ccc9a5)，保留上游署名和 [AGPL-3.0 许可](LICENSE)。Celeste 原作及相关权利归各自权利人所有。
- 本版增加启动及纹理加载优化、下屏冲刺按钮修正和转场卡住恢复。构建版本为 V3.2 Build 7，由 yzppx 维护。
- 电脑端检查了 27 张地图的 54 组关卡画面，并测试了 13 组菜单画面、连续切关和转场受阻恢复，尚未完成真机全流程验证。不同房间景深强度不同。全特效下第七章开场可能呈平面，音频和部分过场还存在还原差异。

## 从源码构建

在 Linux 或 WSL 安装 devkitPro 3DS 开发工具链（含 libctru、citro2d、citro3d、tex3ds）、Python 3、bannertool 和 makerom，配置 DEVKITPRO、DEVKITARM 和 PATH。在干净的源码目录运行 `bash packaging/build.sh`。产物在 out 目录，不嵌入 RomFS。中文资源工具的用法见安装指南。

