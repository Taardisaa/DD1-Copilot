# 参考项目清单

这些研究用 checkout 保持为彼此独立的 Git 仓库。运行必需的修改版 Blindest 已在 MIT 许可核对后单独纳入 `native/Blindest-Dungeon/`；构建与安装使用该公开快照。

| 项目 | 本地目录 | 当前提交 | 许可证/状态 | 用途 |
|---|---|---|---|---|
| Blindest Dungeon | `Blindest-Dungeon`（研究）；`../native/Blindest-Dungeon`（发布） | 基线 `8b2d11bb48067957a7b1f48dfbe62bf76142e0f4` | 上游 MIT，2026-10-14 许可提交 `f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7`；Prism 另保留 MPL-2.0 等 | 运行时内存、UI 语义、SDL 输入与事件 |
| darkest-dungeon-mcp | `darkest-dungeon-mcp` | `4eea9d6a0e875a7095e130e44adbecce6ad33b68` | 源码 ISC；部分知识数据 CC BY-NC-SA 4.0 | MCP、状态标准化、游戏定义与本地化 |
| DarkestDungeonSaveEditor | `DarkestDungeonSaveEditor` | `13fa97a28b9f405a85d93ba05fc9bad269b3c7da` | MIT | DSON 存档格式和解码器 |
| DarkestDungeonBot | `DarkestDungeonBot` | `0093986c5c0fbba9da26f6c65456d11b418ec77d` | MIT | 存档轮询、输入控制和失败案例 |

## DDSaveEditor 运行包

- 发布版：`v0.0.70`
- JAR 位置：`darkest-dungeon-mcp/tools/DDSaveEditor.jar`，该文件由上游 `.gitignore` 排除；
- SHA256：`FD7A052F5DA21FDE991893BC3D5AE9B03DBC59A9002B206388C3396199E10B90`；
- Java：使用 Mathematica 自带的 64 位 Java 8；
- 中文路径兼容：通过 `../scripts/prepare_decoder.ps1` 制作纯 ASCII 临时运行副本。

## 使用边界

- v0.10 release 已明确项目正式开源，并允许任何人检查或以任何方式修改代码，因此本地修改、构建和集成无需再等待授权；
- 2026-10-15 复核新增根 MIT，原先缺少再发布授权的限制已解除；修改源码、DLL 和来源清单纳入 `native/`，保留上游署名和各组件许可，证据见 [`docs/licensing/001-third-party-source-audit.md`](../docs/licensing/001-third-party-source-audit.md)；
- `darkest-dungeon-mcp/data/knowledge` 中的非商业、相同方式共享条款与 ISC 源码条款分开处理；
- 本项目第一版不采用参考 Bot 的硬编码战斗策略。
