# macOS 视觉版 MCP（实验性）

在 macOS 14+、Node 24+、Xcode Command Line Tools 环境中，从仓库根目录执行：

```sh
# 需要 Tesseract、Python 3.10+、NumPy 和 OpenCV
python3 -c "import cv2, numpy"
tesseract --version
npm ci
npm run mac:build
# 可选，补充带时间的存档背景值。需要 Rust、Cargo 和网络
npm run mac:reader
node dist/copilot/mac-stdio.js
```

最后一行启动 stdio 服务，等待客户端消息。在 Codex 中可用以下命令注册一次，随后重启客户端：

```sh
codex mcp add dd1-mac --env DD1_PYTHON="$(command -v python3)" -- "$(command -v node)" "$PWD/dist/copilot/mac-stdio.js"
```

缺少依赖时，使用 `brew install tesseract`，在选定的 Python 虚拟环境执行 `python3 -m pip install numpy opencv-python-headless`。默认读取 Steam 库中 `_osx/Darkest.app/Contents/Resources/data`，其他安装位置可在注册时指定 `--env DD1_MAC_DATA="/完整路径/data"`。注册前确认当前 Python 能导入 cv2。

通过 Steam 启动一代。战斗读取请使用单屏 16:9 全屏、默认 HUD，已验证 1920×1080。需要给实际运行服务的宿主授予屏幕录制权限，操作时还需要辅助功能权限。运行 `build/dd1-window` 查看当前终端的权限和进程状态。不同宿主的权限可能不同。

## 调用方式

1. 调用 `dd1_observe`，可传 `{"focus":true}` 切回游戏。返回当前窗口的 JPEG、时间和令牌。图像可能包含存档名称，使用远程模型时客户端可以将图像发给模型。
2. 根据最新画面选择目标。以图片左上角为原点，将目标像素坐标分别除以图宽和图高。调用 `dd1_pointer`，例如 `{"kind":"hover","x":0.5,"y":0.5,"token":"从观察结果取得"}`。点击用 `click`。操作会移动系统鼠标。
3. 查看返回的新图。动画、提示框或切场景未完成时重新观察。操作后截图失败并不代表操作失败，禁止盲目重试。

令牌有效期 30 秒，每次使用或重新观察会使前一个令牌失效。输入要求游戏在前台且目标未被遮挡。令牌检查窗口身份和几何位置，无法检测内容变化。用户和 AI 交替操作时应重新观察。

## 读取当前战斗

调用 `dd1_combat`，可传 `{"focus":true}`。返回原始图像、操作令牌和 `structuredContent`。先看 `status` 与 `issues`，再核对 `actor`、`units`、`skills` 和 `highlightedEnemies`。悬停或点击之后再次调用本工具。每次调用只读取一个时点。

- `observed` 表示关键识别检查通过，并不保证所有单位数值完整。
- `partial` 表示部分缺失或来源冲突。优先看实时画面。若影响决策，重新观察。
- `unknown` 表示不能确认当前可行动角色。停止推断，不沿用旧目标。

详见[实战记录与字段来源](macos-combat.md)。运行 `npm run mac:test` 检查离线视觉与日志解析，用 Node 24 运行 `npm test` 检查原项目和令牌逻辑。仅支持前台鼠标操作，尚无按 ID 执行动作、自动结算核对或持续后台监控。Windows 入口保持独立。
