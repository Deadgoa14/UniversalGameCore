#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "ViewModels/UGCSettingsViewModel.h"
#include "UGCMenuViewModel.generated.h"

class UUGCUISubsystem;
class UUGCSaveSubsystem;

/** 通用行模型。动作与字段值都来自 ViewModel，控件仅保留焦点。 */
USTRUCT(BlueprintType)
struct UNIVERSALGAMEUI_API FUGCRow
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FName ID;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText Label;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText Value;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bEnabled = true;
    /** 展示数据时保留正常对比度，跳过键盘焦点和点击处理。 */
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bReadOnly = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bAdjust = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    float Meter = -1;
};

/** 由宿主注入单个页面。回调应弱绑定，避免在切图后继续持有世界。 */
struct FUGCMenuSection
{
    FGameplayTag Route;
    bool bShowInPause = false;
    bool bShowOnMain = true;
    /** 对话样式不依赖具体剧情插件，宿主仅需提供说话者颜色与立绘。 */
    bool bDialogue = false;
    TFunction<class UTexture2D*()> Portrait;
    TFunction<FLinearColor()> HeadingColor;
    TFunction<void()> OnLeave;
    TFunction<FText()> Title;
    TFunction<void(TArray<FUGCRow>&, FText&)> Build;
    TFunction<void(FName)> Execute;
};

/** 菜单与槽位的动作模型。替换页面可以直接绑定 Rows 并转发 Invoke。 */
UCLASS(BlueprintType)
class UNIVERSALGAMEUI_API UUGCMenuViewModel : public UUGCObservable
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TArray<FUGCRow> Rows;
    /** 页面级操作独立于设置项。顺序固定为返回、恢复默认、应用。 */
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TArray<FUGCRow> FooterActions;
    /** 合并正文和底部操作区的导航索引，不分配新数组。
     * @param Index 从 0 开始的焦点位置。
     */
    const FUGCRow* Entry(int32 Index) const
    {
        if (Rows.IsValidIndex(Index))
            return &Rows[Index];
        const int32 I = Index - Rows.Num();
        return FooterActions.IsValidIndex(I) ? &FooterActions[I] : nullptr;
    }
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText Title;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText Message;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText HUD;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    int32 Tab = 0;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TObjectPtr<UUGCSettingsViewModel> Settings;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TObjectPtr<UUGCSaveSubsystem> Saves;
    UPROPERTY(Transient)
    TObjectPtr<UUGCUISubsystem> Router;
    FName Question;
    FText Status;
    int32 Slot = 0;
    TArray<FUGCMenuSection> Sections;
    /** 按当前路由重建可见行和页脚，完成后通知视图。
     * @param Route 栈顶页面的完整状态标签名。
     */
    void Populate(FName Route);
    /** 将用户动作交给当前页面或宿主扩展。
     * @param Action 行模型的稳定 ID，不能使用本地化文本。
     * @param Direction 调整方向，向前为 1，向后为 -1。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Invoke(FName Action, int32 Direction = 1);
    /** 循环切换设置页签，保留同一份未提交的数据。
     * @param Delta 相对当前页签的偏移量。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void SwitchTab(int32 Delta);
    /** 只关闭当前交互层，存在未应用草稿时先确认放弃。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Back();
    /** 按内置页签、宿主扩展的顺序构造本地化页签标题。 */
    TArray<FText> TabLabels() const;
    /** 通过变更通知更新提示，重复内容不触发二次刷新。
     * @param Text 新的 HUD 显示文本。
     */
    void UpdateHUD(FText Text) { UGC_SET_FIELD(HUD, Text); }
};
