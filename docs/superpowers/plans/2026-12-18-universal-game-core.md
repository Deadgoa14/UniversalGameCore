# Universal Game Core Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans or superpowers:subagent-driven-development to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 交付可运行的 UE 通用起步工程、可迁移的核心插件和可独立勾选的 Actor 对象池插件。

**Architecture:** 宿主承担一次性项目配置和玩法示例，核心插件分服务与 UI 两个 Runtime 模块，对象池插件独立编译。每一阶段都能单独验证。

**Tech Stack:** UE 5.8.2 / Win64 / C++ / 蓝图 / UMG / CommonUI / UMG Viewmodel / Enhanced Input / Localization Dashboard。

**Spec:** [设计审批稿](../specs/2026-12-18-universal-game-core-design.md)

## Global Constraints

- **尚未批准执行。** 所有复选框均指审批后工作。文档不代表已创建资产、运行测试或通过验收。
- 单机单本地玩家。项目文件限定在模板目录，公共资源按插件挂载点和前缀区分。插件启动时不写宿主项目配置。
- 遵循开闭原则。通用持久化以 USaveGame 派生的 UUGCGameSave 为约束。宿主可配置进度和偏好子类，扩展数据与自定义页面不得修改插件代码或内置资产。
- 重要类、函数、接口写 `/** ... */` 注释，蓝图节点提供中文说明与分类。公开接口不引用示例类。Shipping 不依赖编辑器模块。
- 仅示例工程默认启用两个插件。核心和对象池无相互编译、加载或资产依赖。对象池关闭测试必须排除旧 Cook 和缓存产物。
- 各阶段先建立可复现的失败用例，再实现、编译并运行对应验证。自动化写入临时测试槽，禁用覆盖玩家数据。每阶段记录变更和验证结果。当前目录没有 Git 仓库，不自动初始化或提交。

## Review Focus

| 容易遗漏的场景 | 应有结果 | 覆盖阶段 |
|---|---|---|
| 关卡切换时旧页面异步加载完成 | 不挂回旧界面，不抢焦点 | 4 |
| 暂停时试用显示模式、切换显示器 | 15 秒仍会超时，不重启到无效分辨率 | 3、5 |
| 刚改键就放弃，或绑定冲突 | 按键和导航仍可恢复，重启不残留 | 5 |
| 读入过新存档、缺失地图或重复点击 | 保留当前进度，拒绝重复操作 | 6 |
| 旧计时回调归还已借给他人的 Actor | 新借用不受影响，统计正确 | 7 |

---

## 路径与验证约定

下表用短名称指代工程相对路径。下文每个 C++ 类型的同名文件分别存放于模块 `Public/<功能>/<文件名>.h`、`Private/<功能>/<文件名>.cpp`。纯内部类型只放 Private。测试位于所属模块 `Private/Tests/<组名>Tests.cpp`，用开发自动化宏隔离。资产路径以 UE 编辑器挂载点表示。

| 名称 | 路径 |
|---|---|
| Core | `Plugins/UniversalGameCore/Source/UniversalGameCore/` |
| UI | `Plugins/UniversalGameCore/Source/UniversalGameUI/` |
| Pool | `Plugins/UniversalActorPool/Source/UniversalActorPool/` |
| Sample | `Source/UniversalGameStarter/` |
| 核心资产 | `/UniversalGameCore/` |
| 示例资产 | `/Game/UniversalGameStarter/` |
| 对象池示例 | `/UniversalActorPool/Examples/` |

审批后在项目根目录使用以下 PowerShell 命令作为验证入口。自动化组名按各阶段替换。每次检查退出码、测试数、失败条目及日志，零用例不可判通过。含设备、声音和显示的验证须在有画面的独立进程中完成。

~~~powershell
$Engine = 'E:\Game\UE_5.8\Engine'
$Project = (Resolve-Path '.\UniversalGameStarter.uproject').Path
& "$Engine\Build\BatchFiles\Build.bat" UniversalGameStarterEditor Win64 Development "-Project=$Project" -WaitMutex
$Group = 'UGC.'
& "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project '-unattended' '-nosplash' "-ExecCmds=Automation RunTests $Group" '-TestExit=Automation Test Queue Empty' '-stdout' '-FullStdOutLogOutput'
& "$Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -package -utf8output
~~~

### 1. 建立宿主与插件边界

**文件**　`UniversalGameStarter.uproject`、`Source/UniversalGameStarter{,Editor}.Target.cs`、Sample、`Plugins/UniversalGameCore/UniversalGameCore.uplugin`、`Plugins/UniversalActorPool/UniversalActorPool.uplugin`、四个模块的 Build.cs 与启动文件、`Config/Default{Engine,Game,Input}.ini`、Core 的 `Config/UGCDeveloperSettings` 及 UI 的 `Config/UGCUISettings`。

- [ ] 创建最小 C++ 工程，验证 Editor 和 Game 目标可编译。增加 `UGC.Boot.Config` 测试，未配置启动地图和必需资源时应列出缺项。
- [ ] 声明可包含内容的两个插件。Core 声明 Enhanced Input 等服务依赖，UI 单向引用 Core、CommonUI、CommonInput、UMG、ModelViewViewModel 和 GameplayTags。Pool 只用引擎基础依赖。设置页提供可替换资产软引用和明晰的缺失诊断。
- [ ] 创建示例 `Maps/L_MainMenu` 和 `Maps/L_Playground`，配置默认地图、游戏 ViewportClient、输入类、Common Input 增强输入支持和 Enhanced Input User Settings。预留输入和 UI 资产在阶段 4、5 补齐。
- [ ] 编译并执行 `UGC.Boot.`。验证启动地图、插件描述与模块依赖。用独立副本禁用对象池并重新构建，确认宿主和核心无依赖错误。

### 2. 让中英文在打包版也能切换

**文件**　核心资产 `Text/ST_UGC_UI`、`UI/Fonts/`，Core 的 `Localization/UGCLocalization`，`Config/DefaultEditor.ini`、`Config/DefaultGame.ini`、`Config/Localization/UGCore_*.ini`、`Content/Localization/UGCore/`。

**接口**　`FText GetUIText(FName Key)` 只解析 String Table 键，`bool PreviewCulture(const FString& Culture)` 只改当前会话，长期保存交给阶段 3。

- [ ] 建立 `UGC.Localization.Keys`，列出菜单、确认、冲突和异常提示等必需键，验证缺键、空译文与格式占位符不一致均能检出。
- [ ] 创建 String Table 资产和许可明确的中英文字体，配置 Dashboard 目标 `UGCore`、源语言 `en`、翻译语言 `zh-Hans`、插件与示例收集目录、排除目录和资源加载路径。配置打包文化列表和包含中文的 EFIGSCJK 数据。
- [ ] 运行 Dashboard 的 Gather、Export、Import、Compile，核对 manifest 和 PO 中有插件表的键，生成 locres。将可重跑的步骤及翻译源一并纳入交付。
- [ ] 执行 `UGC.Localization.`。验证两个文化下的文字、缺失文化回退、格式化参数。阶段 8 重跑收集，用打包程序验证字体与热切换。

### 3. 泛型存储、用户偏好、显示模式和音频

#### 3.1 通用存储

**文件**　Core 的 `Persistence/UGCGameSave`、`Public/Persistence/UGCSaveStore.h`、`Persistence/UGCSaveResult`、`Save/UGCProgressSave`、`Settings/UGCPreferencesSave`、`Config/UGCDeveloperSettings`。

**接口**　`TUGCSaveStore<TBase>` 约束为 UUGCGameSave 派生类型。公开 `TBase* Create(TSubclassOf<TBase> DataClass)`、`LoadAsync`、`SaveAsync`。异步操作接收槽名、用户索引、配置类型或待存实例，回调携带请求标识、结果码与类型化对象。反射边界采用非模板 UCLASS 和 UFUNCTION。子系统的公开 C++ 模板在头文件定义，蓝图版用匹配的 TSubclassOf 和 DeterminesOutputType。

- [ ] 先写 `UGC.Persistence.` 用例。用不同进度子类、偏好子类和蓝图子类验证类型匹配、错误类别、派生字段保留、异步期间 GC、旧请求和版本迁移失败。
- [ ] 实现进度和偏好两种存储实例，共用引擎异步 SaveGame 接口。新增 ProgressSaveClass 和 PreferencesSaveClass 配置项，校验抽象类和不可加载类。区分空槽、损坏、类型不兼容、版本过新和 I/O 失败，失败不自动新建覆盖。
- [ ] 由具体子系统用 UPROPERTY 和 TObjectPtr 保持对象存活。加载候选通过类型、版本和业务校验后方可接受。旧类迁移和字段升级分开处理。执行 `UGC.Persistence.`，确认类型错误不会改写磁盘或当前对象。

#### 3.2 设置与音频

**文件**　Core 的 `Settings/UGCSettingsSubsystem`、`Settings/UGCPreferencesSave`、`Settings/UGCSettingsTypes`、`Audio/UGCAudioSubsystem`，核心资产 `Audio/SC_UGC_{Master,SFX,BGM}`、`Audio/SM_UGC_User`，示例资产 `Audio/`。

**接口**　`FUGCSettingsSnapshot GetAppliedSettings() const`、`void PreviewSettings(const FUGCSettingsSnapshot& Draft)`、`bool BeginVideoPreview(FIntPoint Size, EWindowMode::Type Mode)`、`void FinishVideoPreview(bool bKeep)`、`void RestorePreview()`、`void CommitSettings(const FUGCSettingsSnapshot& Draft)`。完成事件按分项返回成功、失败原因或未验证状态。

- [ ] 创建 `UGC.Settings.` 用例，覆盖首次运行、损坏偏好、音量越界、失效分辨率、超时、取消及写入失败。音频断言 Master 0.5、SFX 0.4 得 0.2，BGM 0.8 得 0.4。
- [ ] 用 `TUGCSaveStore<UUGCPreferencesSave>` 加载版本化 `UGC_Preferences` 记录，保存文化、三路 0–1 音量和动态模糊。分辨率与模式仅用 UGameUserSettings。开启动态模糊恢复项目值，关闭时明确禁用。
- [ ] 提供 `const T* GetPreferences<T>() const`、`T* GetPreferencesDraft<T>()` 与蓝图等价节点。快照仅描述内置选项，提交时合并到实际子类草稿。取消丢弃草稿，恢复默认按配置子类重新创建。发布预览、回滚和应用事件，支持晚注册获取当前值。
- [ ] 通过系统支持列表构建窗口和全屏候选。试用时用 ApplyResolutionSettings，按真实时间计时。确认后 ConfirmVideoMode 和 SaveSettings，拒绝或超时用 RevertVideoMode 后再次应用。确认前不调用会自动保存的 ApplySettings。无边框取桌面尺寸。
- [ ] 设置 Sound Class 父子关系和唯一 Sound Mix，父级增益不在子级重复相乘。音频设备就绪及换图后重用已应用值。提供有授权的示例音乐和音效。
- [ ] 运行 `UGC.Settings.` 并在独立进程试听静音、分轨、取消、重启及切图。记录本机实际支持的窗口模式。

### 4. UI 状态、导航和确认弹窗

**文件**　UI 的 `Routing/UGCUISubsystem`、`Routing/UGCWidgetRegistry`、`Widgets/UGCRootLayout`、`ViewModels/UGCMenuViewModel`，核心资产 `UI/WBP_UGC_{Root,MainMenu,HUD,Pause,Confirm}`、`UI/Styles/`、`Input/UI/`、`Defaults/DA_UGC_WidgetRegistry`。

**接口**　LocalPlayer 级 `void SetBaseState(FGameplayTag State)`、`void PushPage(FGameplayTag Page)`、`bool PopTop()`、`void ShowConfirmation(FText Message, FUGCOnDecision Decision)`。页面激活时提供默认焦点，关闭时返回一次结果。

- [ ] 建立 `UGC.UI.` 测试，覆盖重复打开、失效类、关闭弹窗、焦点目标已删除、切图后过期回调。
- [ ] 用 CommonActivatableWidget 和页面、弹窗栈实现注册表挂载。层级顺序为基础画面、页面、模态弹窗。处理地图变化、失效请求和玩家销毁。
- [ ] 配置确认、返回、导航、页签与设备提示。接入 Start Game、暂停、继续、返回主菜单和 Quit Game，退出默认聚焦取消。保存或读档正在进行时阻止重复跳转。
- [ ] 执行 `UGC.UI.`。用鼠标、仅键盘、仅手柄走完菜单。检查弹窗输入不穿透、返回后焦点与鼠标恢复、取消退出留在原页、确认退出只在独立进程验证。

### 5. SettingsViewModel、绑定与改键

**文件**　UI 的 `ViewModels/UGCSettingsViewModel`、`ViewModels/UGCBindingRowViewModel`，Core 的 `Input/UGCRebindService`、`Input/UGCInputUserSettings`，核心资产 `UI/Settings/WBP_UGC_{Settings,Language,Rebinding,Volume,Graphic,KeyCapture}`，示例资产 `Input/IMC_Gameplay` 和对应 Input Actions。

**接口**　`UUGCSettingsViewModel` 暴露 `BeginEdit()`、`Apply()`、`Cancel()`、`ResetToDefaults()` 与 `SetMasterVolume(float Value)` 等 setter。改键使用 `FUGCBindingEdit` 记录 Mapping Name、设备、槽位、目标键。服务公开 `ValidateBindings` 和 `CommitBindings`，返回错误对应的动作和原因。

- [ ] 编写 `UGC.MVVM.`、`UGC.Input.`，断言相同值不重复通知、变更会更新脏标记、恢复默认可取消、重复键和保留键不可提交、设备间不误报。
- [ ] 初始化 FieldNotify 字段和派生状态。绑定四个页签到同一 ViewModel。切换语言同步刷新已显示的选项和提示。分辨率列表变化时重新计算 ResolutionIndex。控件不直接读写存档、音频或配置。
- [ ] 增加项目设置页签注册入口，按稳定 ID、显示文本、顺序和页面类接入。用 Sample 的 `Settings/StarterPreferences` 和示例资产 `UI/Settings/` 实现可选镜头灵敏度页面及独立 ViewModel。验证默认四个页签无需修改，额外页签可拔除，灵敏度在取消、重置、保存重启和角色重生后正确生效。
- [ ] 为示例移动、交互和暂停动作注册可映射配置，保留独立菜单输入。通过 GetActiveKeyProfile 读取键位，捕获阶段支持取消和设备过滤，草稿仅在确认后写入。支持单项重置、全部重置和冲突定位。
- [ ] 全量校验后进入阶段 3 的显示试用流程。通过后才用 MapPlayerKey 等接口修改配置，重建映射并 AsyncSaveSettings。模板通过用户设置子类的 OnAsyncSaveComplete 反馈结果。记录已有项目自定义子类的接入方法。失败保留可重试状态，禁止重复提交。
- [ ] 执行上述两组测试，在暂停菜单手动等待 15 秒回退，验证取消预览、放弃改键和应用后重启。验证用手柄改键后仍可退出捕获框。

### 6. 存档与可玩的最小示例

**文件**　Core 的 `Save/UGCSaveSubsystem`、`Save/UGCProgressSave`、`Save/UGCSaveParticipant`，UI 的 `ViewModels/UGCSlotsViewModel` 和核心资产 `UI/Save/WBP_UGC_{Slots,SlotRow}`，Sample 的 `Save/StarterSaveGame`、`Gameplay/StarterProgress` 和示例资产 `Maps/L_Playground`、`Gameplay/`。

**接口**　`void RefreshSlots()` 通过事件返回列表，`bool RequestSave(int32 SlotIndex)`、`bool RequestLoad(int32 SlotIndex)` 返回请求是否受理。完成事件携带槽号和结果。`T* GetProgress<T>()` 和蓝图等价节点提供类型化访问。扩展接口 `bool CaptureProgress(UUGCProgressSave* Target)` 与 `bool RestoreProgress(const UUGCProgressSave* Source)` 可在蓝图实现。

- [ ] 建立 `UGC.Save.` 临时槽用例，覆盖空槽、正常读写、损坏、未来版本、地图不存在、连续点击和退出中异步完成。存档操作前后比对偏好与按键数据。
- [ ] 使用 `TUGCSaveStore<UUGCProgressSave>`，按配置创建 UStarterSaveGame。列表预览对象不得替换当前进度。验证 C++ 和蓝图自定义字段往返、类型不匹配返回空和跨关卡恢复。
- [ ] 定义版本 1 的头信息和扩展载荷，槽名 `UGC_Progress_01` 至 `03`，数量可配置。异步刷新和读写串行化。迁移入口拒绝未支持版本，读档仅允许已配置且可加载的地图。切图后按请求标识恢复一次，超时或失败给出返回主菜单选项。
- [ ] 创建可移动角色、交互拾取物、位置与拾取记录。主菜单只允许读取，暂停菜单允许保存。覆盖和替换进行中进度需确认，明确显示空槽、错误、时间和游玩时长。
- [ ] 执行 `UGC.Save.`。移动并拾取后存档，重启后先改语言和音量，再读旧档。核对位置、拾取物和当前设置。验证 Start Game 不覆盖现有存档。

### 7. 可独立勾选的对象池

**文件**　Pool 的 `Pooling/UAPWorldSubsystem`、`Pooling/UAPPoolable`、`Pooling/UAPLease`、`Pooling/UAPPoolSettings` 及对象池示例 `L_PoolDemo`、`BP_PooledProjectile`、`BP_PooledEffect`、`BP_PooledDamageNumber`。

**接口**　`int32 Prewarm(TSubclassOf<AActor> Class, int32 Count)`、`FUAPLease Acquire(TSubclassOf<AActor> Class, const FTransform& Transform)`、`bool Release(const FUAPLease& Lease)`、`FUAPPoolStats GetStats(TSubclassOf<AActor> Class) const`、`void ClearIdle()`。凭证含弱 Actor 引用和代次。接口回调 OnPoolAcquire、OnPoolRelease 供蓝图重置自定义状态。

- [ ] 建立 `UAP.Pool.` 测试，使用上限 32 的测试类，验证第 33 次并发申请失败、重复归还、旧凭证、跨世界、对象外部销毁和换图清理。
- [ ] 实现按 World 和类管理、惰性创建、预热、容量上限、借用代次验证和统计。归还先阻断旧回调，再清理组件、计时器和交互状态。再次借出时明确恢复该类所需的运动、碰撞、显示和 Tick。
- [ ] 三种示例分别验证弹道和命中、粒子重播、伤害数字重置。所有测试资产留在池插件，主工程不加载演示地图。
- [ ] 执行 `UAP.Pool.`。每种示例预热 32 个并执行 100 轮各 32 次借还，断言每类新建数保持 32，最终活跃数为 0、空闲数为 32，期间无额外销毁。记录统计，不预设帧率收益。

### 8. 集成、打包和交付

**文件**　`README.md`、`docs/接入与迁移.md`、`docs/扩展指南.md`、`docs/验收记录.md`、`docs/第三方资源许可.md` 及模板内最终版配置、翻译和测试清单。

- [ ] 先检查常见漏项，包含仅软引用的页面、输入映射、字体、Sound Mix、翻译资源和地图。配置可追踪的资源引用或显式 Cook 规则。检查插件资产不反向引用示例目录。
- [ ] 重跑 Dashboard 和全部 `UGC.`、`UAP.` 自动化。用全新输出目录执行 Win64 Development 打包，分别验证对象池开启和从副本移除后的主菜单、设置、存读档与退出。
- [ ] 在干净宿主中仅复制对象池，验证蓝图节点、借还和示例。另在无池的干净宿主中按文档合并核心配置，接入自有地图和一个替代控件，验证本地化与设置。用配置差异检查无静默改写。
- [ ] 按公开快速入门文档，在宿主新增一个进度字段和一项自定义偏好，覆盖 C++ 与纯蓝图接入。验证保存重启、回滚、恢复默认和错类保护，比较接入前后插件 Source、Content、Config 与描述文件哈希，必须无变化。
- [ ] 在打包程序完成键鼠、手柄、设备热切换、中英切换、真实显示模式回滚、三路音量、重启读档。缺实机或显示模式时记录未验证项及替代验证的边界。
- [ ] 交付模板源码工程和两个独立插件目录，说明复制、编译、启停、扩展存档、新增语言、注册页面、增加按键及实现池化对象。附测试环境、命令、结果、日志位置和已知限制。排除本地缓存、个人设置和测试存档。
