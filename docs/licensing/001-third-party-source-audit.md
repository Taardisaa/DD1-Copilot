# 第三方源码许可审计

初次审计：2026-09-26；更新核查：2026-10-15。

## 当前结论

Blindest Dungeon 上游已于 2026-10-14 加入根目录 MIT 许可证，原先缺少标准再发布授权的限制已解除。MIT 允许发布其自身源码及编译派生物，条件包括保留 Vicorin 的版权署名和完整许可文本。DD1 Copilot 的自有部分继续使用根 MIT；Prism 等依赖保留各自的许可，不将完整组件统一重标为 MIT。

依照用户将私有开发快照整合为完整 public 的要求，运行必需的修改源码、语言文件、编译依赖与二进制纳入 `native/`，保留现有 DD1-Copilot 公共历史和来源清单。游戏本体、个人设置、存档、SQLite、日志和冲突文件不进入发布内容。独立 fork 不再是工程发布的必要步骤；来源历史通过固定上游基线和许可提交引用保留。

## MIT 核查证据

- 上游：https://github.com/Vicorin/Blindest-Dungeon
- 本地修改源码基线：v0.10，`8b2d11bb48067957a7b1f48dfbe62bf76142e0f4`。
- 新增 LICENSE 提交：`f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7`，提交信息 `Create LICENSE`，UTC 时间 `2026-10-14T00:32:52Z`。
- 固定版本文本：https://github.com/Vicorin/Blindest-Dungeon/blob/f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7/LICENSE
- GitHub REST `/license` 返回识别结果 `MIT`；全文署名 `Copyright (c) 2026 Vicorin`。
- 许可证 Git blob：`d21227d7637918253531c15eafd61ad0642725f8`。
- 原文本 SHA-256：`E71ADDBC5665E34A7AD24D1C8C4F5756F8D2D3D1EF7072768F42523DF92E3C28`。
- 原文分别保存在 `licenses/Blindest-Dungeon-MIT.txt` 与 `native/Blindest-Dungeon/LICENSE`；二者逐字节一致。

新增许可与升级游戏适配不是同一操作：本次保留已经使用的源码基线及本地修改，不自动合并上游 0.11 系列运行逻辑。构建/安装及实机边界见 [完整公开仓库](../architecture/008-complete-public-repository.md)。

## 原核查的历史背景

2026-09-26 时尚未发现根 LICENSE，当时仅凭 v0.10 的“正式开源、可检查和修改”声明，未公开派生源码/DLL。这是当时的工程发布边界；2026-10-14 新 MIT 已为当前整合提供明确许可证。旧实验记录保留其当时结论，不代表当前仍被授权问题阻挡。

## Blindest 所带 Prism

`Source/Mod/lib/prism/NOTICE` 将 Prism 自身标为 MPL-2.0。其 `LICENSES` 目录还分别保留：

| 组件 | 已记录许可证 |
|---|---|
| Prism | MPL-2.0 |
| simdutf | Apache-2.0 |
| Moderncom | MIT |
| dr_wav | public domain 选项 |
| Djinni support library | Apache-2.0 |
| concurrentqueue | Simplified BSD |
| {fmt} | MIT |

这些许可证解决各自组件的使用和再发布问题，但不能反向覆盖 Blindest Dungeon 自己编写的源文件。未来发布 fork 或 DLL 时应保留 Prism 的 `NOTICE` 和完整 `LICENSES` 目录，并根据 MPL-2.0 保留相应源码文件的许可状态。

## 其他参考项目

| 项目 | 状态 | 当前使用方式 | 发布影响 |
|---|---|---|---|
| Darkest Dungeon Save Editor | MIT | 可选的外部 JAR；本仓不分发 | 保留来源说明即可；若以后打包 JAR，随包保留 MIT 文本和署名 |
| DarkestDungeonBot | MIT | 仅作设计参考；未复制源码 | 当前无打包义务，保留来源说明 |
| darkest-dungeon-mcp | 源码 ISC；知识数据 CC BY-NC-SA 4.0 | 仅作接口和架构参考；知识 JSON 未采用 | 不把其知识数据混入 MIT 发布物；若以后采用，需单独署名、非商业和相同方式共享 |

上述三个参考源码树及其二进制不随仓分发；Blindest 运行组件另在 native 发布。

## npm 依赖

项目通过 `package.json` 和锁文件声明依赖，并未把 `node_modules` 提交到仓库：

| 包 | 已安装版本 | 许可证 |
|---|---:|---|
| `@modelcontextprotocol/server` | 2.1.0 | MIT |
| `zod` | 4.6.5 | MIT |
| `@types/node` | 24.13.6 | MIT |
| `tsx` | 4.23.15 | MIT |
| `typescript` | 5.9.3 | Apache-2.0 |

源码仓发布可以继续使用根 MIT；npm 安装得到的依赖仍分别服从其原许可证。若以后制作包含 `node_modules` 的离线安装包，应将对应许可证文本和必要通知一并收集到发布物中。

## 发布检查表

- [x] 根 MIT 明确只覆盖 DD1 Copilot 原创部分。
- [x] `THIRD_PARTY_NOTICES.md` 列出直接依赖、参考项目和 Blindest/Prism 边界。
- [x] `.gitignore` 排除其他参考 checkout、临时构建、本机配置、日志和存档；对审核的 native 二进制作精确例外。
- [x] 第三方源码和二进制按 native 目录及来源清单单独列明。
- [x] 上游已加入标准 MIT，保留固定版本许可原文及署名。
- [x] 采用单一公开仓库的独立 native 目录，记录上游基线、许可提交，保留署名、Prism NOTICE 和 LICENSES。
- [x] 发布原生源码/构建入口/文件哈希与配套 DLL；下次游戏内验收独立进行。
