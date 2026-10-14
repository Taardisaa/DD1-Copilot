# 预编译 Copilot 插件

`dd1-copilot-plugin.zip`：0.2.5 的独立运行插件，含编译后的 MCP、生产 npm 依赖、原始许可证、隐藏插件清单和技能。共有 1,050 个 ZIP 条目，SHA-256：

```text
3234592B3C01F8389290417A86FFD990117C871F057A6B474D89FDF7FBCA5FB2
```

解压后的根目录为 `dd1-copilot/`。将该目录放到本仓 `build/dd1-copilot/`，再配置游戏/存档并执行 `scripts/install-plugin.ps1`。也可自行运行 `npm ci`、`npm run plugin:package` 重新生成。ZIP 不包含游戏侧二进制、存档、数据库或本机设置；原生组件另在 `native/` 安装。
