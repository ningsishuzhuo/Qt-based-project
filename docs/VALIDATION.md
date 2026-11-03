# 当前验证记录

本地验证平台为 Debian 13、GCC 14.2、Qt 6.8.2、CMake 3.31.6；验证时间为 2026-10-19。Qt 开发工具来自 Debian 签名软件源，未关闭签名或 TLS 验证。

## 已通过

- CMake 配置与 GCC 编译：`final_project_qt`、`qt_port_tests` 成功生成。
- CTest：1 个测试程序通过；Qt Test 中 4 个功能检查通过，另有初始化/清理共计 6 个 PASS，0 失败、0 跳过。
- 平台检查覆盖：从其他工作目录加载 Logo 和中文路径资源；窗口显示并绘制原版 Logo、事件循环继续产生逻辑步；失焦释放键鼠；自动重复的松键事件不会打断持续按键。
- 来源提交的 86 个素材逐一通过 SHA-256 校验。
- GitHub 初始化脚本的离线计划读取与 Python 编译检查通过。
- GitHub 初始化脚本的 2 个离线测试通过：重复执行保留已有 Issue/里程碑/PR（含已关闭记录）、不指派成员；权限未确认时在写入前停止。测试使用模拟 API，不代表真实远端操作通过。
- `git diff --check` 通过。

运行命令见 README。无界面测试使用 Qt 的 `offscreen` 平台，不是人工桌面验收。

## 尚未验证

- GitHub Actions 上的 Linux/Windows 运行结果，需要成功推送后查询远端状态。
- Windows/MSVC 本地构建、真实桌面交互和程序打包。
- GIF、音乐播放及原游戏功能；这些模块尚未迁移。
- GitHub API 的创建操作与重复执行，需要环境能访问 `api.github.com` 后实际核验。离线计划通过不代表 Issue、里程碑或 PR 已创建。

## 本地非阻塞提示

CMake 提示缺少可选 XKB 开发库，但 Qt Widgets 配置、编译与 offscreen 检查均通过。无界面测试环境的 Fontconfig 缓存目录最初不可写；可为测试设置工作区内的 `XDG_CACHE_HOME`，该提示不影响已执行的检查结果。
