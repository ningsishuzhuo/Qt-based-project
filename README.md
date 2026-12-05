# Final Project（Qt 6 版）

本仓库是 EasyX 游戏 [Final-Project](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a) 的 Qt 6 迁移版。Logo、主菜单、选角、冰原战斗和结算都已迁移完成，程序能从开场一路打到结算页。

## 界面预览

![主菜单](docs/archive/evidence/b05/qt_main_menu.png)

主菜单，Windows 实机截图。

![战斗与小地图](docs/archive/evidence/b05/qt_minimap_hud.png)

冰原战斗中按住 Tab 打开小地图，HUD 显示生命、护甲、能量和大招图标。

## 玩法与操作

流程是 Logo → 主菜单 → 选角 → 冰原战斗 → 结算。菜单、选角和设置页用鼠标点按钮，战斗中用键鼠操作。按键映射在 `src/platform/input_state.cpp`。

| 操作 | 按键 |
| --- | --- |
| 移动 | W A S D 或方向键 |
| 攻击 | 鼠标左键，朝鼠标位置出手 |
| 角色大招 | Q 或 Shift |
| 冲刺 | 按住空格，同时要有移动方向 |
| 小地图 | 按住 Tab |
| 返回主菜单 | Esc（在主菜单和 Logo 阶段按下会退出程序） |
| 退出程序 | F4 |

冲刺期间移动速度翻倍并持续消耗能量，最长 3 秒，结束后冷却 1.5 秒。三位角色的大招都持续 10 秒，结束后冷却 20 秒。

### 角色

三位角色的名称和初始数值定义在 `src/game/game_types.cpp`，行为实现在 `src/game/game_session.cpp`。

- **月神（阿尔忒弥斯）**：生命 15、护甲 6、能量 150。按住左键蓄力，松开后落下月雨；蓄力越久范围越大，伤害和能耗也越高。大招期间左键改为火球。命中敌人时有 30% 概率把敌人关进魔法囚笼，囚笼内的敌人移动变慢、出手间隔变长。
- **太阳神（阿波罗）**：生命 5、护甲 8、能量 100。左键是近身斩击，10% 概率打出三倍伤害。大招期间每次斩击还会放出一道剑气。每命中三次，第四次伤害翻倍并消耗 2 点能量。
- **爱神（阿芙洛狄忒）**：生命 10、护甲 6、能量 250。左键发射子弹。大招期间每次射出两发，并每 5 秒回复 1 点生命。护甲耗尽时受伤，有 30% 概率触发净化，净化期间移动加快。

### 冰原关卡

正式关卡是一张 3200×2400 的冰原地图，开局生成 40 个矿工和 10 个大雪猿。默认设置下，开局只有离玩家最近的 6 个敌人存活，其余直接记为死亡。场上同时可见的敌人有上限：没有 Boss 时 5 个矿工加 2 个大雪猿，Boss 出现后 4 个矿工加 1 个大雪猿。

- **普通敌人**：矿工，生命 5，远程射击。
- **精英敌人**：大雪猿，生命 10，近身冲撞后砸出冲击波；生命降到一半以下后进入破损状态，移动加快，冲击波范围更大。
- **Boss**：雪山大猿王，生命 250，会放环形和螺旋弹幕，咆哮后朝玩家方向放出一排冰刺。

非 Boss 敌人的存活数降到 5 个以下时进入 Boss 阶段：场上只保留 Boss，再整波补上 40 个矿工和 10 个大雪猿，同时在镜头内生成雪山大猿王。Boss 阶段清空全部敌人算胜利，玩家生命归零算失败。结算页在 3 秒后接受按键，按任意键回到主菜单。

## 运行与构建

本地构建需要 CMake 3.21 以上、C++17 编译器和 Qt 6。CMake 的最低 Qt 版本条件是 6.4，团队与 CI 验证的是 6.12.0。在已激活 Qt 套件的终端里执行：

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Debug --parallel 2
ctest --test-dir build -C Debug --output-on-failure
```

构建产物是 `build/final_project_qt`，MSVC 多配置构建为 `build/Debug/final_project_qt.exe`。加 `--minimal` 启动会进入单敌人联调流程，此时只能选月神。

正式运行包由两个脚本生成：

- Windows：`tools/package_windows.ps1`，先完成 Release 构建，再执行 `pwsh -File tools/package_windows.ps1 -BuildDir build -Config Release -OutDir dist/FinalProjectQt-windows-x64`。
- macOS：`tools/package_macos.sh`，先把 `QT_PREFIX` 设为本机 Qt 套件目录，再执行 `bash tools/package_macos.sh --build-dir build-release --out-dir dist/FinalProjectQt-macos --qt-prefix "$QT_PREFIX"`。

素材校验用 `python3 tools/verify_assets.py`。Qt 安装、编译器要求和各平台完整命令见 [构建与运行](docs/BUILDING.md)。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `src/app/` | 窗口、场景切换、输入分发和 30 ms 更新调度 |
| `src/platform/` | 输入状态、坐标变换和资源定位 |
| `src/game/` | 玩家、敌人、攻击、碰撞、掉落和胜负判定 |
| `src/game/level/` | 冰原地图、障碍、出生点和波次阶段调度 |
| `src/render/` | 地图、角色、特效、HUD 和小地图绘制 |
| `src/ui/` | 主菜单、选角和设置页 |
| `src/audio/` | 音乐播放、切歌和音量 |
| `assets/` | 原版 86 个图片、GIF、MP3 和字体素材 |
| `tests/` | Qt Test 测试，共 10 个 CTest 目标 |
| `tools/` | 素材校验脚本和 Windows、macOS 打包脚本 |
| `docs/` | 构建、架构、编码、接口文档和阶段过程归档 |

### 扩展入口

- **新关卡**：在 `src/game/level/level_definition.h` 的 `LevelDefinition` 里定义出生点、障碍和波次，在 `src/game/level/level_controller.cpp` 里组装生成与阶段调度，冰原地形在 `src/game/level/icefield_layout.cpp`。
- **新角色**：在 `src/game/game_types.cpp` 接入 `CharacterId` 和 `characterDefinition()`，在 `src/game/game_session.cpp` 写角色行为，再补 `src/ui/menu_painter.cpp` 的选角资源和 `src/render/game_renderer.cpp` 的绘制资源。
- **新敌人**：在 `src/game/game_types.cpp` 接入 `EnemyKind`、`EnemyTier` 和 `enemyDefinition()`，在 `src/game/game_session.cpp` 写运行时行为与命中规则，生成配置放 `src/game/level/level_controller.cpp`，绘制放 `src/render/world_entity_renderer.cpp`。

## 已知限制

下面这些来自 [A-06 交付与验收汇总](docs/archive/reports/A06_DELIVERY_SUMMARY.md)，都还没有关闭。

- macOS 打包出的 App 没有在有图形会话的机器上跑过，桌面运行、不同工作目录启动和实际音频都待验证。
- Windows 正式运行包还没有在未装 Qt 和开发工具的干净电脑上验收，Windows runner 上的最新提交检查和正式包生成也待完成。
- 原版 EasyX 工程的完整实战对照没有做，Qt 版与原版同状态的逐项截图对照也缺。
- 三个角色各自通关一遍的实测没有做；C-04 报告只确认三个角色都能选中并进入战斗。
- B-05 的死亡画面修复后还没有实拍复核，不同 DPI 下的画面未覆盖；Debug 构建在阶段切换时出现过短暂停顿，根因未测量，Release 下未复现。
- D-05 的逻辑回归 Issue #26 仍开放：新增角色或新增敌人类型没有沿真实的选角和关卡入口实测过，A-06 的扩展演练只覆盖了既有敌人类型和既有关卡配置。D-05 报告记录的当轮本地全量 CTest 是 7/10，三个独立目标重跑仍失败，根因未确定；A-06 在 macOS Qt 6.12.0 上的全量 CTest 是 10/10。
- 本机 Release 构建在 `src/game/game_session.cpp` 和 `src/render/world_entity_renderer.cpp` 里还有历史警告。

## 文档导航

开发与构建文档：

- [构建与运行](docs/BUILDING.md)
- [架构规范](docs/ARCHITECTURE.md)
- [编码与验收规范](docs/CODING_STANDARD.md)
- [骨架与迁移接口契约](docs/MIGRATION.md)
- [协作流程](CONTRIBUTING.md)
- [仓库执行规则](AGENTS.md)
- [素材记录](docs/asset-baseline.json)

阶段过程与验收归档：

- [A-06 交付与验收汇总](docs/archive/reports/A06_DELIVERY_SUMMARY.md)
- [验收清单](docs/archive/reports/ACCEPTANCE.md)
- [B-05 视觉回归与清理报告](docs/archive/reports/B05_VISUAL_REGRESSION_REPORT.md)
- [C-04 验收报告](docs/archive/reports/C-04-ACCEPTANCE-REPORT.md)
- [D-05 逻辑回归与扩展入口报告](docs/archive/reports/D05_LOGIC_REGRESSION_REPORT.md)
- [第一阶段任务顺序与 Issue 完成指南](docs/archive/tasks/WORKFLOW.md)

## 致谢

玩法、数值和素材都来自原版 [Final-Project](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a)，感谢原作者的工作。
