# 协作流程

一项任务的流程：**Issue → 功能分支 → 编码与自检 → PR → 一人审核 → 合并 main**。

第一阶段分工、依赖顺序与 Issue 完成示例见 [任务推进指南](docs/archive/tasks/WORKFLOW.md)。本页说明通用 Git 和 PR 操作。

首次使用 Git 时，在 Git Bash 中设置提交身份（替换为自己的姓名和 GitHub 提交邮箱）：

```sh
git config --global user.name "你的姓名"
git config --global user.email "你的提交邮箱"
```

首次推送按浏览器或 Git Credential Manager 提示登录自己的 GitHub 账号。

## 1. 认领任务

在 Issues 中确认任务范围和前置依赖，指定一名负责人、一名非作者审核人。审核人按直接下游接入或最终验收责任确定，不采用固定结对；第一阶段逐项安排见 [任务推进指南](docs/archive/tasks/WORKFLOW.md#每项任务的唯一审核人)。

任务至少写清：做什么、依赖什么、怎样验收。接口尚未确定时，先与受影响成员商量。

## 2. 建分支

先按 [构建说明](docs/BUILDING.md) 下载并运行工程。每项新任务从最新 main 建分支。以下编号和名称是示例，执行时替换：

```sh
git status
git switch main
git pull --ff-only origin main
git switch -c feat/23-character-flip
```

切换前先保存现有修改；不要在 main 直接开发。一个小任务使用一个分支，避免多人共用功能分支。

使用 fork 时，先用 `git remote -v` 确认远端：`origin` 常指自己的 fork，源仓库可添加为 `upstream`。以源仓库最新 `main` 为基线创建分支并推送到自己的 fork；不要假定 fork 的 `origin/main` 已同步。示例：

```sh
git fetch upstream
git switch -c feat/23-character-flip upstream/main
git push -u origin feat/23-character-flip
```

分支已有本地修改时先妥善保存；`upstream` 名称按实际配置替换。

## 3. 编码与自检

编码前阅读 [架构规范](docs/ARCHITECTURE.md) 和 [编码与验收规范](docs/CODING_STANDARD.md)。AI 辅助开发同时遵守根目录 [AGENTS.md](AGENTS.md)。新代码执行统一规范，既有代码随任务逐步整理，不批量重构无关内容。

- 只修改本任务涉及的内容；公共接口变化先告知使用方。
- 编译并运行受影响的功能；关键逻辑有对应测试时运行它。
- 用 `git diff` 查看差异，排除无关文件、个人路径和临时代码。
- 不提交 build、Qt Creator 的 `.user` 文件或凭据。

构建和测试命令见 [BUILDING.md](docs/BUILDING.md)。文档修改检查内容与链接即可。未执行的检查如实说明。

## 4. 提交并推送

使用 GitHub Desktop 选择文件，或在终端执行；文件路径必须换成实际修改的路径：

```sh
git add src/render/sprite_renderer.cpp
git diff --cached
git commit -m "feat(render): support character horizontal flip"
git push -u origin feat/23-character-flip
```

`commit` 保存到本地，`push` 才上传到 GitHub。后续在同一分支更新，提交后执行 `git push` 即可。

## 5. 创建 PR

网页进入 Pull requests → New pull request：base 选 main，compare 选自己的分支。填写：

- 改了什么、关联哪个 Issue。
- 怎样检查、结果是什么；界面变化附截图。
- 公共接口变化和已知问题（没有则写无）。

完全完成任务时写 `Closes #实际编号`；部分完成写 `Refs #实际编号`。未完成但需要讨论时可开 Draft PR。

## 6. 审核与修改

每项任务只指定一名非作者审核人，按直接下游接入或最终验收责任确定，具体账号与理由见任务内标注。审核人负责核对完整完成标准、接口可接入性和检查证据；需要专业信息时可向队友咨询，但不增加共同审批人。PR 的 Reviewers 只请求该任务指定审核人；审核通过、必要检查通过且反馈解决后再合并。

审核重点：是否完成任务、职责与接口是否合理、有没有明显错误、检查是否充分。需要时首次检出分支运行（本地已有该分支则直接 `git switch 分支名`）：

```sh
git fetch origin
git switch --track origin/feat/23-character-flip
```

审查人在 Files changed 留意见，完成后选择 Approve 或 Request changes。作者在原分支修改、提交、推送，原 PR 自动更新，不要重开 PR。审核人复核最新提交，逐项确认反馈已处理后标记讨论为 resolved；需要保留的问题说明原因，不以 Outdated 代替确认。若复审通过，更新审核结论；不能以作者自己的审核替代指定非作者审核。最新提交发生变化后应判断影响并重新确认审核与检查证据。

### 自动检查与 fork 排查

代码 PR 在合并前应核对最新提交对应的 `Qt build` Linux 和 Windows 检查均已成功；文档改动按其影响核对适用检查。Checks 为空、排队、跳过、取消或失败都不是通过；本地测试不能替代跨平台 CI。查看 PR 的 Checks 与仓库 Actions，打开具体运行记录确认关联 PR、提交和任务结果；失败时读日志，修复后检查新的运行。

PR 来自私有 fork 且没有运行记录时，由仓库管理员检查 Settings → Actions → General → Fork pull request workflows 中的 **Run workflows from fork pull requests**；也检查仓库 Actions 策略、触发条件与是否有待批准运行。启用 fork 工作流前，应理解该设置允许 fork 维护者使用具有源仓库读取权限的令牌；不要为排查而开启写权限或 secrets。设置变更后确认是否出现关联运行；如无运行，可由作者推送必要的新提交触发，或与管理员选择能验证该 PR 最新内容的方式。记录结果，不以旧提交或仅针对 main 的成功记录代替 PR 检查。

确有 CI 故障无法排除时，记录原因、影响、替代验证及未验证平台，并由组长与指定审核人明确决定后续处理；不得将缺失检查表述为通过。

## 7. 合并与同步

合并前确认目标为最新 `main`、核对当前 head 提交、指定非作者审核通过、审核反馈已处理、适用检查通过且没有未解决冲突。PR 合并按钮可点击或显示无冲突，不等于这些条件均已满足。最新提交变动后重新核对。使用 **Squash and merge**；普通改动经审核可由作者合并，影响多个模块的改动由组长协调。合并后确认 PR 状态与关联 Issue 的关闭状态；只有完整完成任务才应关闭 Issue。确认无需保留后删除已完成的远端功能分支。

下一项任务开始前，在现有修改妥善保存后更新 main：

```sh
git switch main
git pull --ff-only origin main
```

正在开发的分支需要同步 main 时：

```sh
git fetch origin
git merge origin/main
```

冲突先与另一位作者确认意图，整理冲突代码后重新构建、提交并推送；不要整文件盲选某一方。不确定时可在冲突提交前用 `git merge --abort` 退出本次合并。不要强推 main。

## 组长与作者共同检查

- 每个 PR 目标清楚；无关格式调整、资源改名和功能修改分开。
- 输入、时间、资源与游戏状态避免重复维护；绘图不修改战斗规则。
- 对象由谁创建、谁销毁明确；没有新增跨模块可写全局变量。
- 新函数沿用所在模块的格式和命名；复杂逻辑不堆在窗口或按钮回调中。
- 作者能解释改动，审核人能按说明复现；AI 生成代码执行同样要求。

## AI 辅助与操作边界

AI 使用者应在任务提示中给出 Issue、目标分支、验收标准和授权范围。AI 先检查仓库状态与依赖，按本流程提供改动、测试证据和未完成事项；不得把未运行的检查或未经人工完成的审核说成通过。AI 可协助审查，但指定的非作者审核人应核对证据并对最终审核结论负责；不能代替本人或用作者身份批准自己的 PR。

创建分支、推送、创建 PR、提交审核或合并均需在用户授权范围内进行；审查、批准和合并是独立操作，不因完成代码或 CI 通过而自动推定已获授权。AI 不修改仓库权限、Actions 策略或 secrets 来绕过检查；需要配置变更时说明影响，按团队授权执行。遇到不确定或执行失败，应记录事实和限制。

仓库规则是否强制执行，以当前 GitHub 设置为准；即使未设置分支保护，成员仍应遵守以上合并条件。
