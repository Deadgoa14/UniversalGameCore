#pragma once
#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "GameplayTagContainer.h"
#include "Save/UGCSaveSubsystem.h"
#include "UGCUISubsystem.generated.h"

class UUGCPage;
class UUGCMenuViewModel;
class UUGCSettingsViewModel;

/** 每个本地玩家只有一个页面栈。最上层独占交互，弹窗默认选中取消。 */
UCLASS()
class UNIVERSALGAMEUI_API UUGCUISubsystem : public ULocalPlayerSubsystem
{
    GENERATED_BODY()
public:
    /** 宿主启用自动模式后跟踪本地玩家控制器和换图。
     * @param Collection UE 创建的子系统集合。
     */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    /** 由本地控制器在世界就绪时调用，初始化本世界菜单和数据订阅。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void StartUI();
    /** 清空页面栈后挂载新的根画面。
     * @param State 注册表中的基础状态标签。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void SetBaseState(FGameplayTag State);
    /** 压入页面并转移焦点，顶部已是该页面时不重复创建。
     * @param Page 对应 Widget 类的注册标签。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void PushPage(FGameplayTag Page);
    /** 只能移除根画面上方的页面。返回游戏时恢复输入与暂停状态。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    bool PopTop();
    /** 从游戏打开暂停菜单，或关闭当前暂停菜单。不会撤销外部系统施加的暂停。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void TogglePause();
    UFUNCTION(BlueprintPure, Category = "UGC")
    UUGCPage* Top() const;
    UFUNCTION(BlueprintPure, Category = "UGC")
    UUGCMenuViewModel* GetMenu() const { return Menu; }
    /** 仅在内容改变时更新 HUD。
     * @param Text 已本地化的提示文本。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void SetHUDText(FText Text);
    /** 以模态方式请求玩家选择。同一时刻仅允许一个待处理决定。
     * @param Question 确认文案在 String Table 中的键。
     * @param Decision 确认时收到 true，取消时收到 false。
     */
    void ShowConfirmation(FName Question, TFunction<void(bool)> Decision);
    /** 先移除弹窗再执行回调，允许回调切换页面。
     * @param bYes 是否选择确认。
     */
    void Decide(bool bYes);
    void Refresh();
    void GoHome();
    void UpdateDevice();

private:
    /** 把进度子系统的异步结果转换为页面提示。
     * @param Index 槽位索引，-1 表示刷新列表。
     * @param Result 请求的完成状态。
     */
    UFUNCTION()
    void OnSlot(int32 Index, EUGCResult Result);
    /** 换图或销毁前解绑事件、移除控件和待处理弹窗。 */
    void Clear();
    /** 切换输入上下文并聚焦栈顶页面，游戏 HUD 保留视口焦点。 */
    void ActivateTop();
    /** 检测设备变化、设置就绪与显示模式超时。
     * @param Delta 来自核心计时器的秒数，游戏暂停时仍执行。
     */
    bool Tick(float Delta);
    UPROPERTY(Transient)
    TObjectPtr<UUGCMenuViewModel> Menu;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UUGCPage>> Stack;
    TFunction<void(bool)> Callback;
    /** 仅挂载已配置的关卡，不接管其他世界。
     * @param Delta 当前帧间隔，单位为秒。
     */
    bool AttachOnReady(float Delta);
    void DetachAutoInput();
    FTSTicker::FDelegateHandle AutoTimer;
    TWeakObjectPtr<APlayerController> AutoController;
    TWeakObjectPtr<UWorld> AutoWorld;
    UPROPERTY(Transient)
    TObjectPtr<class UInputMappingContext> PauseContext;
    UPROPERTY(Transient)
    TObjectPtr<class UEnhancedInputComponent> PauseInput;
    FTSTicker::FDelegateHandle Timer;
    bool bPausedByUI = false;
    bool bLastPad = false;
    bool bWasReady = false;
    int32 SecondsLeft = 0;
};
