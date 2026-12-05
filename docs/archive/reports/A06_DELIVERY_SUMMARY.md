# A-06 交付与验收汇总

## 交付概览

Issue #12 的交付基于 `main` 的 `6383a6c` 和 A-06 分支改动。T1 审计了模块边界与生命周期，T2 演练了关卡配置扩展，T3 整理了构建并提供 Windows 与 macOS 打包入口。本页汇总证据与待验收项。复现命令和逐项状态分别见 [构建与运行](../../BUILDING.md) 和 [验收清单](ACCEPTANCE.md)。

## 依赖、所有权与接口

- `qt_port_game`（含 `src/game/level/`）仅链接 `Qt6::Core`，不依赖 QWidget、QPainter、QMediaPlayer 或 app、render、ui、audio。审计未发现跨模块可写全局变量。统一调度使用 `GameWindow::m_timer` 的单一 30 ms QTimer。
- `GameWindow` 成员逆序析构，定时器、UI、场景控制器和音频均早于 AssetStore 释放。`closeEvent` 和析构函数停止定时器及音频。T3 明确注释释放顺序，并连接 `AudioService::errorOccurred` 记录去重后的错误。见 [GameWindow 声明](../../../src/app/game_window.h)。
- T3 移除应用目标对 `Qt6::Multimedia` 的冗余直链、集中渲染器源文件并更新测试注释。见 [CMakeLists.txt](../../../CMakeLists.txt)。
- `simulationStep` 和 `simulationInput` 仍供 QSignalSpy 测试使用。`UiController::update` 当前返回空列表，保留页面契约。保留 `hoveredHit`、`pressedHit` 和音量 UI 镜像缓存。公共入口见 [迁移契约](../../MIGRATION.md)。

## 扩展入口与 T2 演练

| 扩展对象 | 接入位置 |
| --- | --- |
| 关卡 | [LevelDefinition](../../../src/game/level/level_definition.h) 定义出生及波次配置，[LevelController](../../../src/game/level/level_controller.cpp) 组装生成与阶段调度，由 SceneController 启动会话。 |
| 角色 | 在 [游戏类型与定义](../../../src/game/game_types.cpp) 接入 `CharacterId` 与 `characterDefinition()`，在 [GameSession](../../../src/game/game_session.cpp) 实现角色行为，并接入选角和绘图资源。 |
| 敌人 | 沿用 [游戏类型与定义](../../../src/game/game_types.cpp) 的 `EnemyKind`、`EnemyTier` 与 `enemyDefinition()`，接入 GameSession 的运行时行为与命中规则，再由 LevelController 配置生成并接入绘图资源。 |

T2 在独立工作树以 `6383a6c` 为基线，只临时修改 `level_controller.cpp`。将 `IcefieldMinimal` 的玩家出生点由 `(1600,1200)` 改为 `(1610,1200)`，普通/精英数量由 `1/0` 改为 `0/1`，生成敌人由 `Miner/Normal` 改为 `SnowApe/Elite`。Qt 6.12 构建成功，经 `SceneController → LevelController → GameSession` 启动，实测玩家在 `(1610,1200)`，唯一一只 `SnowApe/Elite` 在 `(1810,1200)`。只改敌人类型而未同步数量的配置被契约校验拒绝。

演练期间 `game_window.*`、`scene_controller.*` 和 `main.cpp` 零修改。恢复正式配置后 CTest 10/10 通过（39.96 秒），独立工作树无残留。演练范围为既有敌人类型与关卡配置，新增角色和新增敌人类型仍待实测。

## 正式运行包与 CI

| 检查 | 结果 |
| --- | --- |
| macOS Qt 6.12.0 素材与 Release | 素材校验 86/86，干净构建成功，CTest 10/10（38.84 秒）。 |
| macOS App 内容 | [脚本](../../../tools/package_macos.sh) 产出 `FinalProjectQt.app`。严格签名验证通过，`otool -L` 检查了 `@rpath`，确认有 `libqcocoa.dylib`、`libffmpegmediaplugin.dylib`、assets 链接、字体与四首 MP3。 |
| macOS App 桌面运行 | 本机无可用图形会话。从 `/tmp` 直接启动退出 `-6`，日志涉及不可用的 PasteBoard / hiservices-xpcservice 连接。桌面运行和不同工作目录启动均待验证。 |
| Windows Release | [Windows 脚本](../../../tools/package_windows.ps1) 部署运行库和 Multimedia 插件并校验关键文件。[Qt build 工作流](../../../.github/workflows/build.yml) 在打包后隔离 Qt SDK，校验关键文件并检查 Qt DLL 和插件能否加载，通过后上传 `FinalProjectQt-windows-x64`。本轮修复待 Windows runner 验证。 |
| Windows CTest | 10 个目标自动部署对应配置的 Qt DLL 和 offscreen 插件，缺素材测试使用独立目录。CI 隔离 Qt SDK 路径后分别运行 Debug 与 Release 全量测试。 |
| macOS CI | [现有工作流](../../../.github/workflows/qt-macos-b03.yml) 使用 `macos-15-intel` 和 Qt 6.12.0。本机打包验证独立于 CI。 |

## 下游验收汇总

| 任务 | 已有证据 | 剩余范围 |
| --- | --- | --- |
| B-05，#17 已关闭 | Windows 实测主菜单、战斗 HUD/小地图及胜负画面，针对性 Alpha 修复后 CTest 10/10。见 [视觉回归报告](B05_VISUAL_REGRESSION_REPORT.md)。 | 修复后死亡画面实拍、不同 DPI、原版同状态逐项对照；Debug 短暂停顿根因未测量，报告记录 Release 未复现。 |
| C-04，#21 已关闭 | 目标 `8f1dc28`，Windows Debug CTest 10/10；三角色均完成选择并进入战斗，设置、切歌、结算与重开已检查。构建产物验证了不同工作目录启动，临时 Debug 包通过本机隔离开发 PATH 启动。见 [C-04 报告](C-04-ACCEPTANCE-REPORT.md)。 | 另一台电脑与 A-06 正式 Release 包待验收。报告未覆盖三个角色分别通关。 |
| D-05，#26 仍开放 | PR #52（`Refs #26`）已合入。逻辑定向测试通过，当轮本地全量 7/10，三个独立目标重跑仍失败，根因未确定。报告记录较早提交的三平台 CI 通过。见 [逻辑回归报告](D05_LOGIC_REGRESSION_REPORT.md)。 | 固定原版完整实战及 Qt 对照、沿真实选角/关卡入口新增角色或敌人类型。T2 提供既有关卡配置的补充证据。 |

## 已知问题与未执行项

- 本机 Release 构建仍有 `game_session.cpp` 和 `world_entity_renderer.cpp` 的历史警告，本次改动文件无新增警告。
- macOS 需要在有图形会话的机器上验收打包后的桌面运行、不同工作目录与实际音频。
- Windows runner 的 A-06 最新提交检查、正式包生成及干净机器验收待完成。原版实战对照和视觉复核缺口见上表。

## @Something710 复核清单

- [ ] 对照 A-06 PR 最新提交核对 Windows/Linux 构建和测试记录、Windows Release 部署及上传日志，记录 Actions 运行链接和提交。
- [ ] 下载对应运行的 `FinalProjectQt-windows-x64`，核对程序、Qt DLL、`platforms/qwindows.dll`、Multimedia 插件、FFmpeg 解码依赖、中文路径素材、字体和四首 MP3。
- [ ] 在另一台未装 Qt 和开发工具的 Windows x64 电脑完整解压。从包目录和系统临时目录分别启动，记录 Windows 版本、启动方式及结果。
- [ ] 走通 Logo → 主菜单 → 选角 → 正式冰原，检查窗口响应和关闭，以及图片、字体、菜单/选角/普通战/Boss 音乐、音量和退出停止。记录覆盖到的角色、阶段、结算及重开路径，附截图或录屏。
- [ ] 对照构建说明、扩展演练和逐项验收记录，在 PR 留下审核结论。按 [协作安排](../tasks/WORKFLOW.md) 由 @Something710 担任 A-06 唯一指定非作者审核人，正式包复核结果回填 [验收清单](ACCEPTANCE.md)。
