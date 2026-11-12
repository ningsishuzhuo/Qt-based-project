# 构建与运行

团队开发与 Windows/Linux CI 统一使用 Qt 6.12.0、C++17、CMake 3.21+，安装 Widgets、Multimedia 和 Qt Test。

| 平台 | Qt 6.12.0 套件与编译器 |
| --- | --- |
| Windows x64 | MSVC 2022 64-bit，安装 Visual Studio 2022 的“使用 C++ 的桌面开发” |
| macOS Apple Silicon | macOS 桌面套件，使用 Apple Clang 和 macOS SDK |
| Linux x64 | 官方桌面套件 linux_gcc_64，使用匹配的 GCC。CI 为 Ubuntu 24.04 |

Qt 官方安装器中选择自定义安装，勾选 Qt 6.12.0 的桌面套件和 Qt Multimedia。Widgets、Qt Test 随基础套件提供。安装目录由各成员选择，个人绝对路径保存在本机配置中。

CMake 的最低 Qt 版本条件为 6.4。当前团队环境与 CI 的验证目标为 6.12.0，其他版本需另行验证。

首次下载：

```sh
git clone https://github.com/ningsishuzhuo/Qt-based-project.git
cd Qt-based-project
```

VS Code：安装 C/C++、CMake Tools 扩展，打开整个仓库文件夹，选择与 Qt 套件匹配的编译器。也可直接在已配置 Qt 与编译器环境的集成终端使用下方命令。编辑器扩展不能替代 Qt、CMake 和编译器安装；首次操作步骤见 [任务推进指南](WORKFLOW.md#3-vs-code-可以完成开发)。

Qt Creator：打开根目录 `CMakeLists.txt`，选择匹配编译器的 Qt 6 Kit，构建并运行 `final_project_qt`。

在已激活 Qt 套件的终端中，也可运行：

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Debug --parallel 2
ctest --test-dir build -C Debug --output-on-failure
```

单配置构建的程序一般为 `build/final_project_qt`；MSVC 多配置构建为 `build/Debug/final_project_qt.exe`。若 CMake 找不到 Qt，在 Qt Creator 中选择 Kit，或传入 `-DCMAKE_PREFIX_PATH=<Qt套件安装目录>`。Windows 的 MinGW 与 MSVC 库不能混用。

Linux 先安装 CMake、Ninja、C++ 编译器，以及 Qt 官方套件需要的系统依赖，再安装 Qt 6.12.0。系统依赖按 [Qt for Linux Requirements](https://doc.qt.io/qt-6.12/linux-requirements.html) 配置。Ubuntu 系统包提供的 Qt 版本与团队固定版本可能不同，配置前用 `qmake -query QT_VERSION` 核对当前套件。

Windows/Linux CI 的版本统一设置在 `.github/workflows/build.yml` 的 `env.QT_VERSION`。两个平台均通过 `install-qt-action` 安装该版本和 `qtmultimedia`。Windows 使用 `win64_msvc2022_64`，Linux 使用 `linux_gcc_64`。调整版本后，在 PR 中确认两平台的素材校验、构建和测试结果。

### Windows Qt Multimedia 部署

Windows 发布版本除主程序和 `assets` 外，还需要部署 Qt Multimedia 运行依赖。推荐使用与构建套件匹配的 `windeployqt` 自动收集依赖，并显式启用 Multimedia 插件：

```powershell
windeployqt --release --add-plugin-types multimedia .\build\Release\final_project_qt.exe
```

部署时应确认包含 Qt Multimedia 插件（`multimedia/ffmpegmediaplugin.dll`、`multimedia/windowsmediaplugin.dll`）及 FFmpeg 运行库（`avcodec`、`avformat`、`avutil`、`swresample`、`swscale`）。手工部署时还需注意 `Qt6Multimedia.dll` 对 `Qt6Network.dll` 的依赖。

Debug 构建使用带 `d` 后缀的 Qt Debug DLL，不能与 Release 运行库混用。最终发布包应在未安装 Qt 的干净 Windows 环境中验证。

构建时自动把 `assets` 复制到程序旁边。程序从自身目录读取资源，不依赖启动终端的工作目录。当前窗口显示原版 Logo，可用 Esc/F4 退出。

原素材校验：`python tools/verify_assets.py`（Linux 可用 `python3`）。自动构建记录见仓库 Actions，检查范围是当前骨架，尚不覆盖完整游戏。

A-04 最小联调通过 `final_project_qt --minimal` 启动，依次进入菜单、选择 Moon、进入冰原并击败矿工，按 Esc 返回；不带参数的正式关卡尚不可开始。
