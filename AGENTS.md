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

- 升级前先退出旧版。手动运行程序时打开“游戏输入助手”面板，重复启动会唤起已运行的实例。带 --background 参数时静默启动。
- 左键单击托盘图标开启英文模式，再次单击恢复。手柄图标表示自由输入，EN 表示英文模式，感叹号表示前台切换受阻或恢复未完成。悬停可查看状态和预计恢复时间，右键打开面板。
- 面板跟随系统浅色或深色主题。用 Tab、Shift + Tab 或方向键移动焦点，按回车或空格操作。按 Esc、单击关闭按钮或切到其他应用会收起面板，程序继续在托盘运行。单击“退出”才会结束程序。高对比度模式下使用系统菜单。
- 自动恢复默认选“手动”，也可选 30 分钟、1 小时或 2 小时。开启英文模式时开始计时。中途改选其他时长会从当前时间重新计时，改选“手动”只取消计时。选择会保留到下次启动。到期后尝试恢复原布局，程序异常重启或电脑休眠不会重置截止时间。
- 切换快捷键默认关闭。手动启用后可用 Ctrl + Alt + E 全局切换，若组合键被其他程序占用则提示失败。程序不安装键盘钩子。关闭“切换通知”可隐藏切换成功的通知，错误和警告仍会提示。
- 英文模式使用美式键盘。开启期间约每 400 毫秒检查前台窗口，若布局改变则尝试切回英文。此行为作用于所有前台应用。应用可以拒绝请求，权限差异、窗口无响应或布局未安装都可能导致切换失败。
- 正常退出和会话结束时尝试恢复布局。若恢复未完成，程序停止强制英文。按面板提示检查键盘布局、窗口响应或配置目录权限，然后单击“重试恢复”或左键单击托盘图标。一次恢复超过 400 毫秒时，下一轮会优先处理尚未尝试的窗口。
- 开机自启以 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 下的 DisableInputGaming 值为准。新自启命令带 --background 参数。旧自启项不带参数，对应路径首次启动时仍静默运行，取消再启用自启即可更新。移动 EXE 前先取消自启，移至目标位置后按需重新启用。

配置保存在 `%LocalAppData%\DisableInputGaming\settings.ini`。

- Settings 节保存恢复记录。ImeDisabled 为 0 时关闭，1 时重启继续英文模式，2 时重启先尝试恢复。RestoreAt 为自动恢复的 Unix 时间戳，0 或缺省表示手动恢复，已到期或格式损坏时优先尝试恢复。SavedDefaultHex 和 SavedLayoutHex 分别记录默认布局和最初的活动布局。
- Targets 按恢复顺序记录线程、窗口和原布局。同一线程可以记录多个窗口，恢复时通过仍匹配的窗口切换一次。旧版只有 SavedLayoutHex 时使用它作为默认布局的恢复依据。新版记录损坏时保留原文件，修复后可单击“重试恢复”重新读取。
- 如果恢复时无法更新 INI，程序会尝试在同一目录创建空文件 `settings.ini.restore`。有此标记时，下次启动优先恢复，成功写回关闭状态后删除标记。如果两处都无法写入，下次启动可能重新开启英文模式，请先修复写入权限再重试。
- Preferences 节保存偏好。Minutes 为 0、30、60 或 120，Hotkey 默认为 0，Notify 默认为 1。偏好与恢复记录分开写入。

## 代码结构

| 文件 | 职责 |
| --- | --- |
| Main.cpp | 单实例、GDI+ 生命周期、配置目录和消息循环 |
| TrayIcon.cpp | 隐藏窗口、托盘图标与重试、快捷键、计时、通知、自启和退出 |
| TrayPanel.cpp | 弹出面板、原生按钮、键盘导航、多屏定位和倒计时 |
| PanelPaint.cpp | GDI+ 绘制面板、键帽、图标、焦点框和深浅色主题 |
| ImeSwitcher.cpp | 模式状态、保存与恢复、失败回滚、前台布局检查 |
| Layout.cpp | Win32 布局查询、加载、系统默认设置、限时窗口消息 |
| Settings.cpp | INI 恢复记录的读取和写入 |
| DisableInputGaming.rc | 引用 assets/app.ico 和 app.manifest |

## 回归测试

- ImeSwitching 使用临时 INI 和模拟布局接口，检查布局枚举失败、同线程多窗口、拒绝切换、异常重启、超时后继续恢复、只读和损坏配置、旧配置迁移及定时恢复。
- TrayBehavior 使用真实隐藏窗口，隔离系统托盘、输入法、快捷键和自启注册表，检查托盘重试、Explorer 重启、快捷键冲突、通知、自启、计时和退出。
- TrayWindow 在独立桌面检查实际按钮绘制、键盘导航、失焦收起、到期重试和只读刷新。无独立桌面权限或使用高对比度模式时跳过。运行 TrayTests.exe --window --preview 可在当前目录导出窗口截图。
- PanelBehavior 检查多屏定位、时长文案、按钮布局与不同缩放比例的绘制。运行 PanelTests.exe --preview 可在当前目录导出各状态的 PNG 预览。
- Win32Layouts 查询本机实际布局，向测试窗口发送布局消息，不改变系统默认布局。
- PortableBuild 检查运行库依赖和清理边界。

不要将 HKL 格式化为八位字符串后作为 KLID 传给 LoadKeyboardLayout。恢复时应先从已加载的布局列表匹配句柄。托盘状态应只读，禁止在界面刷新时重写恢复记录。
