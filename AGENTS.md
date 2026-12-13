# DisableInputGaming 项目说明

这是一个 Windows x64 托盘工具，使用 C++17、原生 Win32 和 GDI+。新增和修改的项目文档及代码注释使用中文。

## 构建与发布

构建需要 Visual Studio 2022 的“使用 C++ 的桌面开发”工作负载、Windows SDK 和 CMake 3.20 或更高版本。

在项目根目录运行以下命令。

```powershell
.\build.ps1
```

也可双击 `build.bat`。脚本默认生成 Release 版，运行 CTest，向 dist 下的版本目录复制单个 EXE，并生成仅包含 EXE 的 ZIP 和 SHA256 文件。使用 -SkipZip 跳过压缩。-Clean 会删除项目根目录下的 build 和 dist，请勿将个人文件放入这些目录。自定义输出路径时不支持自动清理。

手动构建及测试可运行以下命令。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

发布文件为 `build\Release\DisableInputGaming.exe`，使用 /MT 静态链接 MSVC 运行库。应用图标和清单由资源编译器嵌入，运行时只需 EXE 和 Windows 系统组件。无需安装 MFC、.NET 或单独的 VC++ 运行库。

## 使用与配置

- 启动前先退出旧版。应用通过命名互斥对象限制单实例。
- 左键单击托盘图标开启英文模式，再次单击恢复。右键菜单提供切换、开机自启和退出功能。
- 英文模式使用美式键盘。开启期间约每 400 毫秒检查前台窗口，若布局改变则尝试切回英文。此行为作用于所有前台应用。应用可以拒绝请求，权限差异、窗口无响应或布局未安装都可能导致切换失败。程序不拦截系统快捷键。
- 正常退出和会话结束时尝试恢复布局。若出现恢复失败提示，检查原布局是否已安装、窗口是否响应，以及配置目录是否可写。退出后可在下次启动时重试。
- 配置保存在 `%LocalAppData%\DisableInputGaming\settings.ini`。ImeDisabled 为 0 时关闭，1 时重启继续英文模式，2 时重启先尝试恢复。SavedDefaultHex 和 SavedLayoutHex 分别记录默认布局和最初的活动布局。Targets 记录参与切换的线程、窗口和原布局，仅对仍匹配的窗口恢复。旧版只有 SavedLayoutHex 时使用它作为默认布局的恢复依据。
- 开机自启以 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 下的 DisableInputGaming 值为准。移动 EXE 前先取消自启，移至目标位置后按需重新启用。

## 代码结构

| 文件 | 职责 |
| --- | --- |
| Main.cpp | 单实例、GDI+ 生命周期、配置目录和消息循环 |
| TrayIcon.cpp | 隐藏窗口、托盘图标与重试、菜单、通知、自启和退出 |
| ImeSwitcher.cpp | 模式状态、保存与恢复、失败回滚、前台布局检查 |
| Layout.cpp | Win32 布局查询、加载、系统默认设置、限时窗口消息 |
| Settings.cpp | INI 恢复记录的读取和写入 |
| DisableInputGaming.rc | 引用 assets/app.ico 和 app.manifest |

## 回归测试

- ImeSwitching 使用临时 INI 和模拟布局接口，检查不同默认布局、多个窗口、拒绝切换、异常重启、恢复重试和旧配置迁移。
- TrayBehavior 使用真实隐藏窗口，隔离系统托盘、输入法和注册表，检查托盘重试、Explorer 重启、通知、自启和退出。
- Win32Layouts 查询本机实际布局，向测试窗口发送布局消息，不改变系统默认布局。
- PortableBuild 检查运行库依赖和清理边界。

不要将 HKL 格式化为八位字符串后作为 KLID 传给 LoadKeyboardLayout。恢复时应先从已加载的布局列表匹配句柄。托盘状态应只读，禁止在界面刷新时重写恢复记录。
