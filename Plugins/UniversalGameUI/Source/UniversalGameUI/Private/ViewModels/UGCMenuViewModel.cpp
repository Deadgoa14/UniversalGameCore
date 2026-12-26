#include "ViewModels/UGCMenuViewModel.h"
#include "Routing/UGCUISubsystem.h"
#include "Widgets/UGCPage.h"
#include "Localization/UGCText.h"
#include "Config/UGCDeveloperSettings.h"
#include "Save/UGCSaveSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/KismetSystemLibrary.h"

using UGC::Text;

/** 按内置页签、宿主扩展的顺序构造本地化页签标题。 */
TArray<FText> UUGCMenuViewModel::TabLabels() const
{
    TArray<FText> Out = {Text("Language"), Text("Bindings"), Text("Volume"), Text("Graphic")};
    for (UUGCPreferencePage* Extra : Settings->Extensions)
        Out.Add(Extra->Title);
    return Out;
}

/** 按当前路由重建可见行和页脚，完成后通知视图。
 * @param Route 栈顶页面的完整状态标签名。
 */
void UUGCMenuViewModel::Populate(FName Route)
{
    Rows.Reset();
    FooterActions.Reset();
    FText Heading, Hint;
    auto Add = [this](FName ID, FText Value = FText(), bool Enabled = true, bool Adjust = false, float Meter = -1,
                      FText Label = FText()) {
        auto& Row = Rows.AddDefaulted_GetRef();
        Row.ID = ID;
        Row.Label = Label.IsEmpty() ? Text(ID) : Label;
        Row.Value = Value;
        Row.bEnabled = Enabled;
        Row.bAdjust = Adjust;
        Row.Meter = Meter;
    };
    auto* Prefs = Router->GetLocalPlayer()->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>();
    if (Route == "UI.State.MainMenu" || Route == "UI.Page.Pause")
    {
        bool Home = Route == "UI.State.MainMenu";
        Heading = Text(Home ? "Menu" : "Pause");
        Add(Home ? "Start" : "Resume");
        Add("LoadSave");
        Add("Settings", FText(), Prefs->bReady);
        for (const auto& Section : Sections)
            if ((Home ? Section.bShowOnMain : Section.bShowInPause) && Section.Title)
                Add(Section.Route.GetTagName(), FText(), true, false, -1, Section.Title());
        Add(Home ? "Quit" : "Main");
        Hint = Status;
    }
    else if (auto* Section =
                 Sections.FindByPredicate([Route](const FUGCMenuSection& S) { return S.Route.GetTagName() == Route; }))
    {
        Heading = Section->Title();
        if (Section->Build)
            Section->Build(Rows, Hint);
        Add("Back");
    }
    else if (Route == "UI.State.Playing")
        Hint = HUD;
    else if (Route == "UI.Modal.Confirm")
    {
        Heading =
            Question == "Video"
                ? FText::Format(Text("Video"), FText::AsNumber(FMath::Max(
                                                   0, FMath::CeilToInt(Settings->Deadline - FPlatformTime::Seconds()))))
                : Text(Question);
        if (Question != "RestoreError")
            Add("Cancel");
        Add("Confirm");
    }
    else if (Route == "UI.Page.LoadSave")
    {
        Heading = Text("LoadSave");
        Slot = FMath::Clamp(Slot, 0, Saves->Slots.Num() - 1);
        const auto& Info = Saves->Slots[Slot];
        FText Caption = Text("Empty");
        if (Info.Status == EUGCResult::Ok)
            Caption = FText::Format(Text("SlotInfo"), FText::AsDateTime(Info.SavedAt),
                                    FText::AsNumber(int32(Info.Seconds / 60)));
        else if (Info.Status != EUGCResult::Empty)
            Caption = Text(Info.Status == EUGCResult::Corrupt ? "Corrupt" : "Incompatible");
        Add("Slot", Caption, true, true, -1, FText::Format(Text("Slot"), FText::AsNumber(Slot + 1)));
        Add("Load", FText(), Info.Status == EUGCResult::Ok && !Saves->bBusy);
        Add("Save", FText(),
            Saves->IsPlaying() && !Saves->bBusy && (Info.Status == EUGCResult::Ok || Info.Status == EUGCResult::Empty));
        Add("Back");
        Hint = Saves->bBusy ? Text("Busy")
                            : (!Status.IsEmpty() ? Status : (!Saves->IsPlaying() ? Text("NoSave") : FText()));
    }
    else if (Route == "UI.Page.Settings")
    {
        Heading = Text("Settings");
        auto* VM = Settings.Get();
        Hint = VM->CaptureIndex != INDEX_NONE ? Text("Capture") : VM->Notice;
        switch (Tab)
        {
        case 0: {
            FString Native = UUGCDeveloperSettings::Get()->Languages.FindRef(VM->Culture);
            if (Native.IsEmpty())
                Native = VM->Culture == TEXT("en") ? TEXT("English") : TEXT("简体中文");
            Add("Language", FText::FromString(Native), true, true);
            break;
        }
        case 1:
            Add("Device", Text(VM->bPad ? "Gamepad" : "Keyboard"), true, true, -1, Text("Bindings"));
            for (int32 I = 0; I < VM->Bindings.Num(); ++I)
            {
                const auto& Row = VM->Bindings[I];
                if (Row.bPad == VM->bPad)
                    Add(FName(*FString::Printf(TEXT("Key%d"), I)),
                        VM->CaptureIndex == I ? FText::FromString(TEXT("...")) : Row.Key.GetDisplayName(), true, false,
                        -1, Row.Label);
            }
            Add("ResetOne", FText(), VM->SelectedBinding >= 0);
            break;
        case 2:
            Add("Master", FText::AsPercent(VM->MasterVolume), true, true, VM->MasterVolume);
            Add("SFX", FText::AsPercent(VM->SFXVolume), true, true, VM->SFXVolume);
            Add("BGM", FText::AsPercent(VM->BGMVolume), true, true, VM->BGMVolume);
            break;
        case 3: {
            bool Desktop = VM->Mode == EWindowMode::WindowedFullscreen;
            const auto Size = VM->Sizes[VM->ResolutionIndex];
            Add("Mode",
                Text(Desktop                               ? "Borderless"
                     : VM->Mode == EWindowMode::Fullscreen ? "Fullscreen"
                                                           : "Windowed"),
                true, true);
            Add("Resolution",
                Desktop ? Text("Desktop") : FText::FromString(FString::Printf(TEXT("%d × %d"), Size.X, Size.Y)),
                !Desktop, true);
            Add("Blur", Text(VM->bMotionBlurEnabled ? "On" : "Off"), true, true);
            break;
        }
        default:
            if (VM->Extensions.IsValidIndex(Tab - 4))
            {
                auto* Extra = VM->Extensions[Tab - 4].Get();
                Add(FName(*FString::Printf(TEXT("Extra%d"), Tab - 4)), Extra->Value(Prefs->GetPreferencesDraft()), true,
                    true, -1, Extra->Label);
            }
        }
        for (FName ID : {FName("Back"), FName("Reset"), FName("Apply")})
        {
            auto& Button = FooterActions.AddDefaulted_GetRef();
            Button.ID = ID;
            Button.Label = Text(ID);
            Button.bEnabled = !VM->bSaving && (ID != "Apply" || (VM->bDirty && !Prefs->bReadOnly));
        }
    }
    UGC_SET_FIELD(Title, Heading);
    UGC_SET_FIELD(Message, Hint);
    Notify(GET_MEMBER_NAME_CHECKED(ThisClass, FooterActions));
    Notify(GET_MEMBER_NAME_CHECKED(ThisClass, Rows));
}

/** 循环切换设置页签，保留同一份未提交的数据。
 * @param Delta 相对当前页签的偏移量。
 */
void UUGCMenuViewModel::SwitchTab(int32 Delta)
{
    if (!Router->Top()->IsRoute("UI.Page.Settings") || Settings->bSaving || Settings->CaptureIndex >= 0)
        return;
    const int32 Count = TabLabels().Num();
    UGC_SET_FIELD(Tab, (Tab + Count + Delta) % Count);
    Router->Top()->Cursor = 0;
    Router->Refresh();
}

/** 只关闭当前交互层，存在未应用草稿时先确认放弃。 */
void UUGCMenuViewModel::Back()
{
    auto* Page = Router->Top();
    if (!Page || Settings->bSaving || Saves->bBusy)
        return;
    if (Page->IsRoute("UI.Modal.Confirm"))
    {
        Router->Decide(false);
        return;
    }
    if (Page->IsRoute("UI.State.MainMenu"))
    {
        Invoke("Quit");
        return;
    }
    if (Page->IsRoute("UI.Page.Settings"))
    {
        if (Settings->CaptureIndex >= 0)
        {
            Settings->Capture(EKeys::Escape);
            Router->Refresh();
            return;
        }
        if (Settings->bDirty)
        {
            Router->ShowConfirmation("Discard", [this](bool Yes) {
                if (Yes)
                {
                    Settings->Cancel();
                    Router->PopTop();
                }
            });
            return;
        }
        Settings->Cancel();
    }
    for (const auto& Section : Sections)
        if (Section.Route==Page->Route && Section.OnLeave)
        {
            Section.OnLeave();
            if (Router->Top()!=Page) return;
            break;
        }
    Status = FText();
    Router->PopTop();
}

/** 将用户动作交给当前页面或宿主扩展。
 * @param Action 行模型的稳定 ID，不能使用本地化文本。
 * @param Direction 调整方向，向前为 1，向后为 -1。
 */
void UUGCMenuViewModel::Invoke(FName Action, int32 Direction)
{
    if (Saves->bBusy || Settings->bSaving)
        return;
    if (Action == "Cancel" || Action == "Confirm")
    {
        Router->Decide(Action == "Confirm");
        return;
    }
    if (Action == "Back" || Action == "Resume")
    {
        Back();
        return;
    }
    if (Action == "Start")
    {
        Saves->NewGame();
        return;
    }
    for (const auto& Section : Sections)
    {
        if (Action == Section.Route.GetTagName())
        {
            Router->PushPage(Section.Route);
            return;
        }
        if (Router->Top()->Route == Section.Route && Section.Execute)
        {
            Section.Execute(Action);
            Router->Refresh();
            return;
        }
    }
    if (Action == "Quit" || Action == "Main")
    {
        if (Action == "Main" && !Saves->HasUnsavedProgress())
        {
            Router->GoHome();
            return;
        }
        Router->ShowConfirmation(Action == "Quit" ? "QuitQ" : "ReturnQ", [this, Action](bool Yes) {
            if (!Yes)
                return;
            if (Action == "Main")
                Router->GoHome();
            else
                UKismetSystemLibrary::QuitGame(Router, Router->Top()->GetOwningPlayer(), EQuitPreference::Quit, false);
        });
        return;
    }
    if (Action == "Settings")
    {
        Settings->BeginEdit(Router->GetLocalPlayer());
        UGC_SET_FIELD(Tab, 0);
        Router->PushPage(FGameplayTag::RequestGameplayTag("UI.Page.Settings"));
        return;
    }
    if (Action == "LoadSave")
    {
        Status = FText();
        Router->PushPage(FGameplayTag::RequestGameplayTag("UI.Page.LoadSave"));
        Saves->RefreshSlots();
    }
    else if (Action == "Slot")
    {
        const int32 Count = Saves->Slots.Num();
        Slot = (Slot + Count + Direction) % Count;
        Status = FText();
    }
    else if (Action == "Save" || Action == "Load")
    {
        const bool Save = Action == "Save";
        auto Request = [this, Save](bool Yes) {
            if (!Yes)
                return;
            if (!(Save ? Saves->RequestSave(Slot) : Saves->RequestLoad(Slot)))
                Status = Text("Failed");
        };
        if ((Save && Saves->Slots[Slot].Status != EUGCResult::Empty) ||
            (!Save && Saves->IsPlaying() && Saves->HasUnsavedProgress()))
            Router->ShowConfirmation(Save ? "Overwrite" : "LoadQ", Request);
        else
            Request(true);
    }
    else if (Action == "Device")
    {
        Settings->bPad = !Settings->bPad;
        Settings->SelectedBinding = INDEX_NONE;
    }
    else if (Action.ToString().StartsWith(TEXT("Key")))
        Settings->SelectedBinding = Settings->CaptureIndex = FCString::Atoi(*Action.ToString().Mid(3));
    else if (Action == "ResetOne")
        Settings->ResetBinding(Settings->SelectedBinding);
    else if (Action == "Reset")
        Settings->ResetToDefaults();
    else if (Action == "Apply")
    {
        Settings->Apply();
        if (Settings->bTesting)
            Router->ShowConfirmation("Video", [this](bool Yes) { Settings->ConfirmVideo(Yes); });
    }
    else
        Settings->Adjust(Action, Direction);
    Router->Refresh();
}
