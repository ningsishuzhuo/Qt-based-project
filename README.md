# Final Project：EasyX → Qt

将 [Final-Project](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a) 中的 EasyX 游戏迁移到 Qt，保留原有玩法，为后续扩展提供基础。

## 当前状态

工程骨架已接入主分支：窗口、Logo、输入、计时、资源定位和原版 86 个素材已就位。菜单、选角、战斗、GIF、音频播放和结算尚未迁移。当前运行结果是 Logo 窗口。

第一阶段已拆分为 20 项任务，负责人、审核人和执行顺序见 [任务推进指南](docs/WORKFLOW.md)。

## 从这里开始

- [架构规范](docs/ARCHITECTURE.md)：模块职责、依赖、接口与更新约定。
- [编码与验收规范](docs/CODING_STANDARD.md)：命名、对象管理、格式与检查要求。

- [任务顺序与 Issue 完成指南](docs/WORKFLOW.md)：先做什么、怎样使用 VS Code、何时关闭 Issue。

- [构建与运行](docs/BUILDING.md)：安装依赖、打开工程、运行程序。
- [协作流程](CONTRIBUTING.md)：认领任务、写代码、提交 PR、审核与合并。
- [骨架与迁移说明](docs/MIGRATION.md)：现有接口和迁移时需要注意的事项。
- [验收清单](docs/ACCEPTANCE.md)：完成迁移时逐项核对。

## 目录

| 路径 | 用途与保留理由 |
| --- | --- |
| `src/` | 程序源码，必需；入口是 `main.cpp` |
| `src/app/` | Qt 窗口、事件处理和更新调度，构成当前运行骨架 |
| `src/platform/` | 共用的输入状态和资源定位，避免重复实现 |
| `assets/` | 原版图片、GIF、音乐和字体；完整迁移需要，当前仅使用部分素材 |
| `tests/` | Qt 平台基础测试，帮助发现资源、绘制和输入问题 |
| `tools/` | 素材 SHA-256 校验脚本，现有 CI 会调用 |
| `.github/workflows/` | Windows/Linux 自动构建和检查 |
| `.github/ISSUE_TEMPLATE/` | 可选的任务填写模板；PR 模板位于 `.github/` 下 |
| `docs/` | 构建、技术说明和验收清单，供成员查阅 |

源码与素材用于构建、运行；其余目录辅助协作和检查，均有明确用途。

### 素材分类

| 路径（相对于 `assets/`） | 内容 |
| --- | --- |
| `logo/`、`UI/` | 开场 Logo、菜单背景和按钮 |
| `music/` | 菜单、选角、普通战和 Boss 战音乐 |
| `character/月神/`、`太阳神/`、`爱神/` | 三角色的图片、动画和技能素材 |
| `character/冰原/` | 矿工、大雪猿、雪山大猿王素材；`item/` 保存场景物件 |
| `state/` | 状态效果；`door/` 为传送门，`status bar/` 为状态图标，`water/` 为药水 |

素材沿用原版目录，便于对照；调整路径时须同步修改资源引用和素材记录。

本地生成的 `build/` 保存编译产物和缓存，不提交到 GitHub；删除后可以重新构建。

工程入口为 `CMakeLists.txt`。素材来源及哈希见 [资源记录](docs/asset-baseline.json)。
