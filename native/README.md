# 原生游戏桥接组件

- `Blindest-Dungeon/`：基于 Vicorin/Blindest-Dungeon v0.10 的修改源码及构建依赖；上游基线、许可提交与文件哈希见 `manifest.json`。MIT 文本和署名位于其根目录 `LICENSE`。
- `bin/`：同一源码快照的 ddaccess.dll、DarkestAccess.exe、未经修改的 Prism 0.18.2 DLL、构建清单和完整第三方通知。
- `prism-source-v0.18.2.tar.gz`：Prism 官方 v0.18.2 原始源码归档，提供 MPL-2.0 源码获取方式；同版官方源码也见 https://github.com/ethindp/prism/releases/tag/v0.18.2 。Prism 全部许可证保存在 `Blindest-Dungeon/Source/Mod/lib/prism/LICENSES/`。

此目录不包含游戏本体、存档、日志、数据库或私人设置；不是对整个游戏的 MIT 授权。源码快照保留上游文件与本地修改，文件字节不经 Git 换行转换，以便核对编译清单。

`npm run native:verify` 核对原生包、DLL 和源码清单。重新编译用 `scripts/build-native.ps1`；首次安装用 `scripts/install-native.ps1 -GameDirectory <自己的 win64 目录>`。安装会备份并核对文件，不启动游戏。完整说明见 [安装与构建](../docs/architecture/008-complete-public-repository.md)。
