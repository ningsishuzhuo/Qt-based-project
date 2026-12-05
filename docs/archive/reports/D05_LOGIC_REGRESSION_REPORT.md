# D-05 逻辑回归与扩展入口报告

## 基线与范围

- Qt 仓库基线：`main` / `d8a5b4119ef9058e8a54de7f3d7ac42579407fd6`（D-01 至 D-04、A-05 已合并）。
- 原版基线：`ningsishuzhuo/Final-Project`，固定提交 `94b4ce9b1199c6e64d448755084850acd9769a5a`。
- 依据：`docs/archive/tasks/D_COMBAT_AI.md` 的 D-05、`docs/MIGRATION.md`、A-05 场景集成测试，以及 `src/game/game_session.cpp`、`src/game/level/level_controller.cpp` 和 `tests/tst_game_session.cpp`。
- 本次生产代码没有发现需要改动的 D-05 回归问题；只扩展了会话重开测试，并形成此报告。未调整玩法数值、敌人生成或 A 的阶段调度。
- **交付状态：部分完成，PR 关联为 `Refs #26`。** 完整实战与原版运行对照，以及沿真实选角/关卡生成路径验证新角色或敌人不需修改窗口主循环，仍待补齐；这些证据补齐前 Issue 保持开启。

## 原版运行路径核对

| 项目 | 固定原版实际路径与观察 | Qt 侧对应实现与自动检查 |
| --- | --- | --- |
| 三名角色初始属性 | `Final Project/level_map_player_status.cpp` 的运行时角色状态表：Moon 为 HP/护甲/能量 `15/6/150`，Sun 为 `5/8/100`，Love 为 `10/6/250`。`game_data.cpp` 中存在不同的通用定义值；初始化实际使用的是角色状态表，不能把通用定义表当作运行时来源。 | `characterDefinition()` 与 `definitionsUseRuntimeValuesAndRejectUnknownIds()`；技能、被动和能量边界另由 `tst_game_session.cpp` 的 D-04 定向测试覆盖。 |
| 普通敌人和精英 | `level_map_enemy_distribution.cpp::SpawnIcefieldNormalWave` 按关卡配置生成普通敌人/精英，运行时 HP 分别为 5/10。`test_toggles.h` 默认开启 `startNormalBattleWithSixEnemies`；`level_map_battle_flow.cpp::InitializeIcefieldNormalBattle` 先生成完整波次，再由 `ReduceInitialNormalWaveToSixEnemies` 保留离玩家最近的六只。 | A-03 的 `LevelController` 负责波次和阶段；D 测试覆盖初始六只规则、原子阶段应用与阶段切换后不重复生成。A-05 的 `fullIcefieldStartsAndRestartsForEachCharacter()` 检查三角色开局/重开六只；`fullIcefieldBossVictoryReturnsToMenu()` 注入敌人伤亡以覆盖集成转场。 |
| Boss 和完整波次 | `level_map_enemy_flow.cpp::StartIcefieldBossBattle` 设置雪山大猿王 HP 为 250 并重置 Boss 运行时状态。原版敌人 AI 在满足切换阈值时启动 Boss 阶段并再次生成普通敌人波次；该安排由 A 的关卡层负责。 | `bossStageReplacesNormalGroupAtomically()`、`bossVictoryRequiresAllEnemiesDeadAndUsesReturnDelay()`、`stageTransitionDoesNotRegenerateAfterBossPhase()`；A-05 集成测试确认 Boss 阶段敌人集合为 51（40 普通、10 精英、1 Boss）。集成胜利测试注入伤亡，不等价于实际击杀整波。 |
| 玩家移动、时间和输入 | `level_map_player.cpp` 从 Win32 按键状态采样移动，按运行时速度更新；帧时间有上限，冲刺耗能、时长和冷却均按时间状态推进。原版以系统 tick 驱动。 | Qt 逻辑消费 `InputFrame` 和调用方传入的单调毫秒时间；重复绘图不调用逻辑更新。`moonMovementUsesFixedStepAndHorizontalFacing()`、`dashUsesCappedTimeEnergyAndCooldown()`、`readOnlyStateQueriesDoNotDependOnRedrawFrequency()` 使用固定输入与时间。 |
| 伤害和碰撞 | `level_map_projectiles.cpp::ApplyPlayerHit` 先扣护甲再扣 HP；投射物命中按原版碰撞条件处理。`level_map_obstacle_collision.cpp` 区分障碍几何和可破坏状态。`level_map_enemy_hazards.cpp` 对冲击波按环带跨越判定，对冰刺按展开段判定；预警与可伤害时机由效果状态控制。 | `minerProjectileHitsAndMissesAtFixedTimes()`、普通/强化震荡波命中与未命中、Boss 冰刺命中/未命中及 `bossSpikeTelegraphDoesNotDamageBeforeActive()`；玩家移动边界/障碍、死亡后敌人停止攻击/接触等由相应定向测试覆盖。 |
| 三角色攻击及冷却 | 原版 Moon、Sun、Love 的普攻、技能、大招分别在 `level_map_moon_attacks.cpp`、`level_map_apollo_attacks.cpp`、`level_map_love_attacks.cpp` 等路径执行，持续时间和冷却使用 tick 边界。 | 覆盖攻击按下/松开边沿、Moon 充能和未命中、Sun 斩击后移动命中边界与冷却、Love 投射物/大招/恢复、三角色大招冷却及能量约束。各测试传入固定 `nowMs` 和输入事件。 |
| 掉落和死亡结果 | `level_map_combat_core.cpp` 处理敌人死亡、掉落和战斗状态；`level_map_lifecycle.cpp::Initialize`/`Shutdown` 清理全局实体、弹幕、掉落与计时。旧版随机数由初始化时的系统时间播种。 | `enemyDeathDropsCanBePickedUp()`、`deadEnemyStopsFiringAndContactCollision()`、`deathProducesDelayedDefeatAndLocksPlayerInput()`、`bossVictoryRequiresAllEnemiesDeadAndUsesReturnDelay()`；重置由下节新增测试补强。 |

## 阶段、输入边沿与重置

新增扩展 `GameSessionTest::reinitializeClearsCombatStateAndNewGameIsIndependent()`：先创建 Moon 充能状态及临时攻击/掉落，再将玩家生命置零并推进固定逻辑步，确认旧局结果为 Defeat。随后以固定时间、固定种子依次在同一会话中重开 Moon、Sun、Love；每次都先断言新局结果恢复为 `None`、角色属性重置、效果/攻击/掉落清空，再在发送任何 Released 事件之前发出新的合法 Attack Pressed，并确认对应角色动作/消耗实际发生。这样即使旧局只残留 `attackHeld` 或非 `None` 结果，测试也会失败。测试未声称验证完整胜利战斗或原版实时对照。

原版 `level_map_lifecycle.cpp` 重置多个全局字段并使用时钟随机播种；Qt 版使用 `SessionOptions::randomSeed` 和显式时间入口，能在相同输入、种子和逻辑时间下重复检查。两套伪随机数算法不同，因此不要求 Qt 与原版产生逐只完全相同的随机出生坐标；本次未以该差异调整关卡或玩法。

阶段顺序仍由 `LevelController` 推进，D 的 `GameSession::applyStage` 负责验证并原子应用命令。`LevelController` 的存活数用于阶段调度，`GameSession` 的存活数用于 D 的胜利结果，两者属于不同职责，保留现状。搜索 `EnemyRuntime`、`EffectRuntime`、`PlayerRuntime` 和会话数据成员的读写后，未发现有充分依据删除的废弃字段或重复战斗计算；本次未做清理性重构。

## 回归覆盖索引

- 定义和无效 ID：`definitionsUseRuntimeValuesAndRejectUnknownIds()`。
- 初始化失败保留旧状态、阶段整批校验及失败不部分提交：`initializeBuildsStateAndRejectsInvalidInputsWithoutReplacingIt()`、`initialStageValidatesAndCommitsAtInitializationTime()`、`unresolvableStageSpawnsDoNotCommit()`、`bossDisabledAndInvalidCommandsLeaveStateUnchanged()`。
- 普通/精英上限和 Boss 替换：`sixEnemyRuleKeepsNearestAndMarksTheRestDead()`、`bossStageReplacesNormalGroupAtomically()`。
- 伤害、攻击边沿、冷却与碰撞：Moon、Sun、Love 技能测试，以及矿工弹、普通/强化震荡波、Boss 弹幕/冰刺测试（见上表）。
- 死亡、胜负和延时：`deadEnemyStopsFiringAndContactCollision()`、`deathProducesDelayedDefeatAndLocksPlayerInput()`、`bossVictoryRequiresAllEnemiesDeadAndUsesReturnDelay()`。
- 重复结束与重开：`uninitializedQueriesAndEndAreSafe()`、`endAndReinitializeIsolateSessions()`、本次扩展的 `reinitializeClearsCombatStateAndNewGameIsIndependent()`（含 Defeat → 新局 None、以及 Released 前的新 Pressed）。
- 阶段/绘图隔离：`stageTransitionDoesNotRegenerateAfterBossPhase()`、`readOnlyStateQueriesDoNotDependOnRedrawFrequency()`；A-05 的 `fullIcefieldStartsAndRestartsForEachCharacter()`、`minimalCombatThroughSceneController()` 覆盖场景接入。

## A-06 扩展入口与职责

- 新角色从 `CharacterId`、`characterDefinition()` 和 `GameSession` 角色行为接入；新敌人从 `EnemyKind`/`EnemyTier`、`enemyDefinition()`、敌人运行时更新及对应命中规则接入。状态通过 `const GameState` 供 A/B/C 读取。
- A 继续独占 `InputFrame`、统一时间、`SceneController` 和 `LevelController` 波次调度；D 只提供 `GameSession` 逻辑更新、阶段应用和结果查询。
- B 只读取已完成逻辑步的状态绘制，不因绘图推进游戏；C 处理场景/结果页面，不另建战斗逻辑。
- 本报告未验证“新增角色或敌人无需修改窗口主循环”的实际扩展演练；该项留给 A-06 按 `docs/archive/tasks/A_ENGINE_LEVELS.md` 验收。

## 验证记录与未执行项

本地环境为 Qt 6.9.3、MSVC 14.51、CMake/Ninja Release，和团队 CI 的 Qt 6.12.0 + MSVC 2022/v143 不同。

- `cmake --build build-d03 --config Release --target qt_port_game_tests`：通过；本轮重新编译了 `tests/tst_game_session.cpp` 并链接测试程序。
- `ctest --test-dir build-d03 --output-on-failure -R '^qt_port_game_session$'`：通过，1/1。
- A-05 集成相关 `qt_port_game_window_ui`：完整本地 CTest 中通过，1/1。
- 完整 CTest：7/10 通过；`qt_port_platform` 抛出 C++ 异常（`0xe06d7363`），`qt_port_menu_painter` 在 `QString::~QString` 崩溃，`qt_port_ui_controller` 在 `characterSelectionCyclesAndConfirms` 崩溃。单独重跑这三项仍复现。它们使用未修改的独立测试目标；根因未能从本地 Qt/MSVC 不同版本的运行环境中确定，不报告为通过，也未修改 A/B/C 代码。
- `clang-format 22.1.3 --dry-run --Werror --lines=1954:2049 tests/tst_game_session.cpp`：D-05 修改所在函数范围通过。整份历史测试文件检查会在未修改的 Boss 交叉弹幕测试区域报告 8 处既存格式差异（约第 2363–2401 行）；为避免 D-05 范围外格式化，没有改动这些行。
- `git diff --check`：通过。
- 上一轮已提交代码 `f3c417202415589ab460a3db4d576be3ad592eab` 的 GitHub Windows/Linux/macOS CI 全部通过（[Windows](https://github.com/ningsishuzhuo/Qt-based-project/actions/runs/45612672756/job/139199975264)、[Linux](https://github.com/ningsishuzhuo/Qt-based-project/actions/runs/45612672756/job/139199975868)、[macOS](https://github.com/ningsishuzhuo/Qt-based-project/actions/runs/45612672728/job/139199975352)）。这些结果不代表本次审核修订的新 HEAD；当前 HEAD 的 CI 以 PR #52 最新检查为准。
- 未在本轮运行固定原版工程的自动化构建或完整实战，也未进行原版/Qt 实时对照；因此上文原版核对是对固定提交源代码与 Qt 实现/测试的比对，不是完整实战验证。未执行沿真实选角/关卡生成入口新增角色或敌人、确认无需改窗口主循环的扩展演练。上述项目仍是 D-05 未完成的验收证据，后续完成前 Issue #26 保持开启，供任务负责人继续处理并由 A-06 汇总。
