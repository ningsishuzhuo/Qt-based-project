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

VS Code：安装 C/C++、CMake Tools 扩展，打开整个仓库文件夹，选择与 Qt 套件匹配的编译器。也可直接在已配置 Qt 与编译器环境的集成终端使用下方命令。编辑器扩展不能替代 Qt、CMake 和编译器安装；首次操作步骤见 [任务推进指南](archive/tasks/WORKFLOW.md#3-vs-code-可以完成开发)。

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

macOS CI 由 [qt-macos-b03.yml](../.github/workflows/qt-macos-b03.yml) 运行，使用 `macos-15-intel` 和 Qt 6.12.0（含 Multimedia）。

### 启动与素材校验

默认运行 `final_project_qt`，依次进入 Logo、主菜单、选角和冰原正式关卡。`final_project_qt --minimal` 保留单敌人联调路径，可选择 Moon 进入冰原、击败矿工并按 Esc 返回菜单。

构建时自动把 `assets` 复制到程序旁边，程序通过自身目录定位资源。素材校验使用 `python3 tools/verify_assets.py`（Windows 也可用 `python`）。当前交付验证范围见 [A-06 交付汇总](archive/reports/A06_DELIVERY_SUMMARY.md)。

Windows 构建会在各配置的 10 个测试程序输出目录旁部署对应的 Qt DLL 和 offscreen 平台插件。独立的 `missing_assets_tests` 目录只部署测试运行依赖，保留缺素材测试所需的目录状态。Windows CI 清除 Qt SDK 的 PATH 条目和 Qt/QML 路径变量后，分别运行 Debug 和 Release 的全部 CTest。

### Windows x64 正式运行包

在启用 Qt 6.12.0 MSVC 2022 x64 套件和 VS 2022 编译环境的 PowerShell 中，从仓库根目录执行：

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 2
pwsh -File tools/package_windows.ps1 -BuildDir build -Config Release -OutDir dist/FinalProjectQt-windows-x64
```

[打包脚本](../tools/package_windows.ps1) 会替换指定输出目录，复制程序与素材，执行 `windeployqt --release --compiler-runtime --add-plugin-types multimedia` 并校验关键 DLL、平台与 Multimedia 插件、字体和四首 MP3。可通过 `-WinDeployQt` 指定匹配 Qt 套件的工具路径。

[Qt build](../.github/workflows/build.yml) 的 Windows job 打包后在隔离环境校验关键文件，并使用 Windows 加载器检查 Qt DLL 和插件依赖，全程无需打开游戏窗口。验证通过后上传 `FinalProjectQt-windows-x64` Artifact。下载对应 PR 最新提交的产物，完整解压后运行其中的 `final_project_qt.exe`。正式包在另一台干净 Windows 电脑上的验收仍待执行。

### macOS 正式运行包

在仓库根目录执行，先将 `QT_PREFIX` 设置为本机 Qt 6.12.0 macOS 套件的绝对路径：

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build build-release --parallel 2
bash tools/package_macos.sh --build-dir build-release --out-dir dist/FinalProjectQt-macos --qt-prefix "$QT_PREFIX"
```

[打包脚本](../tools/package_macos.sh) 会替换输出目录，使用 `macdeployqt` 部署依赖，将素材放入 App 并建立相对链接，执行 ad hoc 签名和校验。在可用图形会话中打开 `dist/FinalProjectQt-macos/FinalProjectQt.app`。桌面实测状态见 [A-06 交付汇总](archive/reports/A06_DELIVERY_SUMMARY.md)。
