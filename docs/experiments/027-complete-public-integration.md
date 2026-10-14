# 0.2.5：私人快照整合为完整 public

日期：2026-10-15。

## 许可与来源

上游 Vicorin/Blindest-Dungeon 在 `f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7` 加入根 MIT（2026-10-14），许可原文及 Git blob/哈希已核对。此变更解除原先 Blindest 自身代码的再发布许可缺口；Prism 等组件仍保留其各自许可。

整合来源为私有快照 `a325110788582cc40a0fad08b8977a8cede40535` 的原生文件；先核对其 59 个 Mod 源文件与 0.2.4 DLL 的编译清单，再将必需源码/依赖复制到公开 `native/Blindest-Dungeon`。公开仓库原有历史保留，私有仓库提交历史、本机设置、游戏本体、存档、SQLite、原始日志、冲突文件和过时安装包不混入。

Prism 0.18.2 Windows x64 官方 ZIP SHA-256 为 `31C02E3EF2260B4D3B11FB00132F8EB12BC147B5FB17031B580670B117BA7D23`；release DLL 与本地依赖逐字节哈希一致：`CB9712E11AF9EBE96457DBF8F5DAAD4A6C359AE1F59CDF2663282B3A9CC9759C`。随仓保留同版官方源码归档及全部原始通知和许可证。

## 结构与入口

- 公开 `native/` 包含修改源码、语言文件、Prism 编译依赖、DLL/启动器、对应源码归档、完整文件清单及安装通知。
- `build-native.ps1` 同时编译 DLL 与启动器并核对文件清单；编译不再自动写开发者游戏路径。
- `native-manifest.mjs` 核对完整原生包及 DLL 对应的源码，不允许只刷新外层清单掩盖源文件和 DLL 不一致。
- `install-native.ps1` 支持预览、首次安装、既有文件备份/校验以及失败回滚；安装第三方通知，不启动游戏。
- 原 DLL 更新脚本和游戏版本探测改为使用公开目录。
- 插件 0.2.5 重新生成，ZIP 带隐藏清单；既有存档绑定仍由使用者本机配置负责。

## 验证结果

- TypeScript 检查及构建通过；完整 165 项测试通过，没有失败或跳过。
- 新增原生包缺文件/改源码/改 DLL 拒绝测试，及假游戏目录的安装预览、首次安装、旧文件备份测试。
- 从公开目录源码重新编译 DLL 和启动器成功；`native/bin/ddaccess.dll` SHA-256：`5B8FC18C17C80E47A7A8136442859ED757D31D9F5DACCD773567ACA1BC8F2241`；启动器：`B4CF7B4B92504CB907B63C3DF27345A1B88FE9FED874CF7F7CDCD458A2892FCF`。编译路径/时间/版本信息可使二进制哈希变化，不要求与旧构建逐字节一致。
- 从 Git 暂存内容导出干净目录，独立核对 104 个原生包文件与 59 个 Mod 源文件成功；不依赖研究用 references checkout。
- 插件 ZIP 共 1,050 个条目，隐藏 `.codex-plugin/plugin.json` 和 `.mcp.json` 均存在；排除原生二进制、日志、SQLite 和本机配置，ZIP 哈希见 `artifacts/README.md`。
- 真实游戏目录仅执行安装 `-CheckOnly`；本次未启动游戏或替换真实游戏文件。城镇生命及原生饰品仍沿用前一轮的实机验收边界。

整合后运行/构建只需 DD1-Copilot 完整 public 及用户自己的游戏、存档和标准工具链。旧 private 保留为整合前备份，不再是运行依赖。安装方法见 [完整仓库说明](../architecture/008-complete-public-repository.md)。
