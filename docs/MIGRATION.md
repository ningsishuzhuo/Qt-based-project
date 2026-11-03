# 骨架与迁移说明

模块边界见 [架构规范](ARCHITECTURE.md)，代码与检查要求见 [编码规范](CODING_STANDARD.md)。A-01 在本页补充实际公共接口的名称、参数、单位、返回值、所有权、生命周期和调用示例；规划中的接口与已实现能力分别标注。

原版：[Final-Project / 1.0版本](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a)，63 个源文件、36 个头文件、86 个素材。Qt 工程已经搭好基础入口，完整游戏尚未迁移。

## 已有结构和接口

| 文件 | 作用 |
| --- | --- |
| `src/main.cpp` | 创建 QApplication 和 GameWindow |
| `src/app/game_window.*` | 窗口、绘制入口、键鼠事件、30ms 更新调度 |
| `src/platform/input_state.h` | 持续按键、鼠标按键和位置；失焦释放输入 |
| `src/platform/resource_paths.*` | 相对于可执行文件旁的 assets 定位素材 |
| `tests/tst_platform.cpp` | 覆盖资源定位、Logo 绘制、更新信号和输入处理 |
| `CMakeLists.txt` | 构建程序/测试，复制素材到可执行文件旁 |

`GameWindow::simulationStep(qint64 nowMs)` 每次代表一个 30ms 逻辑步，参数为单调递增的毫秒时间。短暂延迟最多追赶 3 步，严重卡顿后丢弃积压。

`GameWindow::inputState()` 提供当前输入；`ResourcePaths::file(relativePath)` 返回资源路径。初始窗口尺寸为 800×600。目前 Esc/F4 直接关闭窗口，接入场景后需按原版规则处理。

## 迁移时注意

- 保留可复用的 C++ 计算逻辑，替换 EasyX、Win32 绘图、输入、计时和音频依赖。
- 原版 `LevelMap::Draw()` 同时更新战斗和绘图，需拆开；Qt 重绘不能驱动伤害或波次。
- 先沿用 30ms 逻辑步长，避免直接改成 60Hz 导致按帧计算的速度变化。
- 新增游戏逻辑与绘图分开，界面通过请求切换场景。具体模块和接口在实现前共同确认。
- 关卡/角色数值与行为分开，集中定义；扩展内容不应要求修改窗口主循环。
- PNG Alpha、黑色透明键、GIF 帧延时和音乐播放要与原版对照。
- 原版 `test_toggles` 是运行配置，不是测试；初始普通战限制六个敌人的开关默认开启。

原素材路径和哈希见 [asset-baseline.json](asset-baseline.json)。完成标准见 [验收清单](ACCEPTANCE.md)。人员分工和任务轮次不在本文件预设。
