#pragma once
#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "GameplayTagContainer.h"
#include "Styling/SlateBrush.h"
#include "UGCPage.generated.h"

class UUGCMenuViewModel;
class UNativeWidgetHost;

/** CommonUI 页面。空蓝图使用内置布局，有设计器根控件时完全交给蓝图展示。 */
UCLASS(Blueprintable)
class UNIVERSALGAMEUI_API UUGCPage : public UCommonActivatableWidget
{
    GENERATED_BODY()
public:
    UUGCPage(const FObjectInitializer& Initializer);
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FGameplayTag Route;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TObjectPtr<UUGCMenuViewModel> Model;
    UFUNCTION(BlueprintImplementableEvent, Category = "UGC")
    void OnModelChanged();
    /** 依据当前路由选择游戏或菜单输入模式以及鼠标捕获策略。 */
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    /** 存在设计器根控件时通知蓝图刷新，否则构建内置菜单和独立页脚。 */
    void Render();
    /** 判断当前控件所属状态。
     * @param Name 完整的 UI 标签名。
     */
    bool IsRoute(FName Name) const { return Route.GetTagName() == Name; }
    int32 Cursor = 0;

protected:
    /** 仅为空白 Widget Blueprint 添加原生 Slate 容器，保留项目自定义布局。 */
    virtual TSharedRef<SWidget> RebuildWidget() override;
    /** 先处理捕获、返回与页签，再把导航动作发给视图模型。
     * @param G 当前控件的屏幕几何信息。
     * @param Event 本帧的按键及修饰键状态。
     */
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& G, const FKeyEvent& Event) override;
    /** 仅在重绑定捕获期间消费鼠标按键。
     * @param G 当前页面的布局几何。
     * @param Event 鼠标点击事件。
     */
    virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override;
    virtual bool NativeOnHandleBackAction() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
    /** 跳过禁用行，页脚按一个整体参与垂直导航。
     * @param Delta 上移为 -1，下移为 1。
     */
    void MoveCursor(int32 Delta);
    UPROPERTY(Transient)
    TObjectPtr<UNativeWidgetHost> Host;
    UPROPERTY(Transient)
    FSlateBrush SpeakerBrush;
};
