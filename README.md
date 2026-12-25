# Universal Game Starter

UE 5.9.0 · Windows x64 · 单机单本地玩家 · C++ 与蓝图

## 选择下载内容

| 用途 | 发布文件 | 安装方式 |
|---|---|---|
| 在新游戏中使用框架 | `UniversalFramework-Source.zip` | 解压到 C++ 工程根目录，按需启用 Plugins 下的插件并编译 |
| 只用一个功能 | 同名插件 ZIP | 解压到项目的 Plugins 目录。UI 还需要 Core，HotUpdate 还需要 GameData |
| 学习完整接线 | `UniversalGameStarter-Source.zip` | 解压后进入 UniversalGameStarter，打开工程。已含对应插件源码、配置和资产 |
| 直接试玩 | `UniversalGameStarter-Win64.zip` | 解压后启动 UniversalGameStarter.exe |

## 工程和插件在哪里

**开发工作区**可从根目录双击 `OpenExample.cmd`。独立示例包请直接打开 `UniversalGameStarter.uproject`。项目需要 MSVC 编译工具，参见[工具链说明](docs/跨版本使用.md)。

```text
UniversalGameCore/
├── OpenExample.cmd
├── Plugins/                            六个框架插件的源码
├── Optional/                           单独的 MVVM 适配器
├── Examples/UniversalGameStarter/
│   ├── UniversalGameStarter.uproject   示例入口
│   ├── Plugins/StarterPoolDemo/         演示专用插件
│   ├── Content/                        地图、材质、蓝图和字符串表
│   ├── Source/                         示例玩法与接入代码
│   ├── Config/                         项目配置
│   └── Tools/                          资产生成脚本
├── Tools/                              编译验证与导出脚本
└── Releases/                           可分发压缩包
```

示例工程用 `AdditionalPluginDirectories` 指向 `../../Plugins`。从 .uproject 所在目录向上两级即可找到这份共享源码。修改根目录的插件后重新编译，示例直接使用这些修改。不要再把同名插件复制到示例内。

**独立示例包**已把六个插件和 StarterPoolDemo 放在同一个 `UniversalGameStarter/Plugins` 中，并去掉外部目录引用。想单独复制工程到另一台电脑，请用 `UniversalGameStarter-Source.zip`。下文的 Source、Content、Config 相对示例工程。

只验证 UE 5.9.0 默认版。使用其他版本需要目标引擎工具链重新编译，源码兼容性仍受 UE API 变化影响。5.7 和 5.8 SourceKit 为历史版本。见[跨版本使用](docs/跨版本使用.md)。

![主菜单](docs/preview/MainMenu.png)

## 本地化助手

[本地化工具使用说明](docs/本地化助手.md) · 打开「项目设置 → 游戏 → 通用游戏核心 → 本地化」。默认在 PIE 中收集缺失键。点击「本地化助手」可扫描源码、批量补键并检查翻译。所有开发工具均在独立的 Editor 模块内。

## 数据与玩法示例

[数据表、成就、热更新与异步对象池接入指南](docs/数据成就和热更新.md)

- 在「游戏数据」中校验并应用随包提供的签名更新，移动速度从 465 变为 620，回到主菜单可回退。
- 在「成就」里查看当前账户的四项进度。默认使用本地记录。Steam 接入需要真实的后台定义与登录环境。
- 数据表位于 `Content/UniversalGameStarter/Data`，默认对象池每帧最多处理 4 个异步创建请求。网络同步尚未实现。

## 第一次运行

- **体验版**　解压 Win64 包，保留目录结构，双击顶层 `UniversalGameStarter.exe`。开发版用于试玩和验证。
- **新项目**　复制整个源码包。安装 UE 5.9 与该版本支持的 MSVC、Windows SDK。双击 `UniversalGameStarter.uproject`，首次使用源码包时允许编译模块。也可以在项目根目录用 PowerShell 运行下面的构建命令。
- **已有项目**　按[接入与迁移](docs/接入与迁移.md)复制需要的插件。对象池可单独使用。

~~~powershell
$Engine = 'E:\Game\UE_5.9\Engine'
$Project = (Resolve-Path .\UniversalGameStarter.uproject).Path
& "$Engine\Build\BatchFiles\Build.bat" UniversalGameStarterEditor Win64 Development "-Project=$Project" -WaitMutex
~~~

## 试一圈

1. 主菜单打开设置，用 Tab 或 Shift+Tab 切换页签。方向键选择，左右调整，回车确认，Esc 返回。手柄使用方向键、上下文中的确认和返回面键以及 LB / RB。
2. 选“开始游戏”，按 WASD 移动。靠近发光方块后按 E 拾取，按 P 暂停。手柄默认用方向键移动、左侧面键拾取、菜单键暂停。鼠标横移旋转镜头。
3. 在暂停菜单的“读取与保存”中切换槽号，保存进度。退回主菜单后读取。主菜单不保存，覆盖已有档案需要确认。
4. 对象池演示位于 `/Game/UniversalGameStarter/Pool/L_PoolDemo`。在示例工程的内容浏览器中打开该地图并在独立游戏或 PIE 运行，观察创建数、复用数与空闲数。

“返回”在设置页左下方，“恢复默认”和“应用”在右下方。上下键在设置项与底部操作区之间移动，左右键切换底部按钮。更改音效音量会播放预览。保存成功后可直接返回主菜单，移动或拾取后再次离开会提醒未保存进度。主菜单的退出确认始终保留。

![设置界面](docs/preview/Settings.png)

## 从哪里改

| 需求 | 入口 |
|---|---|
| 选择进度类、偏好类、地图、输入上下文 | 项目设置 → 游戏 → Universal Game Core |
| 更换页面、强调色、品牌名，增加设置页签 | 项目设置 → 游戏 → Universal Game UI |
| 修改界面文本 | `/Game/UniversalGameStarter/Framework/Text/ST_UGC_UI` 与 Localization Dashboard 的 UGCore 目标 |
| 替换演示角色或存档字段 | `Source/UniversalGameStarter/Public/StarterGame.h` |
| 勾选池插件 | 编辑 → 插件 → Universal Actor Pool，按提示重启 |
| 加入池化对象 | 实现 UAPPoolable 接口，使用 UAPWorldSubsystem |
| 查看可复制的调用方式 | [扩展指南](docs/扩展指南.md) |
| 检查已测功能、已知限制 | [验收记录](docs/验收记录.md) · [资源许可](docs/第三方资源许可.md) |
| 静态数据、成就、热更新和网络同步 | [扩展提案](docs/扩展方案-静态数据与平台功能.md) |

其他插件的 C++ 代码在同名 Plugins 子目录，示例集成在 Source/UniversalGameStarter/Private/StarterFeatures.cpp。项目资产集中在 `/Game/UniversalGameStarter`，框架插件只包含描述文件和 Source，演示角色及测试在示例专用的 StarterPoolDemo 插件中。模板不依赖自动生成的本地缓存。资源已生成，正常使用无需执行 Tools 下的资产生成脚本。

## 复验

关闭占用本项目 DLL 的编辑器后，在开发工作区根目录或解压后的示例工程根目录执行 `./Tools/Verify.ps1 -Engine 'E:\Game\UE_5.9\Engine'`。增加 `-Package` 会重新构建 Windows Development 包并在打包程序中测试。测试使用独立 UserDir。Python 3 运行 `python Tools/check.py` 可快速检查分发文件。

默认使用普通 UObject、事件委托和 UMG/Slate。CommonUI 负责输入和焦点。可选的 UMG Viewmodel 适配器在开发工作区的 `Optional/UniversalGameMVVM`，也可单独下载，默认不参与编译。升级引擎时请重新检查蓝图绑定、用户设置和 Cook。

在有音频设备的机器上加 `-Audio`，可以读取混音后的声音分类增益。未启用该开关时使用无声模式。核心、界面和对象池的项目设置使用编辑器当前语言，提供英文和简体中文。插件在编辑器启动时注册这些文案，无需把项目设置翻译加入游戏的 String Table。
