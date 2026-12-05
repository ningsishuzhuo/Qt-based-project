# B-05 视觉回归与清理报告

**状态：代码修复与自动化测试通过；真实桌面主菜单、失败和胜利画面已检查。Alpha 修复后的死亡素材桌面复核、其他未覆盖的原版逐项对照、PR/A-06 移交尚待完成。**  不以自动化测试替代真实桌面视觉检查。

## 一、范围、基线与环境

- 任务：B-05，前置 A-05、B-03、B-04。
- 当前分支：`feat/b05-visual-regression`；基线 `4275ec2`（`origin/main`，A-05 PR #49 合并后）。
- 代码来源：用户上传的本分支 `B05_source_audit.zip`（`src/`、`tests/`、`docs/`、`assets/` 和 `CMakeLists.txt`），并结合用户提供的本地 Git 差异、Windows 编译/测试输出。
- 对照参考：用户提供 `Final-Project-3.0-fixed-v2.zip`。仓库 `docs/asset-baseline.json` 指定上游素材提交 `94b4ce9b1199c6e64d448755084850acd9769a5a`。素材哈希与此**仓库自带清单**一致，但未从上游提交独立下载复核，且 ZIP 中六敌人开关默认值与最新审核更正不同；因此不能认定整个 ZIP 代码代表最终正式原版契约。
- Windows 桌面、Qt 6.12.0、MinGW GCC 13.1.0；CMake + Ninja；具体 Windows 版本和显示器 DPI 未记录。
- Debug：`build-b05`；Release：`build-b05-release`。
- 最后一次用户提供的命令：`cmake --build build-b05 --parallel 4` + `ctest --test-dir build-b05 --output-on-failure`，**10/10 通过，0 失败，59.21 秒**（针对性 Alpha 修复及新增死亡素材绘制测试编译通过后）。先前结算界面修复后也曾 10/10 通过，耗时 63.51 秒。
- `git diff --check` 无报错；当前预期本地共修改 6 个文件（见“变更清单”，最终以提交前 `git status` 为准）。

## 二、实机操作、截图与结论

| 项目 | 操作/证据 | 结论/限制 |
| --- | --- | --- |
| 主菜单与字体 | Qt Windows 运行并截图，`../evidence/b05/qt_main_menu.png` | 画面清晰，按钮与标题未见错位；仅覆盖这张窗口尺寸 |
| 失败结算 `GAME OVER` | 在实际冰原战斗中 HP 归零并截图，`../evidence/b05/qt_result_game_over.png` | 标题、灰白颜色、背景上的战斗画面和底部“按任意键返回”可见；用户实测未发现错位，符合对照 ZIP 中 `level_map_hud.cpp` 的主要常量 |
| 胜利结算 `VICTORY` | 用户完成实机通关并截图，`../evidence/b05/qt_result_victory.png` | 标题显示居中、灰白，未见明显缩放错位；角色与标题重叠属于战斗场景先绘、结算字后绘的层级表现。底部返回提示在该截图不清晰，不能据此宣称完全一致 |
| HUD/小地图 | 实际打开小地图，截图 `../evidence/b05/qt_minimap_hud.png`；之前实机观察了 HP/护甲/能量与大招图标 | 主要布局和标记规则与对照版代码一致，大招激活/冷却动画已由用户实测；原版同步截图尚缺 |
| 敌人替换 | 击杀约两名敌人，截图 `../evidence/b05/qt_enemy_transition.jpg` | Qt 默认六敌人开关 `true`；剩余存活数低于 5 后进入 Boss 阶段，替换敌人并生成完整 40 普通 + 10 精英 + Boss（依据当前公共契约）；这是正常阶段切换，不是仅仅可见性轮换 |
| 动画/镜头/缩放/遮挡 | 用户在 Debug/Release 下进入冰原、移动、释放技能和调整窗口；提供实机视频/截图 | 已覆盖主要运行场景，未报告明显错位；不同 DPI、所有角色动画和原版同步逐帧比较仍未完成 |
| 透明边缘 | 游戏截图、原始 PNG/BlackKey 像素比较 `../evidence/b05/analysis_moon_death_alpha_comparison.png`（**分析图，非桌面实拍**） | 已定点改用原生 Alpha 并新增渲染回归测试（10/10 通过）；修改后的死亡场景桌面实际观感仍待确认 |

截图中的逻辑画布采用等比缩放；当前两张最新截图均为 1204×947 的 Windows Qt 窗口画面。截图不是原版与 Qt 的同场景并排比较，不支持“全画面逐像素一致”结论。

## 三、已经修改的代码（截至最新编译/测试输出）

| 文件 | 修改目的 | 验证 |
| --- | --- | --- |
| `src/render/hud_renderer.cpp` | 缓存大招 HUD 彩色/灰度缩放图，避免每帧重算 | 10/10 测试通过；用户实机看过激活、灰化、恢复 |
| `src/app/game_window.cpp` | 结算标题恢复 `GAME OVER`/`VICTORY`、104 像素 Type 字体、灰白渐亮；直接覆盖在最后战斗帧上，底部提示改回原版位置 | 失败结算实机截图；10/10 测试通过；胜利结算已有实机截图 |
| `src/app/game_window.h` | 保存结算字体家族 | 与上述变更共同编译通过 |
| `tests/tst_game_window_ui.cpp` | 更新结算界面相关颜色及文本预期 | `qt_port_game_window_ui` 通过 |
| `src/render/game_renderer.cpp` | 对死亡立绘、部分带原生 Alpha 的障碍与爱神十字架定点改用 `Transparency::Alpha`，保持其他素材 BlackKey 契约不变 | 编译通过、`qt_port_game_renderer` 通过 |
| `tests/tst_game_renderer.cpp` | 新增月神、太阳神、爱神死亡图黑色不透明轮廓的图像绘制回归测试；补入 `render/sprite_draw.h` 声明 | 编译通过、`qt_port_game_renderer` 通过 |

截至最新用户输出：针对性 Alpha 修复及新增测试已在本地应用并通过全套测试。预期上述 **6 个文件**尚未提交；`git diff --check` 通过。报告及证据是否已加入仓库尚待最后 `git status` 确认。

## 四、素材与资源加载审查

- `B05_source_audit.zip` 的 86 个素材文件与仓库自带 `docs/asset-baseline.json` 的 86 条 SHA-256 **逐一匹配**；包括 62 PNG、19 GIF、4 MP3、1 TTF。与基线清单匹配不等于已独立核实远端提交文件。
- 62 PNG 与 19 GIF 均可用 Pillow 解码；19 GIF 共 145 帧。Qt 使用 `QImageReader` 并保存帧及延时，既有动画测试通过。
- 静态扫描已识别的源码素材路径均有对应资源，未发现明确缺失；动态生成路径没有逐条确认。
- `src/app/scene_controller.cpp` 为新对局调用 `GameRenderer::prepare()`；`AssetStore` 缓存 PNG/GIF，`GameRenderer::draw()` 和已检查的 `GameWindow::paintEvent()` 绘制链路未发现逐帧读盘/图片解码。新局可重新 prepare，但缓存仍然保留。
- `GameRenderer::draw()` 的绘制顺序为地面→技能效果→世界实体 Y 深度排序→HUD→小地图。屏幕等比居中变换位于 `viewport_transform.cpp`。
- 菜单与结算标题使用原素材 `Type.ttf`，结算界面字体只在构造阶段注册，不在每帧绘图里注册；HUD 数字依旧使用 `SimHei`。
- 公共接口清理：`GameRenderer::reset()` 仍存在调用方，不能删除；未确认其他可以安全移除的废弃公共接口；本次未做破坏性接口删除。

## 五、遗留差异与风险记录

| 编号 | 现象及证据 | 当前处理 |
| --- | --- | --- |
| ALPHA-01 | 带原生 Alpha 的死亡立绘曾经使用 BlackKey，导致不透明黑色像素被去除；分析图展示了月神死亡素材处理差异。 | **已定点修复并通过新增像素级渲染测试**；BlackKey 全局契约保持不变。尚需修复后真实桌面死亡场景检查，不把分析图当成实机截图 |
| HUD-FIDELITY-01 | 原版大招灰度偏灰白，按非透明图标区域计算可见颜色；Qt 当前的 `qGray` 与矩形裁剪略有不同。 | 功能已实机通过，精确观感差异需同步截图对比；缓存优化不等同于完全还原灰度算法 |
| PERF-01 | Debug 阶段切换时用户曾见短暂停顿；Release 下不复现。 | 根因未测量；记录观察，不声称已修复 |
| RESULT-01 | `GAME OVER` 与 `VICTORY` 都有真实桌面截图。 | 两种标题的显示和缩放均已核对；不同 DPI/原版完全同步仍未覆盖 |
| FIDELITY-02 | 全量原版同状态的透明、动画、字体、镜头和遮挡逐项同步截图缺失。 | 供 B-05 审核/A-06 汇总时追踪；目前不能标为完全一致 |
| SOURCE-01 | 参考 ZIP 中六敌人开关旧值 `false`，审核已明确撤回该要求；Qt 当前默认 `true`，显式 `false` 仍受支持。 | 以最新审核公共契约为准，B-05 不改战斗逻辑 |

## 六、提交与移交 A-06

- 本报告和真实桌面截图应添加为 `docs/archive/reports/B05_VISUAL_REGRESSION_REPORT.md`、`docs/archive/evidence/b05/`。
- 建议只提交 6 个上表源码/测试修改，以及本报告和证据；不要提交构建目录、原版 ZIP、审计压缩包或临时补丁。
- 检查：`git diff --cached --check`；确认 `git diff --cached --stat` 只含 B-05 文件。
- B-05 PR 需关联该任务对应 Issue（编号尚未提供），**只请求 `@ningsishuzhuo` 审核**。报告明确交 A-06 做最终汇总，不宣称已合并/已交接。

## 七、最新验证记录（2026-11-23）

- 应用 `b05-alpha-targeted-death-outlines.patch` 后，新增的渲染测试最初因缺少 `render/sprite_draw.h` 声明导致编译失败；补齐 include 后再次编译成功。此处只记录过程，不将修复前失败视为最终结果。
- 最终 `cmake --build build-b05 --parallel 4` 成功，`ctest --test-dir build-b05 --output-on-failure` **10/10 通过，0 失败，总计 59.21 秒**；`git diff --check` 无输出。
- 已通过源码/自动化证据：三名主角死亡图的原生 Alpha 不透明黑色像素能进入 `GameRenderer` 的最终画面；岩石、破损矿车及爱神十字架的模式变更已经编译，但没有新增逐素材桌面截图。
- 用户已上传 `VICTORY` 真实桌面截图（`docs/archive/evidence/b05/qt_result_victory.png`）。该截图不代替透明修复后的死亡素材实拍。
