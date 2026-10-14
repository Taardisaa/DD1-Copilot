# 完整公开仓库：安装、构建与来源

版本：0.2.5；整理日期：2026-10-15。

## 合并后的结构

Copilot 自有历史继续使用 DD1-Copilot 的 main。私人开发快照中实际运行所需的组件经逐文件核对后纳入 `native/`。不将私人仓库整个提交历史混入公开历史；本机设置、存档、日志、SQLite 和同步冲突文件继续排除。

| 路径 | 内容 |
|---|---|
| `src/`、`tests/`、`scripts/` | 自有 MCP/Copilot、自动核对、测试与安装维护 |
| `plugins/dd1-copilot/` | 插件模板、技能与独立运行配置入口 |
| `native/Blindest-Dungeon/Source/` | 修改版 DLL/启动器源码、语言文件及 Prism 编译依赖 |
| `native/Blindest-Dungeon/LICENSE` | Vicorin 的原始 MIT 文本与署名 |
| `native/bin/` | 桥接 DLL、启动器、Prism DLL、构建清单和可随安装携带的第三方通知 |
| `native/prism-source-v0.18.2.tar.gz` | 未修改的 Prism 对应版本源码归档 |
| `native/manifest.json` | 来源基线、许可提交、完整文件哈希与二进制清单 |
| `artifacts/dd1-copilot-plugin.zip` | 可直接解压使用的 0.2.5 插件包；ZIP 哈希及使用方式见该目录 README |

旧私人仓库是合并前的备份，不再是运行或构建依赖。其他研究用 `references/` checkout 也不是常规游戏接口的依赖。可选存档解码仍需按原文档单独准备 DDSaveEditor/Java。

## 使用已编译组件

前提：Windows、Node.js 24+、自行安装的 Darkest Dungeon 1，以及使用者自己的存档。新原生饰品动作目前只对核对过的 Steam 构建开放。

```powershell
npm ci
npm run native:verify
.\scripts\install-native.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64' -CheckOnly
.\scripts\install-native.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64'
npm run plugin:package
.\scripts\configure-plugin.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64' -SaveDirectory 'C:\your-save\profile_2' -CampaignId 'my-campaign'
.\scripts\install-plugin.ps1
```

游戏必须关闭才能安装。先核对目标目录，安装脚本对已有文件备份、验证，再替换；发生复制错误时恢复本轮已写文件。`-CheckOnly` 不复制文件，不启动游戏。第三方通知随二进制一起安装。已安装用户单独更新 DLL 可使用 `deploy_agent_dll.ps1`，现在读取公开 `native/bin/` 与对应源码清单。

`configure-plugin.ps1` 参数以实际脚本为准；也可参考 [插件配置](006-codex-plugin.md)。刷新 Codex 后用自己配置的 `start_dd1_agent.cmd` 启动，不直接依赖他人的本地配置。

## 自行构建

安装 Visual Studio Build Tools 的 C++ x64 工具和 Windows SDK，再运行：

```powershell
.\scripts\build-native.ps1
npm run native:verify
```

构建入口编译 DLL 与启动器，更新 `native/bin/`、源码清单及原生包文件清单，不安装到游戏。源码、预编译依赖和必要语言文件都在此仓库。修改原生源码后应重新构建，不能只刷新外层 manifest 来冒充源码与 DLL 对应。

Prism 当前采用官方 0.18.2 预编译库；同版源归档及全部许可已随仓提供。自行重建 Prism 需其上游 CMake 构建工具和依赖，与重建 Blindest DLL 是两个不同过程。

## 发布边界与实机状态

Blindest 自身已获得 MIT 授权，保留 Vicorin 的署名及许可文本；Prism 继续适用 MPL-2.0 及其依赖的各自许可。源码、编译和安装验证与游戏内验收分开：本次整合不改变 0.2.4 中城镇当前生命“未核实”和新饰品接口“仍待实机验收”的状态。
