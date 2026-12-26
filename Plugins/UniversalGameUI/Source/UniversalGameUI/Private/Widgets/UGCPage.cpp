#include "Widgets/UGCPage.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "Routing/UGCUISubsystem.h"
#include "Routing/UGCUISettings.h"
#include "Localization/UGCText.h"
#include "CommonInputSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/NativeWidgetHost.h"
#include "Engine/LocalPlayer.h"
#include "Input/UIActionBindingHandle.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Engine/Texture2D.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"

namespace
{
    /** CommonUI 在切换到手柄时会重新定位虚拟指针。忽略该悬停事件，保留方向键选中项。
     * @param Page 目标页面的弱引用，页面已释放时跳过。
     * @param Index 可交互菜单项或页脚按钮的索引。
     */
    void SelectHoveredEntry(TWeakObjectPtr<UUGCPage> Page, int32 Index)
    {
        auto* Widget = Page.Get();
        if (!Widget || !Widget->Model || Widget->Model->Router->Top() != Widget)
            return;
        const auto* Input = UCommonInputSubsystem::Get(Widget->GetOwningLocalPlayer());
        if (!Input || Input->GetCurrentInputType() != ECommonInputType::Gamepad)
            Widget->Cursor = Index;
    }

    const FLinearColor Ink(.006f,.014f,.024f);
    const FLinearColor White(.88f,.94f,.98f);
    const FLinearColor Muted(.38f,.50f,.56f);
    const FSlateBrush* Solid(){return FCoreStyle::Get().GetBrush("WhiteBrush");}
    TSharedRef<STextBlock> Label(FText Text,float Size,FLinearColor Color,bool Bold=false)
    {
        return SNew(STextBlock).Text(Text).Font(FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Size)).ColorAndOpacity(Color);
    }

    /** 等高线封面由 Slate 绘制，分辨率变化时无贴图拉伸。 */
    class SContourField : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SContourField){} SLATE_END_ARGS()
        void Construct(const FArguments& Args){}
        virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(1600,900);}
        virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
        {
            const auto Accent=GetDefault<UUGCUISettings>()->Accent;
            auto Line=[&](TArray<FVector2f> Points,float Alpha,float Width)
            {
                FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),MoveTemp(Points),ESlateDrawEffect::None,Accent.CopyWithNewOpacity(Alpha),true,Width);
            };
            for (int32 J=0;J<56;++J)
            {
                TArray<FVector2f> P;
                for (int32 I=0;I<=180;++I)
                {
                    float A=I*PI/90.f;
                    float R=(70+J*8.8f)*(1+.13f*FMath::Sin(3*A+J*.034f)+.06f*FMath::Cos(5*A-J*.034f));
                    P.Emplace(1120+R*FMath::Cos(A)+42*FMath::Sin(J*.07f),435+R*.81f*FMath::Sin(A)-R*.29f*FMath::Cos(A));
                }
                Line(MoveTemp(P),(.76f-J*.0129f)*(J%5==0?1.f:.6f),J%5==0?1.7f:1.f);
            }
            Line({{1101,435},{1139,435}},1.f,2);
            Line({{1120,416},{1120,454}},1.f,2);
            return Layer;
        }
    };
}

UUGCPage::UUGCPage(const FObjectInitializer& Init):Super(Init)
{
    SetIsFocusable(true);
    bIsBackHandler=true;
}

/** 仅为空白 Widget Blueprint 添加原生 Slate 容器，保留项目自定义布局。 */
TSharedRef<SWidget> UUGCPage::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        Host=WidgetTree->ConstructWidget<UNativeWidgetHost>();
        WidgetTree->RootWidget=Host;
    }
    return Super::RebuildWidget();
}

/** 依据当前路由选择游戏或菜单输入模式以及鼠标捕获策略。 */
TOptional<FUIInputConfig> UUGCPage::GetDesiredInputConfig() const
{
    if (IsRoute("UI.State.Playing")) return FUIInputConfig(ECommonInputMode::Game,EMouseCaptureMode::CapturePermanently);
    return FUIInputConfig(ECommonInputMode::Menu,EMouseCaptureMode::NoCapture,false);
}

UWidget* UUGCPage::NativeGetDesiredFocusTarget() const
{
    if (IsRoute("UI.State.Playing")) return nullptr;
    if (Host) return const_cast<UUGCPage*>(this);
    return Super::NativeGetDesiredFocusTarget();
}

bool UUGCPage::NativeOnHandleBackAction()
{
    if (!Model || Model->Router->Top()!=this) return false;
    if (IsRoute("UI.State.Playing")) Model->Router->TogglePause();
    else Model->Back();
    return true;
}

/** 跳过禁用行，页脚按一个整体参与垂直导航。
 * @param Delta 上移为 -1，下移为 1。
 */
void UUGCPage::MoveCursor(int32 Delta)
{
    // 上下移动把底部操作区视为一行。进入时优先落在可用的“应用”上。
    const int32 Count=Model->Rows.Num() + (Model->FooterActions.IsEmpty()?0:1);
    int32 Next=FMath::Min(Cursor,Model->Rows.Num());
    for (int32 I=0;I<Count;++I)
    {
        Next=(Next+Count+Delta)%Count;
        if (Next==Model->Rows.Num())
        {
            if (Model->FooterActions[0].bEnabled)
            {
                Cursor=Next+(Model->FooterActions.Last().bEnabled?Model->FooterActions.Num()-1:0);
                return;
            }
        }
        else if (Model->Rows[Next].bEnabled) { Cursor=Next; return; }
    }
}

/** 先处理捕获、返回与页签，再把导航动作发给视图模型。
 * @param G 当前控件的屏幕几何信息。
 * @param Event 本帧的按键及修饰键状态。
 */
FReply UUGCPage::NativeOnPreviewKeyDown(const FGeometry& G,const FKeyEvent& Event)
{
    if (IsRoute("UI.State.Playing")) return FReply::Unhandled();
    if (!Model || !Host || Model->Router->Top()!=this) return Super::NativeOnPreviewKeyDown(G,Event);
    FKey K=Event.GetKey();
    if (Model->Settings->CaptureIndex>=0)
    {
        Model->Settings->Capture(K);
        Model->Router->Refresh();
    }
    else if (K==EKeys::Down || K==EKeys::Gamepad_DPad_Down || K==EKeys::Gamepad_LeftStick_Down) MoveCursor(1);
    else if (K==EKeys::Up || K==EKeys::Gamepad_DPad_Up || K==EKeys::Gamepad_LeftStick_Up) MoveCursor(-1);
    else if (K==EKeys::Escape || K==EKeys::Gamepad_FaceButton_Right) Model->Back();
    else if (K==EKeys::Tab || K==EKeys::Gamepad_RightShoulder || K==EKeys::Gamepad_LeftShoulder || K==EKeys::PageUp)
        Model->SwitchTab((Event.IsShiftDown() || K==EKeys::Gamepad_LeftShoulder || K==EKeys::PageUp)?-1:1);
    else if (const auto* Entry=Model->Entry(Cursor); Entry && Entry->bEnabled)
    {
        const auto Row=*Entry;
        const bool Left=K==EKeys::Left || K==EKeys::Gamepad_DPad_Left || K==EKeys::Gamepad_LeftStick_Left;
        const bool Right=K==EKeys::Right || K==EKeys::Gamepad_DPad_Right || K==EKeys::Gamepad_LeftStick_Right;
        if ((K==EKeys::Enter || K==EKeys::SpaceBar || K==EKeys::Gamepad_FaceButton_Bottom) && !Event.IsRepeat())
            Model->Invoke(Row.ID);
        else if (Cursor>=Model->Rows.Num() && (Left || Right))
        {
            const int32 N=Model->FooterActions.Num();
            int32 I=Cursor-Model->Rows.Num();
            for (int32 Attempt=0;Attempt<N;++Attempt)
            {
                I=(I+N+(Left?-1:1))%N;
                if (Model->FooterActions[I].bEnabled) {Cursor=Model->Rows.Num()+I;break;}
            }
        }
        else if (Row.bAdjust && (Left || Right))
            Model->Invoke(Row.ID,Left?-1:1);
    }
    return FReply::Handled();
}

/** 仅在重绑定捕获期间消费鼠标按键。
 * @param G 当前页面的布局几何。
 * @param Event 鼠标点击事件。
 */
FReply UUGCPage::NativeOnPreviewMouseButtonDown(const FGeometry& G,const FPointerEvent& Event)
{
    if (Model && Model->Settings->CaptureIndex>=0)
    {
        Model->Settings->Capture(Event.GetEffectingButton());
        Model->Router->Refresh();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewMouseButtonDown(G,Event);
}

/** 存在设计器根控件时通知蓝图刷新，否则构建内置菜单和独立页脚。 */
void UUGCPage::Render()
{
    OnModelChanged();
    if (!Host || !Model) return;
    const bool Home=IsRoute("UI.State.MainMenu"), Settings=IsRoute("UI.Page.Settings");
    const bool Modal=IsRoute("UI.Modal.Confirm"), Game=IsRoute("UI.State.Playing");
    const auto* Style=GetDefault<UUGCUISettings>();
    const auto Accent=Style->Accent;
    const TWeakObjectPtr<UUGCPage> Weak(this);
    auto* Common=GetOwningLocalPlayer()->GetSubsystem<UCommonInputSubsystem>();
    bool Pad=Common && Common->GetCurrentInputType()==ECommonInputType::Gamepad;
    TSharedRef<SOverlay> Canvas=SNew(SOverlay);
    const auto* Section=Model->Sections.FindByPredicate([this](const FUGCMenuSection& S){return Route==S.Route;});
    const bool Conversation=Section && Section->bDialogue;
    if (Home) Canvas->AddSlot()[SNew(SContourField)];
    auto Body=SNew(SVerticalBox);
    if (Game)
    {
        Canvas->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,50)
        [SNew(SBorder).BorderImage(Solid()).BorderBackgroundColor(Ink.CopyWithNewOpacity(.9f)).Padding(FMargin(28,14))
        [Label(Model->HUD,18,White)]];
    }
    else
    {
        if (Conversation)
        {
            const auto Color=Section->HeadingColor?Section->HeadingColor():Accent;
            Canvas->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,78)
            [SNew(SBox).WidthOverride(1130)
                [SNew(SBorder).BorderImage(Solid()).BorderBackgroundColor(Ink.CopyWithNewOpacity(.94f))
                    .Padding(FMargin(36,20,36,22))[Body]]];
            auto Line=SNew(SHorizontalBox);
            if (auto* Texture=Section->Portrait?Section->Portrait():nullptr)
            {
                SpeakerBrush.SetResourceObject(Texture);
                SpeakerBrush.DrawAs=ESlateBrushDrawType::Image;
                Line->AddSlot().AutoWidth().Padding(0,0,24,0)
                    [SNew(SBox).WidthOverride(104).HeightOverride(104)[SNew(SImage).Image(&SpeakerBrush)]];
            }
            Line->AddSlot().FillWidth(1)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[Label(Model->Title,21,Color,true)]
                +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,13)
                [SNew(STextBlock).Text(Model->Message).AutoWrapText(true).ColorAndOpacity(White)
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular",20))]];
            Body->AddSlot().AutoHeight()[Line];
        }
        else
        {
            const float Width=Settings?1140.f:Home?510.f:900.f;
            Canvas->AddSlot().HAlign(Home?HAlign_Left:HAlign_Center).VAlign(VAlign_Center).Padding(Home?142.f:0.f,0)
            [SNew(SBox).WidthOverride(Width)[Body]];
            Body->AddSlot().AutoHeight().Padding(0,0,0,16)
            [Label(FText::FromString(Home?TEXT("01    /    GAME  CORE"):Style->Brand.ToUpper()),14,Accent,true)];
            Body->AddSlot().AutoHeight().Padding(0,0,0,Settings?14:36)
            [Label(Home?FText::FromString(Style->Brand):Model->Title,Home?59:Modal?27:36,White,true)];
        }
        if (Settings)
        {
            auto Tabs=SNew(SHorizontalBox);
            int32 I=0;
            for (const FText& Name:Model->TabLabels())
            {
                const int32 Index=I++;
                Tabs->AddSlot().FillWidth(1).Padding(0,0,4,0)
                [SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                 .IsFocusable(false).ContentPadding(0)
                 .OnClicked_Lambda([Weak,Index](){if (Weak.IsValid()) Weak->Model->SwitchTab(Index-Weak->Model->Tab);return FReply::Handled();})
                 [SNew(SBorder).Padding(12).HAlign(HAlign_Center).BorderImage(Solid()).BorderBackgroundColor(Index==Model->Tab?Accent:FLinearColor(.025f,.046f,.061f))
                 [Label(Name,16,Index==Model->Tab?Ink:White,true)]]];
            }
            Body->AddSlot().AutoHeight().Padding(0,0,0,15)[Tabs];
        }
        if (!Model->Entry(Cursor)) Cursor=0;
        if (const auto* Entry=Model->Entry(Cursor); Entry && !Entry->bEnabled)
        {
            if (Cursor>=Model->Rows.Num()) Cursor=Model->Rows.Num();
            else MoveCursor(1);
        }
        for (int32 I=0;I<Model->Rows.Num();++I)
        {
            const FUGCRow Row=Model->Rows[I];
            auto Selected=[Weak,I](){return Weak.IsValid() && Weak->Cursor==I;};
            auto Line=SNew(SHorizontalBox);
            Line->AddSlot().AutoWidth().VAlign(VAlign_Fill).Padding(0,0,19,0)
            [SNew(SBox).WidthOverride(4)[SNew(SBorder).BorderImage(Solid()).BorderBackgroundColor_Lambda([Selected,Accent](){return Selected()?Accent:FLinearColor::Transparent;})]];
            auto Button=[Weak,I,Row](TSharedRef<SWidget> Child,int32 Direction)
            {
                return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsFocusable(false)
                .ContentPadding(FMargin(6,0)).VAlign(VAlign_Center).IsEnabled(Row.bEnabled)
                .OnHovered_Lambda([Weak,I](){SelectHoveredEntry(Weak, I);})
                .OnClicked_Lambda([Weak,I,Row,Direction]()
                {
                    if (auto* Page=Weak.Get(); Page && Page->Model->Router->Top()==Page)
                    {
                        Page->Cursor=I;
                        Page->Model->Invoke(Row.ID,Direction);
                    }
                    return FReply::Handled();
                })[Child];
            };
            if (Row.bReadOnly)
                Line->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(6,0)[Label(Row.Label,17,White)];
            else
                Line->AddSlot().FillWidth(1)[Button(Label(Row.Label,Home?22:17,Row.bEnabled?White:Muted,Home),1)];
            if (Row.Meter>=0)
            {
                Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0)
                [SNew(SBox).WidthOverride(285).HeightOverride(5)[SNew(SBorder).BorderImage(Solid()).BorderBackgroundColor(Muted.CopyWithNewOpacity(.28f)).Padding(0).HAlign(HAlign_Left)
                [SNew(SBox).WidthOverride(285*Row.Meter)[SNew(SBorder).BorderImage(Solid()).BorderBackgroundColor(Accent)]]]];
            }
            if (Row.bAdjust) Line->AddSlot().AutoWidth()[Button(Label(FText::FromString(TEXT("  <  ")),17,Accent,true),-1)];
            if (!Row.Value.IsEmpty()) Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,Row.bReadOnly?24:0,0)
                [Label(Row.Value,16,Row.bReadOnly?Accent:Row.bEnabled?White:Muted)];
            if (!Row.bReadOnly) Line->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(Label(FText::FromString(Row.bAdjust?TEXT("  >  "):TEXT("  ›  ")),19,Accent,true),1)];
            Body->AddSlot().AutoHeight().Padding(0,2)
            [SNew(SBox).HeightOverride(Home?68:Conversation?44:Settings?43:62)
             [SNew(SBorder).BorderImage(Solid()).Padding(0)
              .BorderBackgroundColor_Lambda([Selected](){return Selected()?FLinearColor(.036f,.132f,.138f):FLinearColor(.019f,.035f,.050f);})[Line]]];
        }
        if (!Model->FooterActions.IsEmpty())
        {
            auto Footer=SNew(SHorizontalBox);
            for (int32 I=0;I<Model->FooterActions.Num();++I)
            {
                const auto Action=Model->FooterActions[I];
                const int32 Index=Model->Rows.Num()+I;
                const bool Primary=Action.ID=="Apply";
                if (I==1) Footer->AddSlot().FillWidth(1)[SNew(SSpacer)];
                Footer->AddSlot().AutoWidth().Padding(I==2?14.f:0.f,0,0,0)
                [SNew(SBox).WidthOverride(Action.ID=="Reset"?236.f:154.f).HeightOverride(56)
                 [SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                  .IsEnabled(Action.bEnabled).IsFocusable(false).ContentPadding(0)
                  .OnHovered_Lambda([Weak,Index](){SelectHoveredEntry(Weak, Index);})
                  .OnClicked_Lambda([Weak,Index,ID=Action.ID]()
                  {
                      if (auto* Page=Weak.Get(); Page && Page->Model->Router->Top()==Page)
                      {
                          Page->Cursor=Index;
                          Page->Model->Invoke(ID);
                      }
                      return FReply::Handled();
                  })
                  [SNew(SBorder).Padding(0).BorderImage(Solid()).HAlign(HAlign_Center).VAlign(VAlign_Center)
                   .BorderBackgroundColor_Lambda([Weak,Index,Primary,Accent,Enabled=Action.bEnabled]()
                   {
                       const bool Focused=Weak.IsValid() && Weak->Cursor==Index && Enabled;
                       if (Primary && Enabled) return Focused?White:Accent;
                       return Focused?FLinearColor(.036f,.19f,.19f):FLinearColor(.026f,.052f,.07f);
                   })
                   [Label(Action.Label,17,Primary && Action.bEnabled?Ink:White,true)]]]];
            }
            Body->AddSlot().AutoHeight().Padding(0,28,0,18)
            [SNew(SBox).HeightOverride(1)[SNew(SBorder).Padding(0).BorderImage(Solid()).BorderBackgroundColor(Muted.CopyWithNewOpacity(.34f))]];
            Body->AddSlot().AutoHeight()[Footer];
        }
        if (!Conversation) Body->AddSlot().AutoHeight().Padding(0,15,0,0)[Label(Model->Message,17,Accent)];
        auto Hint=UGC::Text(Pad?"PadHint":"Hint");
        if (Settings) Hint=FText::Format(FText::FromString(TEXT("{0}        /        {1}")),Hint,UGC::Text(Pad?"PadTabs":"Tabs"));
        Canvas->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(110,0,0,38)[Label(Hint,14,Muted)];
    }
    Host->SetContent(SNew(SBorder).Padding(0).BorderImage(Solid()).BorderBackgroundColor(Game?FLinearColor::Transparent:Conversation?Ink.CopyWithNewOpacity(.20f):Ink)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1600).HeightOverride(900)[Canvas]]]);
}
