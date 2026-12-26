#include "Settings/UGCSettingsSubsystem.h"
#include "UObject/UObjectGlobals.h"
#include "Engine/World.h"
#include "Config/UGCDeveloperSettings.h"
#include "Persistence/UGCSaveStore.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetInternationalizationLibrary.h"
#include "Sound/SoundMix.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "Kismet/KismetSystemLibrary.h"

namespace
{
bool Supported(FIntPoint Size, EWindowMode::Type Mode, FIntPoint Desktop)
{
    if (Size.X <= 0 || Size.Y <= 0 || Size.X > Desktop.X || Size.Y > Desktop.Y)
        return false;
    if (Mode == EWindowMode::WindowedFullscreen)
        return Size == Desktop;
    if (Mode == EWindowMode::Windowed)
        return true;
    TArray<FIntPoint> Modes;
    return UKismetSystemLibrary::GetSupportedFullscreenResolutions(Modes) && Modes.Contains(Size);
}
} // namespace

using FPreferenceStore = TUGCSaveStore<UUGCPreferencesSave>;
static const FString PreferenceSlot = TEXT("UGC_Preferences");

void UUGCPreferencesSave::Normalize()
{
    for (float* V : {&MasterVolume, &SFXVolume, &BGMVolume})
        *V = FMath::IsFinite(*V) ? FMath::Clamp(*V, 0.f, 1.f) : 1.f;
    const auto Codes = UUGCDeveloperSettings::Get()->CultureCodes();
    if (Culture.IsEmpty())
    {
        const FString System = FPlatformMisc::GetDefaultLanguage();
        Culture = System.StartsWith(TEXT("zh")) ? TEXT("zh-Hans") : System;
        if (!Codes.Contains(Culture))
            Culture = System.Left(2);
    }
    if (!Codes.Contains(Culture))
        Culture = TEXT("en");
}

void UUGCSettingsSubsystem::RequestCommit()
{
    Commit([Weak = TWeakObjectPtr(this)](bool bSuccess) {
        if (Weak.IsValid())
            Weak->OnPreferencesSaved.Broadcast(bSuccess);
    });
}

void UUGCSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    // Controller::BeginPlay 有时早于世界开始播放。换图完成后立即重新提交混音。
    FCoreUObjectDelegates::PostLoadMapWithWorld.AddWeakLambda(this, [this](UWorld* Loaded) {
        if (Loaded && Loaded==GetWorld() && Loaded->IsGameWorld()) WorldReady();
    });
    const auto Class = UUGCDeveloperSettings::Get()->PreferencesSaveClass;
    FPreferenceStore::LoadAsync(PreferenceSlot, 0, Class,
                                [Weak = TWeakObjectPtr(this), Class](EUGCResult Result, UUGCPreferencesSave* Data) {
                                    auto* Self = Weak.Get();
                                    if (!Self || Self->bShutdown)
                                        return;
                                    Self->bReadOnly = Result != EUGCResult::Empty && Result != EUGCResult::Ok;
                                    Self->Applied = Data ? Data : FPreferenceStore::Create(Class);
                                    if (!Self->Applied)
                                    {
                                        Self->Applied = NewObject<UUGCPreferencesSave>();
                                        Self->bReadOnly = true;
                                    }
                                    Self->Applied->Normalize();
                                    Self->bReady = true;
                                    Self->WorldReady();
                                });
}

void UUGCSettingsSubsystem::Deinitialize()
{
    FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
    bShutdown = true;
    FinishVideoPreview(false);
    Super::Deinitialize();
}

/** 音频设备或新地图准备好后，重新应用当前用户配置。 */
void UUGCSettingsSubsystem::WorldReady()
{
    if (bReady)
        ApplyRuntime(Applied, false);
}

/** 将语言、混音和动态模糊应用到当前世界，不负责写盘。
 * @param Data 经过校验的偏好或草稿。
 * @param bPreview 是否只广播预览事件。
 */
void UUGCSettingsSubsystem::ApplyRuntime(UUGCPreferencesSave* Data, bool bPreview)
{
    Data->Normalize();
    if (UKismetInternationalizationLibrary::GetCurrentCulture() != Data->Culture)
        UKismetInternationalizationLibrary::SetCurrentCulture(Data->Culture, false);
    if (auto* Blur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlur.Amount")))
        Blur->Set(Data->bMotionBlurEnabled ? -1.f : 0.f, ECVF_SetByGameSetting);
    UWorld* World = GetWorld();
    if (World && World->IsGameWorld() && World->HasBegunPlay())
    {
        const auto* Settings = UUGCDeveloperSettings::Get();
        auto* Mix = Settings->UserMix.LoadSynchronous();
        if (Mix)
        {
            if (MixWorld.Get() != World)
            {
                UGameplayStatics::PushSoundMixModifier(World, Mix);
                MixWorld = World;
            }
            auto Volume = [World, Mix](const TSoftObjectPtr<USoundClass>& Class, float Value) {
                if (auto* Group = Class.LoadSynchronous())
                    // UE 独立计算每个分类的覆盖值。递归后，子类只乘一次父级增益。
                    UGameplayStatics::SetSoundMixClassOverride(World, Mix, Group, Value, 1.f, 0.05f, true);
            };
            Volume(Settings->MasterClass, Data->MasterVolume);
            Volume(Settings->MusicClass, Data->BGMVolume);
            Volume(Settings->EffectsClass, Data->SFXVolume);
        }
    }
    (bPreview ? OnPreview : OnApplied).Broadcast(Data);
}

/** 按蓝图请求的类型返回偏好，类型不匹配返回空。
 * @param Type 所需的项目偏好子类。
 * @param bDraft true 读取编辑副本，false 读取当前已应用的数据。
 */
UUGCPreferencesSave* UUGCSettingsSubsystem::ReadPreferences(TSubclassOf<UUGCPreferencesSave> Type, bool bDraft) const
{
    auto* Data = bDraft ? Draft.Get() : Applied.Get();
    return Data && Type && Data->IsA(Type) ? Data : nullptr;
}

void UUGCSettingsSubsystem::BeginEdit()
{
    if (Applied && !Pending)
        Draft = DuplicateObject(Applied.Get(), GetTransientPackage());
}

/** 按实际派生类的默认值生成新草稿，仍可取消。 */
void UUGCSettingsSubsystem::Defaults()
{
    if (!Applied || Pending)
        return;
    Draft = FPreferenceStore::Create(Applied->GetClass());
    Preview();
}

/** 使用当前草稿试听和预览语言，不写入持久化记录。 */
void UUGCSettingsSubsystem::Preview()
{
    if (Draft)
        ApplyRuntime(Draft, true);
}

void UUGCSettingsSubsystem::PreviewSFX()
{
    if (PreviewComponent.IsValid())
        PreviewComponent->Stop();
    if (Draft && Draft->MasterVolume > 0 && Draft->SFXVolume > 0)
        if (auto* Clip = UUGCDeveloperSettings::Get()->SFXPreview.LoadSynchronous())
            PreviewComponent = UGameplayStatics::SpawnSound2D(this, Clip);
}

/** 放弃当前草稿，恢复声音、语言和显示模式。 */
void UUGCSettingsSubsystem::Cancel()
{
    if (Pending)
        return;
    FinishVideoPreview(false);
    if (PreviewComponent.IsValid())
        PreviewComponent->Stop();
    Draft = nullptr;
    WorldReady();
}

/** 临时应用新模式。即使页面被移除，15 秒未确认也会自动恢复。
 * @param Size 目标像素宽高。
 * @param Mode 窗口、全屏或无边框全屏。
 */
bool UUGCSettingsSubsystem::BeginVideoPreview(FIntPoint Size, EWindowMode::Type Mode)
{
    auto* Video = UGameUserSettings::GetGameUserSettings();
    if (!Video || bVideo)
        return false;
    TrialDesktop = Video->GetDesktopResolution();
    if (!Supported(Size, Mode, TrialDesktop))
        return false;
    Video->ConfirmVideoMode();
    Video->SetScreenResolution(Size);
    Video->SetFullscreenMode(Mode);
    Video->ApplyResolutionSettings(false);
    bVideo = true;
    TrialEnd = FPlatformTime::Seconds() + 15;
    VideoTimer = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateWeakLambda(this,
                                          [this](float) {
                                              const auto* Current = UGameUserSettings::GetGameUserSettings();
                                              if (Current && TrialDesktop == Current->GetDesktopResolution() &&
                                                  FPlatformTime::Seconds() < TrialEnd)
                                                  return true;
                                              VideoTimer.Reset();
                                              FinishVideoPreview(false);
                                              return false;
                                          }),
        .1f);
    return true;
}

/** 确认前再次检查显示器和超时状态，实际保留成功才返回 true。
 * @param bKeep 玩家是否接受试用结果。
 */
bool UUGCSettingsSubsystem::FinishVideoPreview(bool bKeep)
{
    if (!bVideo)
        return false;
    bVideo = false;
    FTSTicker::GetCoreTicker().RemoveTicker(VideoTimer);
    VideoTimer.Reset();
    if (auto* Video = UGameUserSettings::GetGameUserSettings())
    {
        const auto Desktop = Video->GetDesktopResolution();
        bKeep = bKeep && FPlatformTime::Seconds() < TrialEnd && Desktop == TrialDesktop &&
                Supported(Video->GetScreenResolution(), Video->GetFullscreenMode(), Desktop);
        if (bKeep)
        {
            Video->ConfirmVideoMode();
            Video->SaveSettings();
        }
        else
        {
            Video->RevertVideoMode();
            if (!Supported(Video->GetScreenResolution(), Video->GetFullscreenMode(), Desktop) && Desktop.X > 0 &&
                Desktop.Y > 0)
            {
                Video->SetScreenResolution(Desktop);
                Video->SetFullscreenMode(EWindowMode::WindowedFullscreen);
                Video->ConfirmVideoMode();
                Video->SaveSettings();
            }
            Video->ApplyResolutionSettings(false);
        }
        return bKeep;
    }
    return false;
}

/** 复制草稿并异步写入，成功后才替换应用中的偏好。
 * @param Done 接收本次写入是否成功，忙碌或只读时立即失败。
 */
void UUGCSettingsSubsystem::Commit(TFunction<void(bool)> Done)
{
    if (!Draft || Pending || bReadOnly)
    {
        Done(false);
        return;
    }
    Pending = DuplicateObject(Draft.Get(), GetTransientPackage());
    Pending->Normalize();
    FPreferenceStore::SaveAsync(PreferenceSlot, 0, Pending, [Weak = TWeakObjectPtr(this), Done](bool Success) {
        auto* Self = Weak.Get();
        if (!Self || Self->bShutdown)
            return;
        if (Success)
            Self->Applied = Self->Pending;
        Self->Pending = nullptr;
        if (Success)
            Self->WorldReady();
        Done(Success);
    });
}
