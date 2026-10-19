# 接下来需要做什么

当前先准备仓库和开发基础；成员账号、邀请和具体分工后续再处理。

## 仓库负责人

1. 查看骨架 PR 的文件和测试结果。确认范围是“迁移基础工程”，完整游戏仍需后续实现。
2. 在能运行原版的 Windows 电脑上保留 `Final-Project` 的 `1.0版本`，录制 `ACCEPTANCE.md` 中的参照流程，记录原版已知问题。
3. 本地安装 Qt Creator、Qt 6.8.3 的 Widgets/Multimedia、MSVC 2022 64-bit 套件，以及 Visual Studio 2022 C++ 桌面工具。若选择其他版本，先统一团队版本并验证构建。
4. 克隆 `Qt-based-project`，在骨架 PR 合并前检出 `chore/qt-migration-bootstrap`；合并后使用 `main`。用 Qt Creator 打开 `CMakeLists.txt`，构建并运行。
5. 后续成员接受邀请后，再认领未指派的迁移任务、确定集成人和公共接口维护人。
6. 在原功能验收完成前，把新增关卡和功能作为后续需求记录。

## 查看当前骨架

```sh
git clone https://github.com/ningsishuzhuo/Qt-based-project.git
cd Qt-based-project
git switch chore/qt-migration-bootstrap
```

构建和测试命令见 README。预期仅显示原版 Logo，没有菜单和可玩战斗。不要据此判断原游戏已迁移。

## 成员加入后

从最新主分支创建各自功能分支；先看任务的前置依赖和验收标准；用小 PR 逐步打通最小可玩流程。协作规则见 `CONTRIBUTING.md`，模块与接口见 `MIGRATION.md`。

## GitHub API 尚未完成时

若环境无法访问 `api.github.com`，Git 推送仍可能正常，但不能据此认定 PR、Issue、里程碑或 Actions 已创建/通过。网络恢复后，仓库根目录执行 `python tools/bootstrap_github.py --apply`，或让 Codex 继续执行。脚本先检查权限与远端分支，按稳定标识查找已有任务，避免重复创建。无需把访问令牌写入仓库或聊天。
