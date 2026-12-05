# 骨架与迁移接口契约

本页是 A-01（Issue #7）的公共接口记录。模块职责见 [ARCHITECTURE.md](ARCHITECTURE.md)，代码与验证要求见 [CODING_STANDARD.md](CODING_STANDARD.md)。跨模块接口变更同步本页、对应头文件和受影响调用方。

原版固定参照为 [Final-Project / 1.0版本](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a)。A-06 审计基线为 `main` 的 `6383a6c`，另计本分支交付改动，团队使用 Qt 6.12.0、C++17。

## 1. 已有能力与交付状态

| 任务 | 已合入 main 的能力 | 验收状态 |
| --- | --- | --- |
| A-02 | 统一输入帧、坐标变换、场景请求和 30 ms 调度 | 已实现并合入 |
| A-03～A-05 | 关卡定义与阶段调度、单敌人最小流程、默认正式冰原与各模块集成 | 已实现并合入 |
| B-01～B-04 | 图片/GIF/字体服务、场景与游戏绘制、HUD、技能及结果画面 | 已实现并合入 |
| B-05 | 视觉回归修复和证据 | 已合入，#17 已关闭。剩余对照见 [B-05 报告](archive/reports/B05_VISUAL_REGRESSION_REPORT.md) |
| C-01～C-03 | 页面交互、音频、设置、开场与结算 | 已实现并合入 |
| C-04 | Windows 流程与本机临时 Debug 包验收报告 | 已合入，#21 已关闭。见 [C-04 报告](archive/reports/C-04-ACCEPTANCE-REPORT.md) |
| D-01～D-04 | 共用类型、游戏会话、战斗、敌人 AI 和角色机制 | 已实现并合入 |
| D-05 | 逻辑回归测试与扩展入口报告 | PR #52 已合入，使用 `Refs #26`，#26 仍开放。见 [D-05 报告](archive/reports/D05_LOGIC_REGRESSION_REPORT.md) |
| A-06 | 审计、扩展演练、打包及交付汇总 | 本分支交付，正式包实机验收待完成。见 [交付汇总](archive/reports/A06_DELIVERY_SUMMARY.md) |

以下契约记录公共声明、所有权与调用顺序。具体实现以仓库头文件及调用方为准。

### 分阶段交付边界（A-01 设计记录）

D-01 在 A-01 后先提供 game_types.h、game_state.h、game_session.h 和 game/level/level_definition.h 的共用类型，以及真实的初始化、只读查询、结束和数据校验能力。输入更新入口先声明，待 A-02 类型就绪后由 D-02 实现并接入，不调用尚无实现的函数，不用返回成功的空更新替代行为。

A-02 的合并前置增加 D-01 的共用类型。A-02 提供 InputFrame、ViewportTransform、scene_types.h、audio_types.h 与 SceneController 的场景状态、请求校验、快捷键和输入消费能力，沿用现有窗口和调度。A-02 的生产目标仅链接已实现模块。StartGame/Restart 在游戏组装就绪前返回 false 和明确的“游戏依赖尚未就绪”错误，保持当前场景。页面资源与音频播放在相应模块就绪后接入。

A-02 通过直接调用请求接口及现有窗口输入检查场景基础规则，完整选角和战斗流程交 A-04。A-04 在同一个 SceneController 中接入 C-01、B-02、A-03、D-02，完成最小配置的真实启动、更新、绘制与返回。A-05 在该入口接入 C-02/C-03、完整绘图和完整战斗。第 7、10 节展示组装完成后的契约，各 PR 明确已支持的请求与未接入路径。C-01 可用已实现的音频值类型构建 UiContext，AudioService 的借用与调用在 C-03/A-05 接入。

## 2. 所有权、访问与生命周期

公共类型使用 `QtPort` 命名空间。窗口事件、逻辑更新、场景请求、绘图均在主线程同步调用。GameWindow 持有 SceneController，SceneController 组装各模块。普通对象采用值类型或 unique_ptr，QObject 子对象由父对象管理。

| 数据或对象 | 唯一所有者 | 其他模块的访问 | 生命周期 |
| --- | --- | --- | --- |
| 原始键鼠、动作持续状态、待消费事件 | GameWindow 中的 InputState（A） | 每步取出 InputFrame 值 | 随窗口，场景转换清理 |
| 单调时钟、30ms 定时器 | GameWindow（A） | simulationStep 的 nowMs 参数 | 跨局递增 |
| 当前场景、进入时间、成功启动参数 | SceneController（A） | scene() 和页面上下文值 | 随应用 |
| LevelDefinition、关卡出生随机序列 | LevelController（A） | definition()、start/advance | 定义跨局，随机序列每局重置 |
| 玩家、敌人、攻击、技能、掉落、运行障碍、摄像机、阶段和结果 | GameSession（D） | const GameState 指针、结果值、applyStage | 每局初始化，结束或重开清理 |
| AI 随机序列 | GameSession（D） | 内部使用 | 按本局 seed 初始化，与出生随机序列分别持有 |
| 图片、GIF 解码帧、字体注册 | SceneController 独占持有的 AssetStore（B 实现） | 借用常量指针或字体 ID | 跨局缓存，退出释放 |
| 临时显示缓存 | GameRenderer（B） | prepare/draw/reset | 每局重置 |
| 选中角色、悬停、翻页与临时资源 | UiController（C） | enter/leave/update/handleInput/draw | 角色初始 Moon，跨页面保留；悬停、翻页和临时资源按页面清理 |
| 曲目、音量、播放器与输出设备 | AudioService（C） | play/volumes/adjustVolume/stop | 音量跨局保留，退出释放 |

GameState 指针、其成员引用与容器迭代器有效至 GameSession 下一次可写调用，包括 initialize、updateActors、applyStage、updateCombat、end。A/B/C 在当前同步调用内读取，下一步重新查询。绘图发生在完整逻辑步结束后。

GameWindow 持有一个跨局 AssetStore，SceneController 中的当前及候选 GameRenderer、UiController 均借用该实例。退出时停止调度及音频，销毁 UI、当前与候选绘图器，结束并销毁游戏及关卡对象，再执行 AssetStore::clear 并销毁 AssetStore，最后销毁窗口。UiController 在 AudioService 销毁前释放。

QPainter 为 paintEvent 期间借用。AssetStore 返回的资源指针有效至 clear 或析构，clear 前先销毁借用方。资源缓存使用稳定存储，增加其他资源不使已返回指针失效。error 参数统一为调用期间借用的可空 QString 指针，成功清空，失败填写具体原因。

## 3. 输入契约

所属文件为现有 `src/platform/input_state.h`，A-02 扩展其实现。

```cpp
enum class InputAction {
    MoveLeft, MoveRight, MoveUp, MoveDown,
    Attack, Ultimate, Dash, Minimap, Back, Quit
};
enum class InputEventKind { Pressed, Released, FocusLost };
struct InputEvent {
    quint64 sequence;
    InputEventKind kind;
    std::optional<InputAction> action;
    bool keyboard;
    QPointF logicalPosition;
    bool insideViewport;
};
struct InputFrame {
    QSet<InputAction> heldActions;
    QPointF pointerLogical;
    bool pointerInside;
    std::vector<InputEvent> events;
};
InputFrame InputState::takeFrame();
void InputState::releaseAll();
```

InputState 继续保存现有原始键鼠状态。takeFrame 按值返回当前持续状态，将事件队列移交给调用方并清空内部队列，持续状态保留至松开。sequence 在窗口生命周期内递增，events 按该顺序排列。

| 动作 | 物理输入 | 消费约定 |
| --- | --- | --- |
| 四向移动 | A/左、D/右、W/上、S/下 | D 合成每轴 -1/0/1，保留原版每步每轴位移 |
| Attack | 鼠标左键 | 按下、松开和持续分别提供，事件保留当时位置 |
| Ultimate | Q 或 Shift | 边沿与持续均提供，D 按原版冷却就绪条件处理长按重触发 |
| Dash | Space | 持续按住，D 判断移动、能量与持续时间 |
| Minimap | Tab | 按住显示，松开隐藏 |
| Back / Quit | Esc / F4 | A 按场景与结果优先级处理 |

keyboard=true 表示物理键盘事件，未映射的按键以 action=nullopt 入队，供结果页“任意按键”使用。Qt 自动重复事件忽略。同一动作的多个按键合并持续状态，只有动作整体状态发生变化的物理事件才携带对应 action。例如 Q/Shift 同按后释放 Q，Ultimate 继续按住，该键盘松开事件的 action=nullopt。

两步之间的完整点击保留 Pressed 和 Released，即使取帧时已松开。D 按事件顺序处理攻击边沿，再读取持续状态。月神按下时固定蓄力目标，松开时释放，大招期间按下改走火球入口。一次追赶回调中的已有事件只交给第一步，后续步骤取得持续快照。

releaseAll 清空原始状态、动作持续状态和事件队列。失焦处理先 releaseAll，再入队一个 FocusLost。D 收到 FocusLost 后取消未释放的蓄力和边沿记忆，取消蓄力不产生攻击。场景转换调用 releaseAll，并丢弃该帧剩余事件。

鼠标窗口坐标在 Qt 事件进入时转换为逻辑画面坐标。留白区按下不产生 Attack 动作，位置仍可供页面取消悬停。若已按住 Attack 后在留白区松开，仍发送 Released 并解除持续状态。D 按该逻辑步开始时的摄像机将有效目标点转换为世界位置。

## 4. 时间与坐标契约

沿用 `GameWindow::simulationStep(qint64 nowMs)`。时间使用单调递增的 qint64 毫秒，同一步全部模块使用同一个 nowMs。绝对时间可为 0，尚未发生的时间以 optional 或显式状态表示。

A-02 额外提供 `GameWindow::simulationInput(InputFrame input, qint64 nowMs)`，将窗口每步取得的同一输入帧交给同步接入方；场景变化、退出或步骤失败时不发送该帧。一次事件只在首个追赶步出现，后续步仍发送持续状态。A-04 将真实战斗组装进 SceneController 的唯一逻辑步时，应只消费一次该帧，不得同时通过信号和内部路径重复更新。原 `simulationStep` 仍为时间通知，不单独消费输入。

每次信号推进一个 30ms 逻辑步。移动和按帧计算的攻击每步推进一次，冷却、技能结束、结果返回按绝对 nowMs 判断。沿用最多追赶 3 步和丢弃积压的现有调度，丢弃后 nowMs 可能跨越较长间隔。玩家耗能等原版按时间差计算的机制保留其 100ms 差值上限。最后完整步的时间保存为 GameState::nowMs，绘制使用该值选择动画。

世界和逻辑画面单位为逻辑像素，左上原点，X 向右、Y 向下。基础逻辑画面固定 800×600，窗口坐标使用 Qt 设备独立坐标。摄像机类型位于 `src/game/game_state.h`，由 D 持有和更新。变换位于 `src/platform/viewport_transform.h`，由 A 实现。

```cpp
struct CameraState {
    QPointF worldTopLeft;
    QSizeF logicalSize; // 固定 800×600
};
struct LogicalPoint { QPointF position; bool insideViewport; };
void ViewportTransform::resize(QSizeF windowSize);
QTransform ViewportTransform::logicalToWindow() const;
LogicalPoint ViewportTransform::toLogical(QPointF windowPosition) const;
QPointF worldToLogical(QPointF worldPosition, const CameraState& camera);
QPointF logicalToWorld(QPointF logicalPosition, const CameraState& camera);
```

resize 计算等比缩放和居中留白。绘制应用 logicalToWindow，鼠标使用同一变换的逆矩阵。零尺寸时 insideViewport=false，跳过绘制和鼠标命中。两个世界坐标函数返回位置值，分别减去或加上 worldTopLeft。

公共世界坐标统一采用下表锚点。D 在导入原版状态时转换到该约定，转换保持原版显示位置与碰撞形状。B 仅对公开锚点做镜头变换，再按原版素材偏移计算绘图矩形。

| 字段 | 锚点与尺寸关系 |
| --- | --- |
| ActorPose.worldPosition、playerSpawn、EnemySpawn.worldPosition | 玩家/敌人逻辑身体的中心，碰撞与移动使用该中心，素材的透明留白和脚底偏移由 B 按原版计算 |
| AttackView.worldPosition、DropState.worldPosition | 攻击/掉落物中心，碰撞半径由 D 按种类保存 |
| ObstacleDefinition.worldPosition、size | 显示矩形中心与未旋转的宽高，左上角为 position-size/2；实体碰撞范围由 D 沿用原版按种类缩放和偏移 |
| EffectView.worldPosition、worldSize | 效果中心与未旋转宽高；线形/行列效果通常以覆盖范围中心定位。IceSpikeRow 是例外：worldPosition 为冰刺行起点，direction 为延伸方向，worldSize.width() 为最大延伸长度，worldSize.height() 为冰刺间距，revealedCount 沿用原版展开计数，不等同屏幕上绘制的冰刺图片总数：可见长度为 min(worldSize.width(), revealedCount × worldSize.height())，从起点开始按间距绘制，包含不超过可见长度的端点。故间距为正且长度非负时图片数为 floor(可见长度 / 间距) + 1；Telegraph 阶段仅预警，不造成伤害，进入 Active 后才可命中 |
| EffectView.targetWorldPosition、direction、radius | 目标中心、单位方向向量和半径；无方向的效果 direction=(0,0)，radius 以逻辑像素计 |
| CameraState.worldTopLeft、worldBounds、playableBounds | 摄像机左上角，地图和可玩区域使用 QRectF 左上角与宽高 |

角色残影使用生成时 ActorPose 的同一中心。效果贴图偏移由 B 按种类映射，D 为对应真实命中区域保留原版数据。B-02/D-02 以同一中心绘制和检查角色、敌人、攻击及障碍边界，后续技能在 B-04/D-04 对照原版校准。

D 在 updateActors 期间使用上一完整步摄像机处理瞄准和敌人视野。updateCombat 在玩家/敌人位置碰撞后、投射物更新前跟随玩家并钳制边界。A 的 Boss 出生、D 的视野规则和 B 的显示均读取同一个 CameraState。

## 5. 游戏接口与只读状态

D-01 在 `src/game/game_types.h`、`game_state.h`、`game_session.h` 定义本节类型，D-02 至 D-04 实现行为。游戏逻辑使用 Qt 基础值类型，绘图资源由 B 管理。

```cpp
enum class CharacterId { Moon = 0, Sun = 1, Love = 2 };
enum class EnemyKind { Miner = 0, SnowApe = 1, SnowApeKing = 2 };
enum class EnemyTier { Boss = 0, Elite = 1, Normal = 2 };
enum class LevelId { Icefield, IcefieldMinimal };
enum class BattlePhase { Ready, NormalFight, BossFight };
enum class GameOutcome { None, Defeat, Victory };
using EntityId = quint64;
struct RuntimeFlags {
    bool infinitePlayerEnergy = false;
    bool startNormalBattleWithSixEnemies = true;
    bool showAuxiliaryHudText = false;
};
struct SessionOptions {
    CharacterId character;
    quint32 randomSeed;
    RuntimeFlags flags;
};
struct GameResult {
    GameOutcome outcome;
    std::optional<qint64> finishedAtMs;
    std::optional<qint64> returnAllowedAtMs;
};
const CharacterDefinition* characterDefinition(CharacterId id);
const EnemyDefinition* enemyDefinition(EnemyKind kind, EnemyTier tier);
bool GameSession::initialize(const SessionOptions& options,
                             const LevelDefinition& level, qint64 nowMs, QString* error);
bool GameSession::updateActors(const InputFrame& input, qint64 nowMs, QString* error);
bool GameSession::applyStage(const StageCommand& command, qint64 nowMs, QString* error);
bool GameSession::updateCombat(qint64 nowMs, QString* error);
const GameState* GameSession::state() const;
GameResult GameSession::result() const;
void GameSession::end();
```

定义查询返回静态常量指针，有效至进程结束，无效 ID/组合返回 nullptr。CharacterDefinition 的字段为 CharacterId id、QString displayName/subtitle/weaponLabel/personLabel、int maxHp/maxArmor/maxEnergy。EnemyDefinition 的字段为 EnemyKind kind、EnemyTier tier、QString displayName、int maxHp。C 的选角读取同一角色定义，其他战斗参数由 D 按原版集中在所属定义附近。

| 入口 | 成功与失败 | 状态影响 |
| --- | --- | --- |
| initialize | 成功 true，参数错误 false 并填写 error | 校验后创建本局，复制初始配置一次，初始化属性、运行障碍、AI 随机序列和摄像机，phase=Ready |
| updateActors | 成功 true，时机/时间错误 false | 依序消费动作，更新玩家及当前阶段敌人 AI |
| applyStage | 成功 true，命令/阶段/时机错误 false | 校验整批生成命令后原子应用，修改敌人和 phase |
| updateCombat | 成功 true，时机/时间错误 false | 位置碰撞、摄像机、投射物/技能/掉落、伤害、结果、剩余 Boss 弹幕更新，完成本步 |
| state | 活跃局返回内部 const 指针，end 后返回 nullptr | 死亡/胜利后仍可读取结果画面状态 |
| result | 返回小型结果值，未初始化/未结束为 None 与空时间 | 由 D 写入，A/C 读取 |
| end | void，重复调用安全 | 清理本局实体、技能、计时、结果与初始化状态 |

可写入口先验证参数和调用状态，返回 false 时保留该调用前状态。initialize 失败保留旧局，配置与输入仅在当前调用期借用。每个逻辑步依次执行 updateActors、LevelController::advance、updateCombat，后两者传入同一 nowMs。首步时间可等于初始化时间，后续完整步严格递增。

A 在错误时结束失败的新局或停止当前局更新，显示具体原因。死亡/胜利后停止战斗和生成，两个更新阶段仅完成展示时间维护。绘图读取的状态始终来自已完成的逻辑步。

GameState 最低公开字段如下。D 在内部持有可写实例，A/B/C 从 const 接口访问。实体 ID 为本局非零唯一值，跨局失效。新增表现字段在 D-01/D-03/D-04 中与 B 对齐并同步本页。

| 类型 | 公共字段 |
| --- | --- |
| GameState | qint64 nowMs，LevelId levelId，BattlePhase phase，CameraState camera，PlayerState player，GameResult result，以及 enemies/attacks/effects/drops/obstacles 五个对应类型的 std::vector |
| ActorPose | QPointF worldPosition，bool faceRight，ActorAction action，qint64 actionStartedAtMs |
| ActorAction | 枚举 Idle、Walk、Dash、Charge、Cast、AttackWindup、Attack、Slam、Roar、Jump、Dead |
| PlayerState | CharacterId character，ActorPose pose，int hp/maxHp/armor/maxArmor/maxEnergy/sunCriticalHitCount，float energy，qint64 attackReadyAtMs/skillReadyAtMs/ultimateReadyAtMs/dashReadyAtMs/dashStartedAtMs，bool charging/dashing/ultimateActive，optional<qint64> chargeStartedAtMs/ultimateEndsAtMs |
| EnemyState | EntityId id，EnemyKind kind，EnemyTier tier，ActorPose pose，int hp/maxHp，bool alive/visible，bool breakStateActive（雪猿破防状态，供状态读取方展示）。visible 由 D 按统一视野与数量配额计算 |
| AttackView | EntityId id，AttackKind kind，QPointF worldPosition/worldVelocity，qreal angleDegrees，qint64 startedAtMs/hitArmedAtMs，int damage。worldVelocity 为每个 30ms 逻辑步的世界位移；hitArmedAtMs 为允许命中的逻辑时间；damage 单位为生命点，攻击已消费后为 0 |
| AttackKind | 枚举 PlayerBullet、LoveBullet、LoveUltimateBullet、SunSwordQi、MinerBullet、BossCrossBullet。LoveUltimateBullet 保留原版强化弹素材状态，即使大招结束后仍在飞行也不改变种类 |
| EffectView | EntityId id，EffectKind kind，EffectPhase phase，QPointF worldPosition/targetWorldPosition/direction，QSizeF worldSize，qreal radius/angleDegrees/opacity，qint64 startedAtMs/endsAtMs，int revealedCount，optional<ActorPose> actorPose。残影使用生成时的 actorPose |
| EffectKind | 枚举 DashAfterimage、SunSlash、SunCriticalHalo、SunShield、MoonCharge、MoonRain、MoonFireball、MoonWave、MoonCage、LoveRecover、LovePurify、Shockwave、EmpoweredShockwave、IceSpikeRow、ArmorBreak |
| EffectPhase | 枚举 Telegraph、Active、Fading，由 D 给出当前表现阶段 |
| DropState | EntityId id，DropKind kind，QPointF worldPosition/worldVelocity，int value/settleStepsRemaining，bool active。worldVelocity 为每个 30ms 逻辑步的世界位移；settleStepsRemaining 为剩余抛掷衰减步数；value 仅用于 Energy 掉落，单位为能量点。DropKind 为 Energy、RecoverPotion、EnergyPotion、LifePotion |
| ObstacleState | EntityId id，ObstacleDefinition definition，int hp，bool destroyed，供碰撞和绘图共用 |

energy 的单位为能量点，与 maxEnergy 同尺度。maxEnergy 为角色定义中的正整数，energy 为有限 float，范围为 [0, maxEnergy]，初始化为 float(maxEnergy)。D 保留单精度小数参与耗能和恢复，每次修改后钳制范围，不逐步取整。B 的 HUD 比例使用 energy/maxEnergy，显示取整不回写逻辑。数值文字的原版取整方式待 B 核对确认。

D-04 补充的 PlayerState 时间字段均为统一单调毫秒时间：attackReadyAtMs 和 skillReadyAtMs 表示对应普攻/技能下一次允许触发的最早时间；ultimateReadyAtMs、dashReadyAtMs 同理；dashStartedAtMs 在 dashing=true 时表示本次冲刺起点，dashing=false 时仅供历史动作显示。sunCriticalHitCount 范围为 0～3，表示太阳神下一击被动强化前已累计的成功命中数。ActorPose.action 表示当前主要动作；charging、dashing、ultimateActive 和对应 EffectView 表示可并行的持续状态，B 读取完整逻辑步后的状态，不自行推导伤害或冷却。

技能真实伤害和冷却由 D 内部计算，B 按公开状态显示。角度使用度，正方向为逻辑画面中的顺时针，opacity 范围为 0～1。B 按种类查找缓存素材与绘图大小，D 保留原版碰撞半径及攻击规则。

## 6. 关卡与敌人生成

D-01 在 `src/game/level/level_definition.h` 提供本节关卡与生成命令值类型，仅依赖 game_types.h 和基础值类型，供 game_state.h、game_session.h 使用。A-03 在 `level_controller.h` 及对应实现中提供配置和调度。GameSession 头文件前置声明 InputFrame，行为实现待 A-02 输入类型就绪后接入。

```cpp
enum class ObstacleKind { Rock, Minecart, BrokenMinecart, OreWall, IceWall, Rail, Crate, Torch };
enum class StageAction { InitialNormal, EnterBoss };
struct ObstacleDefinition {
    ObstacleKind kind;
    QPointF worldPosition;
    QSizeF size;
    bool solid;
    bool destructible;
    int initialHp;
};
struct WaveDefinition {
    bool bossEnabled;
    int normalEnemyCount, eliteEnemyCount;
    int spawnGridRows, spawnGridColumns;
    int bossSwitchAliveThreshold;
    int normalVisibleLimit, eliteVisibleLimit;
    int normalVisibleLimitWithBoss, eliteVisibleLimitWithBoss;
};
struct LevelDefinition {
    LevelId id;
    QRectF worldBounds, playableBounds;
    QPointF playerSpawn;
    std::vector<ObstacleDefinition> obstacles;
    WaveDefinition wave;
};
struct EnemySpawn { EnemyKind kind; EnemyTier tier; QPointF worldPosition; };
struct StageCommand {
    StageAction action;
    std::vector<EnemySpawn> enemies;
    std::optional<EnemySpawn> boss;
};
const LevelDefinition* LevelController::definition(LevelId id) const;
void LevelController::reset(quint32 randomSeed);
bool LevelController::start(GameSession& game, qint64 nowMs, QString* error);
bool LevelController::advance(GameSession& game, qint64 nowMs, QString* error);
```

定义指针由 A 持有，有效至控制器析构，未知 LevelId 返回 nullptr。reset 重置本局出生随机序列。D 初始化时复制初始定义并持有本局运行障碍，之后 A/B 使用 D 提供的运行状态。

applyStage 先校验整批种类、层级、出生点与阶段，以及命令是否符合 initialize 保存的 LevelDefinition。bossEnabled=false 时拒绝 EnterBoss。InitialNormal 仅允许 Ready 且 boss 为空，EnterBoss 仅允许 NormalFight 且 boss 为 SnowApeKing/Boss。失败保持实体、阶段与随机序列不变。

start 只在 Ready 阶段调用，构造 InitialNormal 并通过 applyStage 生成敌人。advance 每步在 updateActors 后调用一次，读取 D 的 phase、存活敌人和结果。无需切换或本局已结束时返回 true。失败返回 false 并填写 error。生成命令应用失败时，A 的出生随机序列恢复到该调用前。

InitialNormal 按 LevelDefinition.wave 的数量与网格参数生成。正式 Icefield 配置为 5×10 网格、40 个普通矿工和 10 个精英大雪猿。默认开启 startNormalBattleWithSixEnemies，D 按实体半径修正障碍碰撞后，仅保留距离玩家最近的最多 6 个存活敌人，其他对象按原版标记死亡；显式设为 false 时，全部 50 个敌人保持存活。成功后 phase=NormalFight。进入 Boss 阶段时始终按配置生成完整的 40 个普通矿工和 10 个精英大雪猿，另生成一个 Boss，不受该初始阶段测试开关影响。

NormalFight 中，advance 在 bossEnabled=true 且非 Boss 存活数严格小于 bossSwitchAliveThreshold 时发出 EnterBoss。正式 Icefield 的阈值为 5。该命令原子替换非 Boss 敌人组为配置中的普通/精英组合，正式配置为 40+10，并生成一个雪山大猿王，phase=BossFight。第二次普通敌人生成使用完整组合。玩家、障碍、既有投射物保持该时刻状态。阶段变化使后续 advance 保持 BossFight，避免重复生成。

EnterBoss 的出生区域取当前摄像机视野与地图可玩区域的交集，计入原版 Boss 体积与边距。命令校验失败保持未应用状态，成功应用后由 D 负责敌人行为。A 通过 applyStage 操作，容器由 D 维护。

正式地图为 3200×2400，可玩区域相对四周内缩 84，玩家出生点 (1600, 1200)。普通/精英可见上限为 5/2，Boss 可见时为 4/1。A 保留原版固定种子障碍布局、网格对齐、通道与中心留空规则。ObstacleDefinition 的位置和 size 用于显示定义，D 依据原版缩放得到碰撞范围并修改 hp/destroyed。

D 在 updateCombat 伤害处理后查询正式关卡胜利，条件为 BossFight、Boss 已死亡、普通/精英存活数为 0。死亡与胜利同一步成立时采用 Defeat，与原版显示和返回查询的死亡优先级对齐。结果写入一次，finishedAtMs 为当前时间，returnAllowedAtMs=finishedAtMs+3000。

### 最小联调配置

A-03 提供 LevelId::IcefieldMinimal，与正式 Icefield 分别存储。A-04 在启动入口解析显式参数 --minimal，将选中的 LevelId 保存到 SceneController 的启动配置中，贯穿 definition、initialize、prepare 和重开。无参数时选择 Icefield。A-04 阶段尚未支持正式关卡时，开始请求报告能力未就绪，要求显式选择联调入口。

| 配置项 | Icefield | IcefieldMinimal |
| --- | --- | --- |
| 地图与边界 | 第 6 节正式地图 | 沿用正式地图、玩家出生点和障碍定义 |
| 初始普通/精英数量 | 40 / 10 | 1 / 0 |
| 出生网格 | 5×10 | 1×1，使用出生点右侧 200 逻辑像素的格心，按原版碰撞规则修正 |
| bossEnabled、切换阈值 | true、5 | false、0，advance 保持普通阶段 |
| 角色能力 | 三角色，随 D-04 就绪 | D-02 首先实现 Moon，其他角色请求明确报错 |
| 击败敌人后的处理 | 继续正式阶段与胜负判定 | 存活数为 0 时不触发胜利，未死亡玩家的 GameResult 保持 None，按 Esc 返回菜单 |
| 资源准备 | 随 A-05 接入完整必需素材 | B-02 准备地图、Moon、矿工、基础攻击和血量素材 |

--minimal 只选择联调关卡，伤害、生命、冷却和碰撞沿用正式角色与敌人定义。RuntimeFlags 的正式默认值保持第 5 节约定，六敌人筛选对单敌人配置仍只保留该敌人。D 校验不支持的角色、敌人和配置时返回具体错误。最小流程的击败与返回以敌人存活状态、Esc 和再次开始验证，正式结果页及胜利延时交 D-04/C-03/A-05 验证。

## 7. 场景与页面请求

场景控制属于 `src/app/scene_controller.h`（A-02），页面属于 `src/ui/ui_controller.h`（C-01/C-03）。C 使用请求值交给 A 执行切换。SceneId、SceneRequest、UiContext 由 A-02 在 app/scene_types.h 提供。音频枚举和 VolumeSettings 由 A-02 在 audio/audio_types.h 提供，C-02 实现服务。类型头文件仅依赖基础值类型与 game_types.h。控制器头文件前置声明 UI 和音频服务，避免 C-01 等待 C-02 或形成头文件循环。

```cpp
enum class SceneId { Logo, MainMenu, CharacterSelect, Settings, Playing, Result };
enum class SceneRequestKind { OpenCharacterSelect, OpenSettings, StartGame, BackToMenu, Restart, Quit };
struct SceneRequest {
    SceneRequestKind kind;
    std::optional<CharacterId> character;
};
struct UiContext {
    SceneId scene;
    qint64 sceneEnteredAtMs, nowMs;
    GameResult result;
    VolumeSettings volumes;
};
explicit SceneController(LevelId launchLevelId = LevelId::Icefield, AssetStore* assets = nullptr);
const GameState* SceneController::gameState() const;
const GameRenderer* SceneController::renderer() const;
GameResult SceneController::result() const;
SceneId SceneController::scene() const;
bool SceneController::request(const SceneRequest& request, qint64 nowMs, QString* error);
bool SceneController::step(InputFrame input, qint64 nowMs, QString* error);
bool SceneController::enterResult(const GameResult& result, qint64 nowMs, QString* error);
bool GameWindow::requestScene(const SceneRequest& request, qint64 nowMs, QString* error);
void UiController::enter(SceneId scene, qint64 nowMs);
void UiController::leave(SceneId scene);
std::vector<SceneRequest> UiController::update(const UiContext& context);
std::vector<SceneRequest> UiController::handleInput(const InputFrame& input, const UiContext& context);
void UiController::draw(QPainter& painter, const UiContext& context) const;
```

launchLevelId 在构造时按值保存，限定为本节两种关卡，同一控制器内跨局保持。非法枚举值在开始请求时返回参数错误。

request 成功 true，非法状态/参数 false 并填写 error，保留原场景和原局。StartGame 必须携带有效角色，仅在 CharacterSelect 接受。Restart 仅在 Result 且延时满足时接受，采用最近一次成功启动的角色、关卡、seed 与 flags。其他请求 character 为空。

C 通过 GameWindow::requestScene 向窗口持有的控制器提交请求；成功引起场景变化时窗口清空输入，失败不清空。游戏真实结束后由 A-04 在 Playing 调用 enterResult，传入 D 给出的有效结果及返回时间；A-02 不制造游戏结果。该入口只接受带完成时间和返回时间的胜负结果，失败保留原场景。

MainMenu 可打开选角或设置，CharacterSelect/Settings/Playing 可返回 MainMenu。Logo 达到 1800ms 后接受 BackToMenu，Result 的普通 BackToMenu 请求需达到 returnAllowedAtMs。Quit 结束应用。窗口关闭事件直接进入 A 的退出清理。

step 成功返回 true 并清空 error。请求失败时销毁候选对象、保留旧局和场景，返回 false 并填写具体原因。当前游戏更新或关卡推进失败时立即停止后续阶段，执行 game.end、renderer.reset、输入 releaseAll 和页面切回 MainMenu，刷新上下文后返回 false。窗口接收错误，在清理完成后展示一次非阻塞错误消息。同一步只报告首个错误。

GameWindow::advanceSimulation 是一个逻辑步的窗口组装入口，输入仅取帧一次。它先调用 SceneController::step 处理快捷键及战斗更新，场景未变时调用 C 的 update/handleInput 各最多一次并处理请求。战斗由 step 按约定顺序更新并提交结果，音频通知由 A-05 接入。每步最多接受一次请求或快捷键引起的场景转换，转换后丢弃该帧剩余事件及持续快照。进入 Playing 的首步使用空 InputFrame，避免选角点击触发普攻。战斗产生结果时立即提交 Result 并执行 leave/enter，刷新上下文。重复开始请求在场景转换后拒绝。

| 场景与条件 | 物理按键优先级 |
| --- | --- |
| Result 且已达到 returnAllowedAtMs | 首个真实键盘按下返回 MainMenu，包括 Esc/F4 |
| 其他情况的 F4 | 退出应用 |
| MainMenu 的 Esc | 退出应用 |
| CharacterSelect/Settings/Playing 的 Esc | 返回 MainMenu |
| Result 延时未到时的 Esc | 由 step 的快捷键路径立即返回 MainMenu，兼容原版 |
| Result 延时未到时的其他键 | 保持结果页 |
| Logo 的 Esc | 记录退出意图，Logo 到时后退出 |

延时未到的 Result Esc 由 A 的内部切换路径处理，普通页面请求仍受延时约束。Logo 的 Esc 转为 SceneController 持有的延后退出意图，在 Logo 到时后执行，释放原输入事件。Logo 中 F4 可立即退出，以支持非阻塞窗口响应。该非阻塞处理的 F4 时机作为设计选择，在 C-03 与原版实测对照。

A 在临时 GameSession、LevelController、GameRenderer 中准备新局。候选绘图器借用同一个 AssetStore，依次执行必需资源 prepare、initialize、reset/start。准备期间旧游戏、旧绘图器与当前页面保持有效，paintEvent 继续读取旧完整状态。全部成功后在主线程无事件处理的提交段中一起替换三个对象，清理输入、提交 Playing 并销毁旧对象。失败时销毁所有候选对象，保留旧局、旧画面和页面并显示原因。共享缓存中成功加载的新资源可保留。候选绘图器初始无临时显示状态，提交后直接使用已准备的资源。重开复用同一过程，角色更换传入新的 CharacterId。

返回菜单执行 game.end、输入 releaseAll、renderer.reset、页面 leave/enter 和切歌。Quit 还停止更新调度、停止音频、销毁资源借用方、释放 AssetStore，最后销毁窗口。音量与共享资源跨局保留。

C 在 update 中按 nowMs-sceneEnteredAtMs 展示 Logo 的 0、1、2、1、0 帧，各持续 100、50、1500、50、100ms，到时返回 BackToMenu 请求。enter(Settings) 重置第一页与悬停。enter(CharacterSelect) 保留上次选中的有效角色，仅重置悬停与按压状态，初次选中 Moon。UiController 借用同一个 AssetStore 和 AudioService，设置按钮调用 adjustVolume，页面上下文每步从唯一所有者读取。

## 8. 资源与绘图入口

B-01 在 `src/render/asset_store.h`、`sprite_draw.h` 提供资源与基础绘图，B-02 至 B-04 在 `game_renderer.h` 提供游戏绘图。C 借用同一个 AssetStore。

```cpp
enum class Transparency { Alpha, BlackKey, Opaque };
struct GifClip { std::vector<QImage> frames; std::vector<int> delaysMs; };
struct SpriteDraw {
    QRect sourcePixels;
    QRectF destinationLogical;
    bool mirrorX;
    qreal rotationDegrees, opacity;
};
const QImage* AssetStore::loadImage(const QString& relativePath, Transparency mode, QString* error);
const GifClip* AssetStore::loadGif(const QString& relativePath, QString* error);
int AssetStore::loadFont(const QString& relativePath, QString* error);
const QImage& frameAt(const GifClip& clip, qint64 nowMs, qint64 startedAtMs);
void AssetStore::clear();
void drawSprite(QPainter& painter, const QImage& image, const SpriteDraw& draw);
bool GameRenderer::prepare(CharacterId character, const LevelDefinition& level, QString* error);
void GameRenderer::draw(QPainter& painter, const GameState& state, bool showMinimap) const;
void GameRenderer::reset();
```

relativePath 相对 assets，通过现有 ResourcePaths::file 定位。图片以路径和透明模式为缓存键，GIF/字体按路径缓存。失败分别返回 nullptr 或字体 ID -1，error 包含实际路径和原因。成功加载的 GifClip 非空，帧数与 delaysMs 长度相同。GIF 原始百分之一秒延时转换为毫秒，缺省 100ms、最小 40ms，与原版一致。

frameAt 的 clip 必须来自成功的 loadGif，包含非空帧及等长、均为正值的延时数组。无法解码或无有效帧时 loadGif 返回 nullptr，调用方在准备阶段处理错误。

frameAt 以 max(0, nowMs-startedAtMs) 对总帧时长取模，按累计延时返回缓存帧的常量引用。相同时间得到相同帧。该草案采用绝对时间定位，长卡顿后的视觉表现与原版有界追帧可能不同，该差异交 B-05 对照记录。

SpriteDraw 的空 sourcePixels 表示整图，destinationLogical 为逻辑画面矩形，rotationDegrees 绕其中心顺时针旋转，mirrorX 水平翻转，opacity 范围 0～1。drawSprite 保存并恢复 painter 状态，绘制期间只使用准备好的资源。

AssetStore::clear 释放缓存并注销其注册的字体，重复调用安全。GameRenderer 构造时借用 AssetStore。prepare 根据角色与 LevelDefinition.id 准备该配置必需资源，完整关卡资源随 B-03/B-04 提供，最小清单见第 6 节。未支持的配置或缺失资源返回 false 并给出原因及路径。prepare 使用临时资源引用集合，成功后一次提交，失败保留该绘图器此前的准备状态。draw 读取 const GameState，使用 camera、D 给出的 visible 和动作/效果状态。reset 仅清理实体 ID 对应的动画进度、残影与本局临时图层，保留 prepare 得到的资源引用和准备配置，也不调用 AssetStore::clear。析构释放资源借用。

GameWindow 先应用 logicalToWindow，B 再将世界坐标转换为逻辑画面。地面、技能底层、人物/障碍/掉落排序、投射物与特效、HUD、小地图和结果覆盖层按原版对应路径绘制。Result 画面由 B 绘制，交互由 C 提供。重复 paintEvent 保持战斗状态与结果一致。

## 9. 音频服务

C-02 在 `src/audio/audio_service.h` 实现。AudioService 是 A 持有的 QObject，内部 QMediaPlayer/QAudioOutput 采用父子所有权。

```cpp
enum class MusicTrack { None, MainMenu, CharacterSelect, NormalBattle, BossBattle };
enum class VolumeChannel { Background, Battle };
struct VolumeSettings { int background = 5; int battle = 5; };
bool AudioService::play(MusicTrack track, QString* error);
VolumeSettings AudioService::volumes() const;
void AudioService::adjustVolume(VolumeChannel channel, int delta);
void AudioService::stop();
// Qt signal
void AudioService::errorOccurred(const QString& absolutePath, const QString& reason);
```

play 返回是否接受请求。立即失败返回 false，异步解码/设备错误通过 errorOccurred 报告具体路径和原因。曲目使用原版 MP3，经 ResourcePaths 定位并循环播放。相同曲目重复 play 保持进度，None 等同 stop，stop 幂等。析构停止播放并释放对象。

MainMenu/Settings 使用 MainMenu，CharacterSelect 使用 CharacterSelect，Playing 按 phase 使用 NormalBattle/BossBattle。Result 保持结束时曲目，返回菜单切回 MainMenu。A 在完整步提交场景/阶段变化后通知音频，错误显示或记录一次。真实播放效果按实际设备验收。

volumes 返回背景和战斗档位，默认均为 5。adjustVolume 将指定档位加 delta 后钳制在 0～10，立即更新对应曲目的音量。NormalBattle 基准为 940，其他有效曲目为 880。先按整数计算 clamp(baseline * level / 5, 0, 1000)，再除以 1000.0 转换为 Qt 输出的 0～1。

## 10. 调用顺序示例

以下为声明式调用示例，变量由 A 持有，返回 false 的入口必须立即停止当前路径并展示 error。按第 7 节在候选对象中准备新局，全部成功再提交场景。

```cpp
// C 选角后，由 A 处理带角色 ID 的开始请求。
SceneRequest start{SceneRequestKind::StartGame, CharacterId::Moon};
if (!sceneController.request(start, nowMs, &error)) {
    showError(error); // A/C 的错误展示位置
    return;
}

// simulationStep 外部调度路径，每步仅调用一次。
if (!sceneController.step(inputState.takeFrame(), nowMs, &error)) {
    showError(error); // 窗口在控制器完成状态处理后展示一次非阻塞错误
}

// paintEvent 只读取完整状态。
painter.setTransform(viewport.logicalToWindow());
if (const GameState* state = game.state()) {
    gameRenderer.draw(painter, *state, showMinimap);
}
uiController.draw(painter, uiContext);

// C 的返回/重开请求由 A 在下一逻辑步按结果延时验证。
SceneRequest back{SceneRequestKind::BackToMenu, std::nullopt};
if (!sceneController.request(back, nowMs, &error)) {
    showError(error);
}
```

上述代码仅展示外部调用。request 内部依第 7 节准备并提交候选对象。step 内部在 Playing/Result 的有效会话上依次调用 updateActors → advance → updateCombat，同一步使用同一 nowMs，任一步失败立即停止并执行本节错误处理。窗口仅调用 step，内部三个入口由 SceneController 调用。showError 表示 A/C 的错误展示位置。普通结果返回请求受 3000ms 约束，Result 的 Esc 特殊路径由 A 的 step 内部直接处理。重开采用相同的新局准备流程，退出执行第 7 节的释放顺序。

## 11. 原版依据与后续验证

| 内容 | 固定原版入口 |
| --- | --- |
| 输入、场景和按键优先级 | [ui_manager.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/ui_manager.cpp)，character_select_module.cpp |
| 玩家、大招、蓄力与时间差 | [level_map_player.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/level_map_player.cpp)，level_map_moon_attacks.cpp |
| 更新顺序、结果、重置 | [level_map_lifecycle.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/level_map_lifecycle.cpp)，level_map_constants.h |
| 关卡和 Boss 切换 | [level_map_stage_config.h](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/level_map_stage_config.h)，level_map_battle_flow.cpp，level_map_enemy_ai.cpp，level_map_enemy_distribution.cpp，test_toggles.h |
| 摄像机、视野与障碍 | [level_map_core.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/level_map_core.cpp)，level_map_enemy_visibility.cpp，level_map_obstacle_layout.cpp，level_map_obstacle_collision.cpp |
| 绘图、透明和动画 | [level_map_rendering.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/level_map_rendering.cpp)，render_utils.cpp，render_utils_gif.cpp，animation.cpp |
| 曲目和音量 | [menu_music.cpp](https://github.com/ningsishuzhuo/Final-Project/blob/94b4ce9b1199c6e64d448755084850acd9769a5a/Final%20Project/menu_music.cpp)，game_settings_module.cpp |

原版 UpdateIcefieldNormalWaveLifecycle 直接返回 false，实际阶段切换按 UpdateEnemyAI 调用链提取。六敌人开关保留默认开启，单敌人配置用于最小流程联调。素材路径与哈希见 [asset-baseline.json](asset-baseline.json)。

A-01 按类型、参数、单位、返回值、所有权、有效期和调用顺序审核。后续实现任务覆盖短点击、追赶输入、失焦蓄力、缩放瞄准、重复重绘、Boss 切换、结果延时与 Esc/F4、切角色与重开清理，并按实际设备检查音频和部署。执行结果记录到 [ACCEPTANCE.md](archive/reports/ACCEPTANCE.md)。

固定原版源码仍是契约参照。当前实测证据及剩余原版对照项目见 [A-06 交付汇总](archive/reports/A06_DELIVERY_SUMMARY.md)。

## 12. A-01 下游契约核验记录

以下为 A-01 当轮审核历史。本轮完成任务文档静态核对与边界推演，复核修订明确了 D-01 → A-02 的类型依赖、分阶段组装、IcefieldMinimal、候选绘图器事务和世界坐标锚点。修订了 D-01/A-03 的类型提供顺序、C-01/C-02 的音频值类型依赖、选角状态保留、页面更新次数、场景转换后的输入消费及 GIF 调用前提。以下为文档推演结果，运行检查随下游实现执行。

| 边界 | 契约推演结果 |
| --- | --- |
| 两步之间完成短点击 | 按下与松开边沿顺序保留，最终持续状态为空 |
| Q/Shift 同按后释放 Q | Ultimate 持续为真，该次释放 action 为空，全部释放才解除 |
| 回调追赶 3 步 | 首步消费事件，后两步读取持续快照，各步使用统一时间 |
| 月神蓄力时失焦 | 清空输入，FocusLost 取消蓄力，等待新输入 |
| 1920×1080 窗口中心 (960,540) | 缩放 1.8，左右各留白 240，逻辑点为 (400,300) |
| 确认选角并开始 | 转换后丢弃原输入，新局首步空输入 |
| 结果时间为 0 | 返回时间为 3000，2999 时普通返回拒绝，3000 时允许 |
| 结果页 Esc/F4 | 延时前 Esc 特殊返回、F4 退出；到时任一真实键盘按下返回菜单 |
| 正式普通阶段存活 5 / 4 个 | 5 时保持，4 时一次 EnterBoss，生成完整 40+10 与 Boss |
| Boss 死亡且非 Boss 存活 1 / 0 个 | 前者继续，后者胜利；同一步玩家死亡采用 Defeat |
| 最小配置存活 1 / 0 个 | 两者均不进入 Boss，玩家存活且击败敌人后结果保持 None，Esc 返回并可重新开始 |
| 新角色资源准备成功、候选游戏初始化失败 | 销毁候选绘图器，旧绘图器与旧结果画面仍有效，共享缓存允许保留新增素材 |
| 绘图器 prepare 后 reset | 本局临时状态清空，已准备资源和配置仍有效 |
| ActorPose 中心 (1600,1200)，相机左上角 (1200,900) | 逻辑中心 (400,300)，绘图按素材偏移定位，D 碰撞保持世界中心 |
| 重开或换角色 | 重建实体、计时和随机序列，清理输入及显示缓存，音量与共享资源保留 |
| 新局资源失败或非法命令 | 返回具体错误，候选局清理，旧局和页面保留；当前局更新失败按第 10 节结束并返回可操作页面 |

sofer-ui 审核与 B/C 使用方反馈、Windows 原版实测、接口编译接入和运行检查仍待执行。Logo F4 响应时机与 GIF 长卡顿表现采用第 7、8 节记录的设计选择，交 C-03/B-05 对照验证。

### 复审反馈记录

sofer-ui 的 Request changes 已按错误出口、重开语义、D-01 清单、资源所有权和能量语义修订。B（xxxzjsj）对状态、坐标、资源和 HUD 的意见待收集，C（Something710）对页面上下文、错误展示和音频的意见待收集。实际反馈需记录所核对提交、评论链接、问题和处理结论后提交 sofer-ui 复审。
