![DesktopTilt：桌面后退一步，右侧是打开的窗口，下方是虚拟桌面](docs/overview.jpg)

# DesktopTilt

[English](README.md)

Windows 上的另一种 Win+Tab。整个桌面后退一步、侧过身来，画面保持实时，右侧留给打开的窗口，下方留给虚拟桌面。选中一个，桌面就带着它回到眼前。

支持 64 位（x64）的 Windows 11 24H2 及以上版本。界面有简体中文和英文，跟随 Windows 的显示语言，也可以在设置中指定。[下载](https://github.com/helloyork/DesktopTilt/releases/latest)

## 功能

- **实时画面**：桌面后退之后仍在动，窗口卡片也是。动画的起点和终点与屏幕画面完全重合。
- **窗口**：单击卡片即可切换到对应窗口，最小化的窗口也会还原。卡片上的叉用于关闭窗口；图钉把窗口固定到单独的一列，在每个虚拟桌面都能看到。
- **虚拟桌面**：单击下方的缩略图切换桌面，概览保持打开。加号用于新建桌面；缩略图上的叉用于关闭桌面，其中的窗口会移到相邻的桌面。
- **像 Alt+Tab 一样使用 Win+Tab**：按住 Win，按 Tab 选到需要的窗口，松开即切换。
- **键盘操作**：W / S 选择窗口，A / D 切换桌面，Tab 或空格切换到所选窗口，Esc 返回。所有按键均可更改。
- **自由调整**：画面中各部分的大小、位置、角度、间距和动画时长都能调，旁边就有预览按钮。更改自动保存，无需重启。

## 按键

| 按键 | 作用 |
|---|---|
| Win+Tab，或 Win+Shift+Q | 打开或关闭概览 |
| 按住 Win，再按 Tab 或 Shift+Tab | 选择下一个或上一个窗口，松开 Win 后切换 |
| W / S | 选择上一个或下一个窗口 |
| 空格 | 切换到所选窗口 |
| Tab | 切换到所选窗口；未选择窗口时返回桌面 |
| A / D | 切换到左侧或右侧的桌面 |
| Esc，或单击桌面预览 | 返回 |
| 滚轮 | 窗口较多时滚动窗口列表 |

这些单个按键只在概览打开时由 DesktopTilt 使用。如需让 Win+Tab 恢复为系统的任务视图，请在设置中关闭「使用 Win+Tab 打开概览」。

## 安装

从 [Releases](https://github.com/helloyork/DesktopTilt/releases/latest) 下载 `DesktopTilt-Setup-…-x64.exe`。运行后点「安装」，在管理员权限提示中选「是」，完成后点「启动 DesktopTilt」。程序没有主窗口，只在任务栏右下角显示托盘图标，右键单击图标可以打开设置或退出。

- 安装程序还没有数字签名，Windows 可能提示「Windows 已保护你的电脑」：点「更多信息」，再点「仍要运行」。管理员权限提示里显示「未知发布者」也是这个原因。每个版本的 `SHA256SUMS.txt` 里有安装程序的校验值。
- 文件装在 `%ProgramFiles%\DesktopTilt`，开始菜单和「设置 → 应用」中出现 DesktopTilt。
- 安装后在登录时以管理员权限启动，不弹提示，因此以管理员身份运行的程序在前台时 Win+Tab 照样可用。不想随 Windows 启动，在安装程序中关闭「登录时启动」。
- 更新：运行新版本的安装程序，点「更新」，设置不变。
- 卸载：在「设置 → 应用」中卸载，设置会一并删除。

## 使用须知

- 概览只显示在主显示器上。
- 独占全屏的游戏在前台时，Win+Tab 仍由系统处理，因为概览无法显示在它上方。
- 其他程序的截图和录屏中看不到概览：它需要对截图隐藏自己，否则会在实时画面里看到自己。
- Windows 没有公开切换、新建和关闭虚拟桌面的接口，DesktopTilt 使用的是系统内部接口。如果某次 Windows 更新改动了它，在新版本发布之前，下方只会显示当前桌面，其他功能不受影响。
- DesktopTilt 不使用网络。

## 构建

需要 Visual Studio 2022 或更新版本的 C++ 生成工具（含 Windows SDK），没有其他依赖。

```
powershell -ExecutionPolicy Bypass -File build.ps1
```

生成 `bin\DesktopTilt.exe`、`bin\DesktopTiltSettings.exe`，以及包含这两个程序的安装程序 `bin\DesktopTiltSetup.exe`。实现方式和测试方法见[开发说明](docs/development.md)，各版本的变化见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 许可证

[Mozilla Public License 2.0](LICENSE)。设置程序和安装程序的界面使用 [Micula](https://github.com/Tianming-Wu/micula)（MIT）制作。
