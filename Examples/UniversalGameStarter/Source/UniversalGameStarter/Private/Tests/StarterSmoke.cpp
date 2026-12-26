#if !UE_BUILD_SHIPPING
#include "StarterGame.h"
#include "UGQuest.h"
#include "UGDialogue.h"
#include "Routing/UGCUISubsystem.h"
#include "Routing/UGCUISettings.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "Widgets/UGCPage.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Localization/UGCText.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Sound/SoundClass.h"
#include "StarterFeatureChecks.h"

/** 独立测试进程使用单独 UserDir，跨切图时只保留测试步骤。 */
namespace StarterSmoke
{
/** 在音频线程读取混音后的分类音量，避免仅检查界面百分比。 */
static bool CheckMix(UWorld* World, float Master, float Music, float Effects)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("UGCAudio")))
        return true;
    auto Device = World->GetAudioDevice();
    if (!Device.IsValid())
        return false;
    auto Group = [](FString Name) {
        return LoadObject<USoundClass>(nullptr,
                                       *(TEXT("/Game/UniversalGameStarter/Framework/Audio/SC_UGC_") + Name + TEXT(".SC_UGC_") + Name));
    };
    USoundClass* Classes[] = {Group(TEXT("Master")), Group(TEXT("BGM")), Group(TEXT("SFX"))};
    float Actual[] = {-1.f, -1.f, -1.f};
    FAudioThread::RunCommandOnAudioThread([&] {
        for (int32 I = 0; I < 3; ++I)
            if (auto* Props = Device->GetSoundClassCurrentProperties(Classes[I]))
                Actual[I] = Props->Volume;
    });
    FAudioCommandFence Fence;
    Fence.BeginFence();
    Fence.Wait();
    UE_LOG(LogTemp, Display, TEXT("UGC_AUDIO Master=%.3f Music=%.3f Effects=%.3f"), Actual[0], Actual[1], Actual[2]);
    return FMath::IsNearlyEqual(Actual[0], Master, .002f) && FMath::IsNearlyEqual(Actual[1], Music, .002f) &&
           FMath::IsNearlyEqual(Actual[2], Effects, .002f);
}

/** 已创建测试档时走重启路径，首次执行则验证完整新游戏和更新流程。 */
static void Start()
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("UGCAutomation")) ||
        !FPaths::ProjectSavedDir().Contains(TEXT("UGC_Automation")))
        return;
    const double Started = FPlatformTime::Seconds();
    FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateLambda([Started, Step = 0, OldMode = -1, TrialStart = 0.0, MixWait = 0](float) mutable {
            const auto Fail = [](const TCHAR* Why) {
                UE_LOG(LogTemp, Error, TEXT("UGC_SMOKE_FAIL %s"), Why);
                FPlatformMisc::RequestExitWithStatus(false, 1);
                return false;
            };
            if (FPlatformTime::Seconds() - Started > 75)
                return Fail(TEXT("timeout"));
            auto* W = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
            if (!W || !W->HasBegunPlay())
                return true;
            auto* LP = W->GetGameInstance()->GetFirstGamePlayer();
            if (!LP)
                return true;
            auto* UI = LP->GetSubsystem<UUGCUISubsystem>();
            auto* Pref = W->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>();
            auto* VM = UI->GetMenu();
            if (!VM || !UI->Top() || !Pref->bReady || VM->Saves->bBusy || VM->Settings->bSaving)
                return true;
            auto* Saves = VM->Saves.Get();
            auto* Edit = VM->Settings.Get();
            const bool Deep = FParse::Param(FCommandLine::Get(), TEXT("UGCDeep"));
            auto Remap = [Edit](FKey Key) {
                for (int32 I = 0; I < Edit->Bindings.Num(); ++I)
                    if (Edit->Bindings[I].Name == "Interact")
                    {
                        Edit->CaptureIndex = I;
                        Edit->Capture(Key);
                    }
                Edit->Apply();
            };
            auto Shot = [](FString Name) {
                if (FParse::Param(FCommandLine::Get(), TEXT("UGCShots")))
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name + TEXT(".png"), true, false);
            };
            auto Send = [](FKey Key) {
                auto& App = FSlateApplication::Get();
                const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
                App.ProcessKeyDownEvent(Event);
                App.ProcessKeyUpEvent(Event);
            };
            UE_LOG(LogTemp, Display, TEXT("UGC_SMOKE step=%d route=%s class=%s"), Step, *UI->Top()->Route.ToString(),
                   *UI->Top()->GetClass()->GetName());
            switch (Step)
            {
            case 0:
                if (!StarterChecks::Ready(W))
                    return true;
                if (VM->Rows.Num() != 4 + VM->Sections.Num() || GetDefault<UUGCUISettings>()->Pages.Num() != 6)
                    return Fail(TEXT("menu config"));
                if (UGameplayStatics::DoesSaveGameExist(TEXT("UGC_Progress_01"), 0))
                {
                    if (!StarterChecks::Restart(W))
                        return Fail(TEXT("feature restart or rollback"));
                    auto* P = Pref->GetPreferences<UStarterPreferences>();
                    if (!P || !FMath::IsNearlyEqual(P->MasterVolume, .7f) ||
                        !FMath::IsNearlyEqual(P->Sensitivity, 1.1f))
                        return Fail(TEXT("restart preferences"));
                    const auto Keys = UGC::Bindings(LP);
                    if (!Keys.ContainsByPredicate(
                            [](const FUGCBinding& B) { return B.Name == "Interact" && B.Key == EKeys::Q; }))
                        return Fail(TEXT("restart key"));
                    if (!Saves->RequestLoad(0))
                        return Fail(TEXT("restart load"));
                    Step = 8;
                    return true;
                }
                Shot(TEXT("MainMenu"));
                Step = 40;
                return true;
            case 40:
                if (!StarterChecks::BeforePlay(W, VM))
                    return Fail(TEXT("data or platform checks"));
                Step = 41;
                return true;
            case 41:
#if STARTER_WITH_UNIVERSALHOTUPDATE
                Shot(TEXT("Updates"));
#endif
                Step = 42;
                return true;
            case 42:
#if STARTER_WITH_UNIVERSALHOTUPDATE
                VM->Back();
#endif
                Step = 1;
                return true;
            case 1:
                Send(EKeys::Down);
                Send(EKeys::Down);
                Send(EKeys::Enter);
                break;
            case 2:
                if (!UI->Top()->IsRoute("UI.Page.Settings"))
                    return Fail(TEXT("keyboard navigation"));
                if (Edit->Bindings.Num() != 12 || Edit->Extensions.Num() != 1)
                    return Fail(TEXT("bindings/extensions"));
                if (Edit->Culture != TEXT("en"))
                    Edit->Adjust("Language", 1);
                if (UGC::Text("Settings").ToString() != TEXT("Settings"))
                    return Fail(TEXT("English"));
                Edit->Adjust("Language", 1);
                if (UGC::Text("Settings").ToString() != TEXT("设置"))
                    return Fail(TEXT("Chinese"));
                Send(EKeys::Gamepad_RightShoulder);
                if (VM->Tab != 1)
                    return Fail(TEXT("gamepad tab"));
                Send(EKeys::Tab);
                if (VM->Tab != 2)
                    return Fail(TEXT("keyboard tab"));
                Edit->SetMasterVolume(.45f);
                for (int32 I = 0; I < 4; ++I)
                    Edit->Adjust("BGM", -1);
                for (int32 I = 0; I < 12; ++I)
                    Edit->Adjust("SFX", -1);
                break;
            case 3:
                // A culture switch can block the game thread. Allow the mixer to process its ramp.
                Step = 27;
                return true;
            case 27:
                if (!CheckMix(W, .45f, .36f, .18f))
                    return Fail(TEXT("mixed bus volumes"));
                if (VM->Rows.Num() != 3 || VM->FooterActions.Num() != 3 || VM->FooterActions[0].ID != "Back" ||
                    VM->FooterActions[1].ID != "Reset" || VM->FooterActions[2].ID != "Apply")
                    return Fail(TEXT("settings footer"));
                Send(EKeys::Up);
                if (UI->Top()->Cursor != 5)
                    return Fail(TEXT("focus apply"));
                Send(EKeys::Gamepad_DPad_Left);
                if (UI->Top()->Cursor != 4)
                    return Fail(TEXT("gamepad focus reset"));
                Send(EKeys::Left);
                if (UI->Top()->Cursor != 3)
                    return Fail(TEXT("focus back"));
                Send(EKeys::Down);
                if (VM->Rows.IsEmpty() || !FMath::IsNearlyEqual(VM->Rows[0].Meter, .45f))
                    return Fail(TEXT("UMG refresh"));
                Shot(TEXT("Settings"));
                break;
            case 11:
                Edit->SetMasterVolume(0.f);
                Step = 29;
                return true;
            case 29:
                if (!CheckMix(W, 0.f, 0.f, 0.f))
                    return Fail(TEXT("master mute"));
                Edit->SetMasterVolume(.45f);
                Step = 30;
                return true;
            case 30:
                if (!CheckMix(W, .45f, .36f, .18f))
                    return Fail(TEXT("unmute"));
                VM->Back();
                UI->Decide(true);
                if (Pref->GetPreferences()->MasterVolume != 1.f)
                    return Fail(TEXT("cancel"));
                VM->Invoke("Settings");
                Edit->SetMasterVolume(.7f);
                Edit->Adjust("Extra0", 1);
                Remap(EKeys::Q);
                break;
            case 4:
                if (!CheckMix(W, .7f, .7f, .7f))
                    return Fail(TEXT("discard and apply audio"));
                if (Edit->bDirty || !FMath::IsNearlyEqual(Pref->GetPreferences()->MasterVolume, .7f))
                    return Fail(TEXT("commit"));
                if (Deep)
                {
                    Remap(EKeys::E);
                    Step = 20;
                    return true;
                }
                [[fallthrough]];
            case 22:
                VM->Back();
                VM->Invoke("Start");
                Step = 5;
                return true;
            case 20:
                if (!UGC::Bindings(LP).ContainsByPredicate(
                        [](const FUGCBinding& B) { return B.Name == "Interact" && B.Key == EKeys::E; }))
                    return Fail(TEXT("same page rebind"));
                Remap(EKeys::Q);
                Step = 22;
                return true;
            case 5:
                // 等待换图后的音频线程处理 50ms 淡入，保持原有增益断言及有界超时。
                if (!CheckMix(W,.7f,.7f,.7f))
                {
                    if (++MixWait<=2) return true;
                    return Fail(TEXT("audio after map travel"));
                }
                MixWait=0;
                if (!StarterChecks::DuringPlay(W))
                    return Fail(TEXT("update applied outside menu"));
                Shot(TEXT("Arena"));
                Step = 50;
                return true;
            case 50:
                UGameplayStatics::GetPlayerPawn(W,0)->SetActorLocation(FVector(-320,0,54));
                Send(EKeys::Q);
                Step=51;
                return true;
            case 51:
                if (!UI->Top()->IsRoute("UI.Page.Keeper") || VM->Rows.Num()!=3) return Fail(TEXT("keeper choices"));
                Shot(TEXT("Keeper"));
                Step=54;
                return true;
            case 54:
                Send(EKeys::Enter);
                if (W->GetGameInstance()->GetSubsystem<UUGQuestService>()->GetRecord("Beacon").State!=EUGQuestState::Active)
                    return Fail(TEXT("accept quest"));
                Send(EKeys::Enter);
                if (!UI->Top()->IsRoute("UI.State.Playing")) return Fail(TEXT("dialogue focus"));
                Step = 26;
                return true;
            case 26: {
                auto* Pawn = UGameplayStatics::GetPlayerPawn(W, 0);
                if (!Saves->IsPlaying() || !Pawn)
                    return Fail(TEXT("start map"));
                Pawn->SetActorLocation(FVector(130, 0, 54));
                FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::Q, FModifierKeysState(), 0, false, 0, 0));
                break;
            }
            case 12: {
                FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::Q, FModifierKeysState(), 0, false, 0, 0));
                if (W->GetGameInstance()->GetSubsystem<UUGQuestService>()->GetRecord("Beacon").State!=EUGQuestState::Ready)
                    return Fail(TEXT("crystal quest progress"));
                UGameplayStatics::GetPlayerPawn(W,0)->SetActorLocation(FVector(-320,0,54));
                Step=53;
                return true;
            case 53:
                Send(EKeys::Q);
                Step=52;
                return true;
            case 52:
                if (!UI->Top()->IsRoute("UI.Page.Keeper")) return Fail(TEXT("quest hand-in"));
                Send(EKeys::Enter);
                Send(EKeys::Enter);
                if (W->GetGameInstance()->GetSubsystem<UUGStoryBus>()->ReadValue("Coins")!=100 ||
                    W->GetGameInstance()->GetSubsystem<UUGQuestService>()->Submit("Beacon")) return Fail(TEXT("reward once"));
                UGameplayStatics::GetPlayerPawn(W,0)->SetActorLocation(FVector(130,0,54));
                UI->TogglePause();
                VM->Invoke("UI.Page.QuestLog");
                if (!UI->Top()->IsRoute("UI.Page.QuestLog")) return Fail(TEXT("quest journal"));
                Shot(TEXT("QuestLog"));
                Step=55;
                return true;
            case 55:
                VM->Back();
                if (Deep)
                {
                    VM->Invoke("Settings");
                    Edit->SetMasterVolume(.5f);
                    OldMode = Edit->Mode;
                    Edit->Adjust("Mode", OldMode == 2 ? -1 : 1);
                    Edit->Apply();
                    if (!Edit->bTesting)
                        return Fail(TEXT("video preview"));
                    TrialStart = FPlatformTime::Seconds();
                    Step = 23;
                    return true;
                }
                VM->Invoke("LoadSave");
                break;
            }
            case 23:
                if (FPlatformTime::Seconds() - TrialStart < 16)
                    return true;
                if (!CheckMix(W, .5f, .5f, .5f))
                    return Fail(TEXT("paused audio"));
                if (Edit->bTesting || UGameUserSettings::GetGameUserSettings()->GetFullscreenMode() != OldMode)
                    return Fail(TEXT("paused timeout"));
                Edit->Cancel();
                VM->Back();
                VM->Invoke("LoadSave");
                Step = 24;
                return true;
            case 24: {
                auto* External = NewObject<UStarterSaveGame>();
                External->Map = TSoftObjectPtr<UWorld>(
                    FSoftObjectPath(TEXT("/Game/UniversalGameStarter/Maps/L_Playground.L_Playground")));
                External->Seconds = 42;
                if (!UGameplayStatics::SaveGameToSlot(External, TEXT("UGC_Progress_02"), 0))
                    return Fail(TEXT("external slot setup"));
                Saves->RequestSave(1);
                Step = 25;
                return true;
            }
            case 25: {
                auto* External = Cast<UStarterSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("UGC_Progress_02"), 0));
                if (!External || External->Seconds != 42)
                    return Fail(TEXT("stale overwrite"));
                Step = 6;
                return true;
            }
            case 6:
                if (!Saves->HasUnsavedProgress())
                    return Fail(TEXT("new progress should be dirty"));
                if (!Saves->RequestSave(0) || Saves->RequestSave(1))
                    return Fail(TEXT("save guard"));
                break;
            case 7:
                if (Saves->HasUnsavedProgress())
                    return Fail(TEXT("save did not clear progress flag"));
                VM->Back();
                VM->Invoke("Main");
                if (UI->Top()->IsRoute("UI.Modal.Confirm"))
                    return Fail(TEXT("redundant exit warning"));
                Step = 28;
                return true;
            case 28:
                if (!UI->Top()->IsRoute("UI.State.MainMenu"))
                    return Fail(TEXT("exit after save"));
                if (!StarterChecks::AfterPickup(W, VM))
                    return Fail(TEXT("achievement progress"));
                Step = 43;
                return true;
            case 43:
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
                Shot(TEXT("Achievements"));
#endif
                Step = 44;
                return true;
            case 44:
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
                VM->Back();
#endif
                if (Saves->Slots[0].Status != EUGCResult::Ok || !Saves->RequestLoad(0))
                    return Fail(TEXT("load"));
                Step = 8;
                return true;
            case 8: {
                if (!CheckMix(W, .7f, .7f, .7f))
                {
                    if (++MixWait<=2) return true;
                    return Fail(TEXT("audio after load"));
                }
                MixWait=0;
                auto* Pawn = UGameplayStatics::GetPlayerPawn(W, 0);
                if (!Pawn || !Saves->GetProgress<UStarterSaveGame>() ||
                    !Pawn->GetActorLocation().Equals(FVector(130, 0, 54), 1))
                    return Fail(TEXT("restore"));
                if (!Saves->GetProgress<UStarterSaveGame>()->Collected.Contains("Crystal_01"))
                    return Fail(TEXT("pickup input"));
                if (W->GetGameInstance()->GetSubsystem<UUGStoryBus>()->ReadValue("Coins")!=100 ||
                    W->GetGameInstance()->GetSubsystem<UUGQuestService>()->GetRecord("Beacon").State!=EUGQuestState::Completed ||
                    !W->GetGameInstance()->GetSubsystem<UUGDialogueService>()->History().Completed.Contains("Keeper"))
                    return Fail(TEXT("story persistence"));
                UE_LOG(LogTemp,Display,TEXT("UGC_STORY_PASS Beacon completed / Coins 100 / Keeper history"));
                Shot(TEXT("Playground"));
                break;
            }
            case 9:
                if (Saves->HasUnsavedProgress())
                    return Fail(TEXT("restored progress marked dirty"));
                Saves->MarkProgressDirty();
                UI->TogglePause();
                VM->Invoke("Main");
                if (!UI->Top()->IsRoute("UI.Modal.Confirm") || VM->Question != "ReturnQ")
                    return Fail(TEXT("missing unsaved warning"));
                UI->Decide(true);
                break;
            case 10:
                if (!UI->Top()->IsRoute("UI.State.MainMenu"))
                    return Fail(TEXT("home"));
                VM->Invoke("Quit");
                Send(EKeys::Gamepad_FaceButton_Right);
                if (!UI->Top()->IsRoute("UI.State.MainMenu"))
                    return Fail(TEXT("quit canceled"));
                UE_LOG(LogTemp, Display, TEXT("UGC_SMOKE_PASS"));
                FPlatformMisc::RequestExit(false);
                return false;
            }
            Step = Step == 27 ? 11 : Step == 30 ? 4 : Step == 26 ? 12 : Step == 55 ? 6 : Step + 1;
            return true;
        }),
        .8f);
}
static FAutoConsoleCommand Command(TEXT("UGC.Smoke"), TEXT("Run in a disposable UGC_Automation UserDir"),
                                   FConsoleCommandDelegate::CreateStatic(&Start));
} // namespace StarterSmoke
#endif
