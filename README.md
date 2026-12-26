# Universal Game Core

为 UE 5.9 单机游戏提供十个可组合的 C++ 插件。可以把组件装进已有的蓝图或 C++ 工程，也可以先打开独立示例，查看菜单、存档、输入和音频如何接入。

**[下载 Windows 安装器](https://github.com/Deadgoa14/UniversalGameCore/releases/download/v1.1.0/UniversalGameInstaller.exe)** · [安装器与说明 ZIP](https://github.com/Deadgoa14/UniversalGameCore/releases/download/v1.1.0/UniversalGameInstaller-Win64.zip) · [独立示例工程](https://github.com/Deadgoa14/UniversalGameCore/releases/download/v1.1.0/UniversalGameStarter-Source.zip) · [十个插件源码](https://github.com/Deadgoa14/UniversalGameCore/releases/download/v1.1.0/UniversalFramework-Source.zip)

## 1.1 · 守灯人示例

在起点靠近守灯人，按 **E** 交谈。选择接取「点亮灯塔」，前往蓝色水晶旁按 **E** 拾取，再回到守灯人处交付。首次提交获得 100 枚金币和一项成就。按 **P** 打开任务日志或对话历史。存档后重新进入游戏可以继续当前进度。按键已重绑定时以设置中的交互键为准。

![守灯人的分支对话](docs/preview/Keeper.png)

[对话与任务接入教程](docs/对话与任务.md) · [安装器说明](docs/安装器.md) · [已发布版本](https://github.com/Deadgoa14/UniversalGameCore/releases)

从 1.0 升级时，请先备份工程，再使用 1.1 安装器检查环境。原版文件通过校验后会备份并升级，遇到自定义同名文件时安装器会停止。单插件和 SHA-256 校验值见 [v1.1.0 发布页](https://github.com/Deadgoa14/UniversalGameCore/releases/tag/v1.1.0)。

## 安装到自己的项目

**运行环境**为 Windows x64、UE 5.9 和 .NET Framework 4.8。安装器内含插件源码和基础资产。蓝图工程也需要 C++ 工具链，安装器会为它生成最小 C++ 宿主。已验证 UE 5.9.0、MSVC 14.50.35732 和 Windows SDK 10.0.22621.0。UE 5.9.0 禁用了 MSVC 14.51，详见[工具链说明](docs/跨版本使用.md)。

1. 保存工作并关闭目标项目的编辑器。将 `.uproject` 拖到 `UniversalGameInstaller.exe` 上，或启动后点「浏览」。
2. 勾选组件。核心必选，界面默认选中，数值热更新会自动选中静态数据。勾选交互、对话或任务时自动包含游戏事件。
3. 想从主菜单进入游戏，勾选「从框架主菜单启动」。默认保留原游戏入口。需要重绑定已有操作时，可在高级选项中选择项目的游戏 IMC。
4. 点「检查环境」预览改动，再点「安装并编译」。安装器会运行项目构建脚本，请只选择可信工程。完成后打开原来的 `.uproject`。

![安装器中的项目选择、十个组件、启动菜单选项及诊断入口](docs/preview/Installer.png)

安装器会合并 `.uproject`、主模块 `Build.cs` 和项目配置，设置 Enhanced Input、声音分类、本地化和 Cook 路径。选择界面组件后还会配置 CommonUI、菜单映射和页面。重复运行可以补装，取消勾选不会移除已安装的组件。

**安装失败时**，先查看错误码。安装器遇到冲突会停止，写入或编译失败时会尝试回滚。原文件、改动清单和构建日志保存在项目的 `Saved/UniversalGameInstaller/` 下。点「导出诊断报告」，检查摘要后可[提交问题](https://github.com/Deadgoa14/UniversalGameCore/issues/new)。请勿公开完整备份或项目密钥。

[安装器操作与错误码](docs/安装器.md) · [手动接入与迁移](docs/接入与迁移.md)

## 组件与依赖

手动安装时，将所需插件及依赖解压到工程的 `Plugins/`，启用后重新编译。表中只列框架内部依赖。

| 插件 | 功能 | 依赖 |
|---|---|---|
| UniversalGameCore | 可扩展存档、设置持久化、音量、本地化、按键重绑定 | 无 |
| UniversalGameUI | CommonUI 页面栈、键鼠与手柄导航、主菜单和暂停菜单 | UniversalGameCore |
| UniversalActorPool | Actor 复用、异步加载、取消请求和分帧预热 | 无 |
| UniversalGameData | DataTable 注册、异步缓存、类型化行查询 | 无 |
| UniversalAchievements | 本地成就、账户隔离、平台进度合并 | 无 |
| UniversalHotUpdate | 签名数值更新、版本检查、缓存和回滚 | UniversalGameData |
| UniversalGameEvents | 事件总线、条件与行为、可视化节点编辑器 | UniversalGameCore |
| UniversalInteraction | 距离、优先级及交互条件 | UniversalGameEvents、UniversalGameCore |
| UniversalDialogue | 对话分支、角色资料、配音、历史 | UniversalGameEvents、UniversalGameCore |
| UniversalQuest | 多阶段目标、限时任务、奖励与持久化 | UniversalGameEvents、UniversalGameCore |

默认 UI 使用 UObject 事件、UMG、Slate 和 CommonUI。可选 MVVM 适配器另放在 `Optional/`。各插件的开发工具都在独立 Editor 模块中。

游戏自己的存档字段、声音分类归属、成就定义、Steam 应用和更新服务器由宿主配置。热更新目前支持数值数据，不包含资源包、原生代码更新或网络同步。

## 运行独立示例

解压 `UniversalGameStarter-Source.zip`，打开 `UniversalGameStarter.uproject` 并允许编译。示例已包含对应插件、地图、蓝图和配置。

![示例主菜单](docs/preview/MainMenu.png)

- 打开设置，用 Tab 或 Shift+Tab 切换页签，方向键调整选项，回车确认，Esc 返回。手柄使用方向键和 LB / RB。
- 开始游戏后按 WASD 移动，靠近发光方块后按 E 拾取，按 P 暂停。在暂停菜单保存进度，返回主菜单后读档。
- 在「游戏数据」应用签名样例，移动速度从 465 变为 620。回到主菜单可以回滚。在「成就」查看当前账户的进度。
- 在内容浏览器中打开 `/Game/UniversalGameStarter/Pool/L_PoolDemo`，运行后观察创建、复用和空闲数量。

![设置与独立页脚](docs/preview/Settings.png)

## 从哪里改

| 需求 | 入口 |
|---|---|
| 选择存档类、地图、声音分类和游戏输入上下文 | 项目设置 → 游戏 → Universal Game Core |
| 扫描源码、收集缺失键、检查翻译 | 核心设置 → 本地化 → [本地化助手](docs/本地化助手.md) |
| 更换页面、强调色、品牌名和自动挂载设置 | 项目设置 → 游戏 → Universal Game UI |
| 替换示例角色或存档字段 | 示例的 `Source/UniversalGameStarter/Public/StarterGame.h` |
| 接入对象池、静态数据、平台成就与热更新 | [扩展指南](docs/扩展指南.md) · [功能接入指南](docs/数据成就和热更新.md) |

## 从仓库开发

克隆仓库后，双击根目录的 `OpenExample.cmd` 打开示例。工作区只维护一份框架源码。

```text
UniversalGameCore/
├── Plugins/                         十个框架插件
├── Optional/                        可选 MVVM 适配器
├── Installer/                       Windows 安装器源码和测试
├── Examples/UniversalGameStarter/
│   ├── UniversalGameStarter.uproject
│   ├── Plugins/StarterPoolDemo/      仅用于演示的插件
│   ├── Content/                      地图、蓝图、音频与字符串表
│   ├── Config/                       项目配置
│   └── Source/                       示例接入代码
├── Tools/                           验证与发布脚本
└── Releases/                        本地构建生成，不随仓库克隆
```

工作区通过 `AdditionalPluginDirectories` 引用 `../../Plugins`，请勿再向示例目录复制同名插件。独立示例包已经移除外部引用，可以单独复制到其他电脑。

### 构建与验证

安装器构建需要 Python 3.11+、.NET 8 SDK 和 .NET Framework 4.8 Targeting Pack。在仓库根目录运行以下命令。UE 验证前请关闭占用项目 DLL 的编辑器。

```powershell
python Installer/build.py
python Installer/test.py --build
python Tools/export.py --installer
python Tools/check.py --archives
.\Tools\Verify.ps1 -Engine 'E:\Game\UE_5.9\Engine' -Package -Audio
```

请将引擎路径替换为本机安装目录。没有音频设备时可省略 `-Audio`。

[验收记录与已知限制](docs/验收记录.md) · [第三方资源许可](docs/第三方资源许可.md)
