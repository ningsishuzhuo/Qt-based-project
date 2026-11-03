# Final Project：EasyX → Qt

本仓库用于把 [Final-Project 的 1.0版本](https://github.com/ningsishuzhuo/Final-Project/tree/94b4ce9b1199c6e64d448755084850acd9769a5a) 迁移到 Qt。第一阶段恢复原有功能，后续再增加关卡与功能。

**当前为工程骨架，完整游戏尚未迁移。** 已提供 Qt 窗口、原版 Logo 显示、固定 30ms 逻辑步长、键鼠状态、失焦释放输入、统一资源路径、原版 86 个素材及自动测试。菜单、选角、战斗、GIF、音频播放和结算仍待实现。

## 开始开发

推荐 Qt 6.8.3、C++17、CMake 3.21+，安装 Widgets、Multimedia 和 Qt Test。工程最低支持 Qt 6.4；Linux 系统 Qt 可用于 CI 验证。Windows 推荐 Qt 6.8.3 的 MSVC 2022 64-bit 套件，安装 Visual Studio 2022 的“使用 C++ 的桌面开发”。四人本地开发尽量统一版本和套件。

Qt Creator：打开根目录 `CMakeLists.txt`，选择匹配编译器的 Qt 6 Kit，构建并运行 `final_project_qt`。

在已激活 Qt 套件的终端中，也可运行：

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Debug --parallel 2
ctest --test-dir build -C Debug --output-on-failure
```

单配置构建的程序一般为 `build/final_project_qt`；MSVC 多配置构建为 `build/Debug/final_project_qt.exe`。若 CMake 找不到 Qt，在 Qt Creator 中选择 Kit，或传入 `-DCMAKE_PREFIX_PATH=<Qt套件安装目录>`。Windows 的 MinGW 与 MSVC 库不能混用。

Ubuntu 24.04 / Debian 13 可安装系统开发包：

```sh
sudo apt-get update
sudo apt-get install -y cmake ninja-build qt6-base-dev qt6-multimedia-dev
```

构建时自动把 `assets` 复制到程序旁边。程序从自身目录读取资源，不依赖启动终端的工作目录。当前窗口显示原版 Logo，可用 Esc/F4 退出。

## 迁移与协作

- [四人完整协作流程与组长审查手册](docs/TEAM_WORKFLOW.md)
- [迁移范围、接口与里程碑](docs/MIGRATION.md)
- [原版回归与验收清单](docs/ACCEPTANCE.md)
- [成员开始前需要做什么](docs/GETTING_STARTED.md)
- [协作约定](CONTRIBUTING.md)
- [原始资源来源与 SHA-256](docs/asset-baseline.json)

`.github/workflows/build.yml` 配置 Linux 与 Windows 构建和平台测试。实际执行结果以 GitHub Actions 为准；配置存在不代表远端运行已通过。自动测试不替代真实窗口、音频、GIF 和完整游戏的人工验收。

GitHub 迁移任务的定义保存在 `.github/bootstrap/tasks.json`，可通过 `python tools/bootstrap_github.py --apply` 创建里程碑、未指派 Issue 和骨架 PR；需要 GitHub CLI 登录、仓库写权限以及 `api.github.com` 网络访问。成员账号和分工后续再确定。
