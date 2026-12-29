# macOS 视觉版 MCP（实验性）

在 macOS 14+、Node 24+、Xcode Command Line Tools 环境中，从仓库根目录执行：

```sh
npm ci
npm run mac:build
node dist/copilot/mac-stdio.js
```

最后一行启动 stdio 服务，等待客户端消息。在 Codex 中可用以下命令注册一次，随后重启客户端：

```sh
codex mcp add dd1-mac -- "$(command -v node)" "$PWD/dist/copilot/mac-stdio.js"
```

通过 Steam 启动一代，保持游戏窗口在单个显示器内可见。需要给实际运行服务的宿主授予屏幕录制权限，操作时还需要辅助功能权限。运行 `build/dd1-window` 查看当前终端的权限和进程状态。不同宿主的权限可能不同。

## 调用方式

1. 调用 `dd1_observe`，可传 `{"focus":true}` 切回游戏。返回当前窗口的 JPEG、时间和令牌。图像可能包含存档名称，使用远程模型时客户端可以将图像发给模型。
2. 根据最新画面选择目标。以图片左上角为原点，将目标像素坐标分别除以图宽和图高。调用 `dd1_pointer`，例如 `{"kind":"hover","x":0.5,"y":0.5,"token":"从观察结果取得"}`。点击用 `click`。操作会移动系统鼠标。
3. 查看返回的新图。动画、提示框或切场景未完成时重新观察。操作后截图失败并不代表操作失败，禁止盲目重试。

令牌有效期 30 秒，每次使用或重新观察会使前一个令牌失效。输入要求游戏在前台且目标未被遮挡。令牌检查窗口身份和几何位置，无法检测内容变化。用户和 AI 交替操作时应重新观察。

## 验证和限制

在 Apple Silicon、macOS 15.1、Steam 一代 Intel 版上验证了窗口截图、通过鼠标点击 Campaign 展开列表、MCP 的初始化、观察与指针调用。未进入战役测试。自动化回归用 Node 24 运行 `npm test`。

本接口按需截取画面。英雄、敌人和背包等信息由多模态客户端根据可见内容判断。没有接入 Windows DLL 的结构化事件、按 ID 施放技能、自动结算核对与战役记忆。暂不支持键盘、拖拽、跨屏窗口和后台输入。Windows 入口保持独立。
