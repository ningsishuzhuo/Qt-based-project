# 协作约定

四人角色、分轮任务和 GitHub 操作步骤见 [TEAM_WORKFLOW.md](docs/TEAM_WORKFLOW.md)。A/B/C/D 是待对应真实账号的角色；成员接受邀请后，在 Issue 中认领模块，开始前确认依赖和验收条件。

1. 从最新 `main` 创建功能分支，例如 `feat/qt-renderer`、`feat/menu-audio`、`feat/battle-logic`。
2. 每个 PR 聚焦一个可验收的小步骤，说明关联 Issue、测试结果和已知差异。
3. 推送后查看 GitHub Actions 的 Linux、Windows 两项构建结果。失败时读取日志再修复。
4. 公共接口先在 Issue/PR 中达成一致，再修改调用方。避免多人同时重构全局状态。
5. 待成员加入后再确定集成人和模块负责人；涉及公共接口的 PR 由相关模块成员共同审阅。
6. 合并前运行 README 的构建和测试命令；涉及玩法时补充人工回归记录。

第一阶段保持原玩法与数值。新增关卡、角色、技能单独记录到后续阶段，不作为原功能迁移的通过条件。

建议的边界：`src/platform` 处理平台能力，`src/app` 管窗口和场景，后续 `src/render` 管绘图、`src/ui` 管菜单、`src/game` 管游戏状态与规则。游戏逻辑接收输入快照和时间，不直接读取系统键盘或操作绘图设备。

当前未设置分支保护或强制审批人数，以免在成员尚未加入时阻塞工作。成员加入后，仓库管理员可在 GitHub Rulesets 中保护 `main`：经 PR 合并、要求构建通过、至少一人审阅，禁止强制推送。

请勿提交 Qt Creator 的个人配置、凭据、`build` 目录或原项目的 `.vs` 缓存。资源来源与原始哈希见 `docs/asset-baseline.json`；修改原资源时应在 PR 中解释并同步更新清单。
