# Final Project：EasyX → Qt

将 [Final-Project](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a) 中的 EasyX 游戏迁移到 Qt，保留原有玩法，为后续扩展提供基础。

## 当前状态

工程骨架已接入主分支：窗口、Logo、输入、计时、资源定位和原版 86 个素材已就位。菜单、选角、战斗、GIF、音频播放和结算尚未迁移。当前运行结果是 Logo 窗口。

具体任务和人员分工由小组商定。

## 从这里开始

- [构建与运行](docs/BUILDING.md)：安装依赖、打开工程、运行程序。
- [协作流程](CONTRIBUTING.md)：认领任务、写代码、提交 PR、审核与合并。
- [骨架与迁移说明](docs/MIGRATION.md)：现有接口和迁移时需要注意的事项。
- [验收清单](docs/ACCEPTANCE.md)：完成迁移时逐项核对。

## 目录

| 路径 | 内容 |
| --- | --- |
| `src/app/` | Qt 窗口与更新调度 |
| `src/platform/` | 输入状态与资源路径 |
| `assets/` | 原版素材 |
| `tests/` | Qt 平台基础测试 |
| `tools/verify_assets.py` | 原素材 SHA-256 校验 |
| `.github/` | 自动构建与 Issue/PR 模板 |
| `docs/` | 构建、技术说明和验收清单 |

工程入口为 `CMakeLists.txt`。素材来源及哈希见 [资源记录](docs/asset-baseline.json)。
