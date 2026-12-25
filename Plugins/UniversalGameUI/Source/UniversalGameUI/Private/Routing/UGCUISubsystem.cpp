#include "Routing/UGCUISubsystem.h"
#include "Routing/UGCUISettings.h"
#include "Widgets/UGCPage.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "Localization/UGCText.h"
#include "Config/UGCDeveloperSettings.h"
#include "CommonInputSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "EnhancedInputSubsystems.h"
#include "NativeGameplayTags.h"
#include "InputAction.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Main, "UI.State.MainMenu");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Play, "UI.State.Playing");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Pause, "UI.Page.Pause");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Confirm, "UI.Modal.Confirm");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Settings, "UI.Page.Settings");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UGC_Slots, "UI.Page.LoadSave");

UUGCInputData::UUGCInputData()
{
    const auto* Settings = GetDefault<UUGCUISettings>();
    EnhancedInputClickAction = Settings->AcceptAction.LoadSynchronous();
    EnhancedInputBackAction = Settings->CancelAction.LoadSynchronous();
}

void UUGCUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GetDefault<UUGCUISettings>()->bAutoStartUI)
        AutoTimer = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateUObject(this, &ThisClass::AttachOnReady), 0.1f);
}

/** 在 BeginPlay 和输入初始化完成后挂载一次。换图时移除安装器启用的临时映射。
 * @param Delta 轮询间隔，单位为秒。
 */
bool UUGCUISubsystem::AttachOnReady(float Delta)
{
    auto* World = GetWorld();
    auto* PC = World ? GetLocalPlayer()->GetPlayerController(World) : nullptr;
    if (!World || !World->IsGameWorld() || !World->HasBegunPlay() || !PC || !PC->HasActorBegunPlay())
        return true;
    if (AutoWorld.Get() == World && AutoController.Get() == PC)
        return true;
    DetachAutoInput();
    Clear();
    AutoWorld = World;
    AutoController = PC;
    auto* Saves = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>();
    const FString Map = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
    if (!Saves || (!Saves->IsPlaying() && Map != UUGCDeveloperSettings::Get()->MainMenu.GetLongPackageName()))
        return true;
    StartUI();
    auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
    if (Input && Saves->IsPlaying())
    {
        PauseContext = NewObject<UInputMappingContext>(this);
        auto* Action = NewObject<UInputAction>(PauseContext);
        PauseContext->MapKey(Action, EKeys::P);
        PauseContext->MapKey(Action, EKeys::Gamepad_Special_Right);
        PauseInput = NewObject<UEnhancedInputComponent>(PC);
        PauseInput->RegisterComponent();
        PauseInput->BindAction(Action, ETriggerEvent::Started, this, &ThisClass::TogglePause);
        PC->PushInputComponent(PauseInput);
        Input->AddMappingContext(PauseContext, 1);
    }
    UE_LOG(LogTemp, Display, TEXT("UGC Auto UI: %s"), *Map);
    return true;
}

/** 只清理自动模式添加的输入组件和上下文。 */
void UUGCUISubsystem::DetachAutoInput()
{
    if (PauseContext)
        if (auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
            Input->RemoveMappingContext(PauseContext);
    if (IsValid(PauseInput))
    {
        if (AutoController.IsValid())
            AutoController->PopInputComponent(PauseInput);
        PauseInput->DestroyComponent();
    }
    PauseInput = nullptr;
    PauseContext = nullptr;
}

void UUGCUISubsystem::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(AutoTimer);
    DetachAutoInput();
    Clear();
    Super::Deinitialize();
}

/** 换图或销毁前解绑事件、移除控件和待处理弹窗。 */
void UUGCUISubsystem::Clear()
{
    FTSTicker::GetCoreTicker().RemoveTicker(Timer);
    if (Menu)
    {
        if (Menu->Saves)
            Menu->Saves->OnFinished.RemoveDynamic(this, &ThisClass::OnSlot);
        if (Menu->Settings)
            Menu->Settings->Cancel();
    }
    for (UUGCPage* Page : Stack)
    {
        Page->DeactivateWidget();
        Page->RemoveFromParent();
    }
    Stack.Reset();
    Callback = nullptr;
    Menu = nullptr;
    bPausedByUI = false;
}

/** 由本地控制器在世界就绪时调用，初始化本世界菜单和数据订阅。 */
void UUGCUISubsystem::StartUI()
{
    Clear();
    auto* GI = GetLocalPlayer()->GetGameInstance();
    Menu = NewObject<UUGCMenuViewModel>(this);
    Menu->Router = this;
    Menu->Settings = NewObject<UUGCSettingsViewModel>(Menu);
    Menu->Settings->Changes().AddWeakLambda(this, [this](UObject* Sender, FName Field) {
        if (Field == GET_MEMBER_NAME_CHECKED(UUGCSettingsViewModel, Revision) && Menu && Menu->Settings == Sender &&
            Top() && Top()->IsRoute("UI.Page.Settings"))
            Refresh();
    });
    Menu->Saves = GI->GetSubsystem<UUGCSaveSubsystem>();
    Menu->Saves->OnFinished.AddDynamic(this, &ThisClass::OnSlot);
    auto* Service = GI->GetSubsystem<UUGCSettingsSubsystem>();
    Service->WorldReady();
    bWasReady = false;
    if (auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
    {
        if (auto* IMC = UUGCDeveloperSettings::Get()->GameplayContext.LoadSynchronous())
            if (auto* Saved = Input->GetUserSettings())
                Saved->RegisterInputMappingContext(IMC);
    }
    Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Tick), 0.10f);
    SetBaseState(Menu->Saves->IsPlaying() ? TAG_UGC_Play : TAG_UGC_Main);
    Menu->Saves->PlayerReady();
}

/** 检测设备变化、设置就绪与显示模式超时。
 * @param Delta 来自核心计时器的秒数，游戏暂停时仍执行。
 */
bool UUGCUISubsystem::Tick(float Delta)
{
    if (!Menu || !Top() || !GetWorld())
        return true;
    UpdateDevice();
    if (!bWasReady && GetLocalPlayer()->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>()->bReady)
    {
        bWasReady = true;
        GetLocalPlayer()->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>()->WorldReady();
        Refresh();
    }
    if (Top()->IsRoute("UI.Page.Settings"))
        Menu->Settings->CheckDisplay();
    if (Menu->Settings->bTesting)
    {
        int32 Left = FMath::CeilToInt(Menu->Settings->Deadline - FPlatformTime::Seconds());
        if (Left <= 0 || !GetLocalPlayer()->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>()->IsTestingVideo())
        {
            if (Callback && Menu->Question == "Video")
                Decide(false);
            else
                Menu->Settings->ConfirmVideo(false);
        }
        else if (SecondsLeft != Left)
        {
            SecondsLeft = Left;
            Refresh();
        }
    }
    return true;
}

void UUGCUISubsystem::UpdateDevice()
{
    auto* Common = GetLocalPlayer()->GetSubsystem<UCommonInputSubsystem>();
    bool bPad = Common && Common->GetCurrentInputType() == ECommonInputType::Gamepad;
    if (bPad != bLastPad)
    {
        bLastPad = bPad;
        Refresh();
    }
}

/** 把进度子系统的异步结果转换为页面提示。
 * @param Index 槽位索引，-1 表示刷新列表。
 * @param Result 请求的完成状态。
 */
void UUGCUISubsystem::OnSlot(int32 Index, EUGCResult Result)
{
    if (!Menu)
        return;
    if (Result == EUGCResult::RestoreError)
    {
        ShowConfirmation("RestoreError", [this](bool) { GoHome(); });
        return;
    }
    if (Result != EUGCResult::Ok)
        Menu->Status = UGC::Text("Failed");
    else if (Index != INDEX_NONE)
        Menu->Status = UGC::Text("Saved");
    Refresh();
}

UUGCPage* UUGCUISubsystem::Top() const
{
    return Stack.IsEmpty() ? nullptr : Stack.Last().Get();
}

/** 清空页面栈后挂载新的根画面。
 * @param State 注册表中的基础状态标签。
 */
void UUGCUISubsystem::SetBaseState(FGameplayTag State)
{
    if (!Menu || !State.IsValid())
        return;
    for (UUGCPage* Page : Stack)
    {
        Page->DeactivateWidget();
        Page->RemoveFromParent();
    }
    Stack.Reset();
    PushPage(State);
}

/** 压入页面并转移焦点，顶部已是该页面时不重复创建。
 * @param Page 对应 Widget 类的注册标签。
 */
void UUGCUISubsystem::PushPage(FGameplayTag Page)
{
    if (!Menu || !Page.IsValid() || (Top() && Top()->Route == Page))
        return;
    auto* PC = GetLocalPlayer()->GetPlayerController(GetWorld());
    if (!PC)
        return;
    auto Class = GetDefault<UUGCUISettings>()->Pages.FindRef(Page).LoadSynchronous();
    auto* Next = CreateWidget<UUGCPage>(PC, Class ? Class : UUGCPage::StaticClass());
    if (!Next)
        return;
    if (Top())
    {
        Top()->DeactivateWidget();
        Top()->SetVisibility(ESlateVisibility::Collapsed);
    }
    Stack.Add(Next);
    Next->Route = Page;
    Next->SetIsFocusable(Page != TAG_UGC_Play);
    Next->Model = Menu;
    Next->AddToPlayerScreen(20 + Stack.Num());
    ActivateTop();
}

/** 切换输入上下文并聚焦栈顶页面，游戏 HUD 保留视口焦点。 */
void UUGCUISubsystem::ActivateTop()
{
    auto* Active = Top();
    if (!Active)
        return;
    const bool Game = Active->Route == TAG_UGC_Play;
    auto* PC = Active->GetOwningPlayer();
    if (auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
    {
        if (auto* IMC = UUGCDeveloperSettings::Get()->GameplayContext.LoadSynchronous())
        {
            if (Game)
                Input->AddMappingContext(IMC, 0);
            else
                Input->RemoveMappingContext(IMC);
        }
        if (auto* UI = GetDefault<UUGCUISettings>()->MenuContext.LoadSynchronous())
        {
            if (!Game)
                Input->AddMappingContext(UI, 100);
            else
                Input->RemoveMappingContext(UI);
        }
    }
    Active->SetVisibility(Game ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
    Active->ActivateWidget();
    PC->bShowMouseCursor = !Game;
    Refresh();
    if (Game)
        PC->SetInputMode(FInputModeGameOnly());
    else
    {
        PC->SetInputMode(
            FInputModeGameAndUI().SetWidgetToFocus(Active->TakeWidget()).SetHideCursorDuringCapture(false));
        Active->SetUserFocus(PC);
    }
}

/** 只能移除根画面上方的页面。返回游戏时恢复输入与暂停状态。 */
bool UUGCUISubsystem::PopTop()
{
    if (Stack.Num() <= 1)
        return false;
    auto* Old = Top();
    Old->DeactivateWidget();
    Old->RemoveFromParent();
    Stack.Pop();
    if (Top()->Route == TAG_UGC_Play && bPausedByUI)
    {
        UGameplayStatics::SetGamePaused(GetWorld(), false);
        bPausedByUI = false;
    }
    ActivateTop();
    return true;
}

/** 从游戏打开暂停菜单，或关闭当前暂停菜单。不会撤销外部系统施加的暂停。 */
void UUGCUISubsystem::TogglePause()
{
    if (!Top())
        return;
    if (Top()->Route == TAG_UGC_Play)
    {
        bPausedByUI = !UGameplayStatics::IsGamePaused(GetWorld()) && UGameplayStatics::SetGamePaused(GetWorld(), true);
        PushPage(TAG_UGC_Pause);
    }
    else if (Top()->Route == TAG_UGC_Pause)
        PopTop();
}

/** 以模态方式请求玩家选择。同一时刻仅允许一个待处理决定。
 * @param Question 确认文案在 String Table 中的键。
 * @param Decision 确认时收到 true，取消时收到 false。
 */
void UUGCUISubsystem::ShowConfirmation(FName Question, TFunction<void(bool)> Decision)
{
    if (!Menu || Callback)
        return;
    Callback = MoveTemp(Decision);
    Menu->Question = Question;
    PushPage(TAG_UGC_Confirm);
}

/** 先移除弹窗再执行回调，允许回调切换页面。
 * @param bYes 是否选择确认。
 */
void UUGCUISubsystem::Decide(bool bYes)
{
    if (!Callback)
        return;
    auto Action = MoveTemp(Callback);
    Callback = nullptr;
    PopTop();
    Action(bYes);
    Refresh();
}

void UUGCUISubsystem::GoHome()
{
    UGameplayStatics::OpenLevelBySoftObjectPtr(this, UUGCDeveloperSettings::Get()->MainMenu);
}

void UUGCUISubsystem::Refresh()
{
    if (!Menu || !Top())
        return;
    Menu->Populate(Top()->Route.GetTagName());
    Top()->Render();
}

/** 仅在内容改变时更新 HUD。
 * @param Text 已本地化的提示文本。
 */
void UUGCUISubsystem::SetHUDText(FText Text)
{
    if (!Menu || Menu->HUD.EqualTo(Text))
        return;
    Menu->UpdateHUD(Text);
    if (Top() && Top()->Route == TAG_UGC_Play)
        Refresh();
}
