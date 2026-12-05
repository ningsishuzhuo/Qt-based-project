# C-04｜全流程与运行包验收报告

## 1. 基本信息

- 任务：C-04 全流程与运行包检查
- 负责人：Something710
- 审核人：ningsishuzhuo
- 目标提交：`8f1dc28` Fix C-03 result music and logo diagnostics
- 验收分支：`feature/C-04-full-flow-package-check`
- 平台：Windows x64
- 构建环境：Visual Studio 2022、Qt 6.12.0 MSVC 2022 64-bit
- 构建配置：Debug
- 日期：2026-11-25
- 运行包：本机临时 Debug 部署副本，非 A-06 正式运行包

## 2. 自动化测试

使用 Visual Studio 附带的 CTest 执行：

`ctest --test-dir build -C Debug --output-on-failure`

实际结果：

- 测试总数：10
- 通过：10
- 失败：0
- 总耗时：54.77 秒
- 结论：通过

测试目标：

- qt_port_platform
- qt_port_input_scene
- qt_port_menu_painter
- qt_port_ui_controller
- qt_port_game_window_ui
- qt_port_missing_assets
- qt_port_level_controller
- qt_port_audio_service
- qt_port_game_session
- qt_port_game_renderer

说明：测试在当前 Windows 开发环境中执行，运行时使用已配置的 Qt 环境。

## 3. 游戏流程实测

| 检查项目 | 实际结果 | 状态 |
| --- | --- | --- |
| 开场及主菜单 | 显示正常 | 通过 |
| 图片、字体及大厅音乐 | 正常 | 通过 |
| 设置页面及音量调节 | 正常，返回菜单正常 | 通过 |
| 三个角色的选择操作 | 均正常 | 通过 |
| 选角后进入冰原战斗场景 | 正常 | 通过 |
| 战斗画面、敌人行为及战斗音乐 | 正常 | 通过 |
| 结果页面及结算音乐 | 正常 | 通过 |
| 结果页面重新开始 | 正常 | 通过 |
| 再次进入游戏后的状态清理 | 正常 | 通过 |
| 快速重复点击 | 正常 | 通过 |
| Esc / F4 操作 | 正常 | 通过 |
| Alt+Tab 失焦及恢复 | 正常 | 通过 |

说明：本次确认三个角色均完成选择并进入战斗，不将其扩大记录为三个角色分别完成了完整战斗与结算。

## 4. 不同工作目录启动

操作：从项目构建目录指定程序路径，将工作目录设置为系统临时目录后启动。

实际结果：

- 程序正常启动。
- 开场和菜单正常显示。
- 图片、字体和音乐正常加载。

结论：通过。

## 5. 运行包与资源检查

### 5.1 原始构建目录

检查 `build/Debug`：

- `assets` 目录存在。
- 字体 `Type.ttf` 存在。
- 冰原场景、角色、敌人和 UI 图片资源存在。
- 以下音乐文件存在：
  - `boss战.mp3`
  - `大厅.mp3`
  - `普通战.mp3`
  - `角色选择.mp3`
- 资源文件总数：86。

检查 CMake 配置发现，`deploy_assets` 只复制 `assets`，没有自动执行 Qt 运行时依赖部署。原始构建目录缺少完整 Qt DLL 和平台插件，不能直接认定为自包含运行包。

### 5.2 临时 Debug 部署副本

从 `build/Debug` 复制文件到：

`%TEMP%\qt-port-c04-package`

使用 Qt 6.12.0 的 `windeployqt.exe` 执行：

`windeployqt --debug --compiler-runtime`

部署工具识别为 64 位 Debug 程序。已确认以下关键文件存在：

- `Qt6Cored.dll`
- `Qt6Guid.dll`
- `Qt6Multimediad.dll`
- `platforms\qwindowsd.dll`
- `multimedia\ffmpegmediaplugind.dll`
- `assets\Type.ttf`
- `assets\music\大厅.mp3`

已检查的插件目录包括：

- generic
- iconengines
- imageformats
- multimedia
- networkinformation
- platforms
- styles
- tls
- translations

四个音乐文件均存在。

部署工具输出的警告：

1. 未找到 `dxcompiler.dll` 和 `dxil.dll`，工具提示在使用 Direct3D 12 及相关功能时才可能受影响。
2. 未设置 `VCINSTALLDIR`，部署工具无法识别 Visual Studio 安装目录。
3. 跳过可选的 `qopensslbackendd.dll`。
4. 跳过系统 ICU 库。

以上警告如实记录；本次没有证据证明它们造成了程序运行故障。

### 5.3 隔离 Qt PATH 启动

在启动临时 Debug 部署副本时，先从 PATH 中移除 Qt 开发目录，程序启动正常。

随后进一步将启动进程继承的 PATH 限制为 Windows 系统路径，不包含 Qt 和 Visual Studio 开发目录。用户实际启动后反馈正常。

结论：当前电脑上的临时 Debug 部署副本通过隔离 Qt 开发环境 PATH 启动检查。

说明：这不等同于在另一台全新电脑上的实际运行验收。

## 6. 未执行项目

| 项目 | 状态 | 说明 |
| --- | --- | --- |
| 另一台电脑实际启动 | 未执行 | 尚未在另一台电脑验证 |
| A-06 正式运行包验收 | 未执行 | 当前使用本机临时 Debug 部署副本 |
| Linux 平台本轮实测 | 未执行 | 本次集中检查 Windows |
| macOS 平台实测 | 未执行 | 本次集中检查 Windows |

## 7. 交接事项

1. 原始 Windows 构建输出没有自动部署完整 Qt 运行时依赖。
2. 本次使用 `windeployqt` 手动生成临时 Debug 部署副本，并在当前电脑完成隔离 Qt PATH 启动测试。
3. A-06 正式运行包仍需检查 Qt DLL、平台插件、Multimedia 插件、音频解码依赖、字体、图片和音乐。
4. 建议 A-06 提供正式包后，在另一台电脑上进行实际启动验证。

## 8. 验收结论

本次已完成当前 Windows 开发环境下的自动化测试、游戏流程操作、不同工作目录启动、资源检查，以及临时 Debug 部署副本的隔离 Qt PATH 启动验证。

本次已执行项目均通过。另一台电脑实测、A-06 正式运行包验收及其他平台实测仍未执行。

本报告交由 A-06 汇总，不将未执行项目标记为通过。
