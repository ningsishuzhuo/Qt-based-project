# 构建与运行

推荐 Qt 6.8.3、C++17、CMake 3.21+，安装 Widgets、Multimedia 和 Qt Test。工程最低支持 Qt 6.4；Linux 系统 Qt 可用于 CI 验证。Windows 推荐 Qt 6.8.3 的 MSVC 2022 64-bit 套件，安装 Visual Studio 2022 的“使用 C++ 的桌面开发”。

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

Ubuntu 24.04 / Debian 13 可安装系统开发包：

```sh
sudo apt-get update
sudo apt-get install -y cmake ninja-build qt6-base-dev qt6-multimedia-dev
```

构建时自动把 `assets` 复制到程序旁边。程序从自身目录读取资源，不依赖启动终端的工作目录。当前窗口显示原版 Logo，可用 Esc/F4 退出。


原素材校验：`python tools/verify_assets.py`（Linux 可用 `python3`）。自动构建记录见仓库 Actions，检查范围是当前骨架，尚不覆盖完整游戏。
