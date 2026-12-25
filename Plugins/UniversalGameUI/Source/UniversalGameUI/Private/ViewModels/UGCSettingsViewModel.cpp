#include "ViewModels/UGCSettingsViewModel.h"
#include "Localization/UGCText.h"
#include "Config/UGCDeveloperSettings.h"
#include "Routing/UGCUISettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"

/** 从已生效设置创建独立草稿，重新取得按键和显示模式。
 * @param InPlayer 当前菜单所属的本地玩家。
 */
void UUGCSettingsViewModel::BeginEdit(ULocalPlayer* InPlayer)
{
    Player = InPlayer;
    Service = Player->GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>();
    Service->BeginEdit();
    Extensions.Reset();
    for (auto Class : GetDefault<UUGCUISettings>()->ExtraTabs)
        if (auto* Loaded = Class.LoadSynchronous(); Loaded && !Loaded->HasAnyClassFlags(CLASS_Abstract))
            Extensions.Add(NewObject<UUGCPreferencePage>(this, Loaded));
    Bindings = UGC::Bindings(Player);
    ReadVideo();
    UpdateDraft();
    UGC_SET_FIELD(bDirty, false);
    UGC_SET_FIELD(Notice, Service->bReadOnly ? UGC::Text("Incompatible") : FText());
}

void UUGCSettingsViewModel::ReadVideo()
{
    auto* Video = UGameUserSettings::GetGameUserSettings();
    if (!Video)
        return;
    UGC_SET_FIELD(Mode, int32(Video->GetFullscreenMode()));
    RefreshSizes(Video->GetScreenResolution());
}

/** 重建当前显示模式允许的分辨率列表。
 * @param Preferred 优先保留的像素尺寸，失效时回退。
 */
void UUGCSettingsViewModel::RefreshSizes(FIntPoint Preferred)
{
    Sizes.Reset();
    const FIntPoint Desktop = UGameUserSettings::GetGameUserSettings()->GetDesktopResolution();
    CachedDesktop = Desktop;
    if (Mode == EWindowMode::WindowedFullscreen)
        Sizes.Add(Desktop);
    else
    {
        if (Mode == EWindowMode::Fullscreen)
            UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
        else
            UKismetSystemLibrary::GetConvenientWindowedResolutions(Sizes);
        Sizes.RemoveAll([Desktop](FIntPoint P) {
            return P.X < 800 || P.Y < 450 || (Desktop.X > 0 && (P.X > Desktop.X || P.Y > Desktop.Y));
        });
        if (Preferred.X >= 800 && Preferred.Y >= 450 && Preferred.X <= Desktop.X && Preferred.Y <= Desktop.Y &&
            Mode == EWindowMode::Windowed)
            Sizes.AddUnique(Preferred);
        if (!Sizes.Num())
            Sizes.Add(Desktop.X > 0 ? Desktop : FIntPoint(1280, 720));
    }
    Sizes.Sort([](FIntPoint A, FIntPoint B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
    const int32 Found = Sizes.Find(Preferred);
    UGC_SET_FIELD(ResolutionIndex, Found == INDEX_NONE ? Sizes.Num() - 1 : Found);
}

void UUGCSettingsViewModel::CheckDisplay()
{
    auto* Video = UGameUserSettings::GetGameUserSettings();
    if (!Video || !Service || bTesting || Video->GetDesktopResolution() == CachedDesktop)
        return;
    RefreshSizes(Video->GetScreenResolution());
    Publish();
}

void UUGCSettingsViewModel::UpdateDraft()
{
    auto* Data = Service->GetPreferencesDraft();
    if (!Data)
        return;
    UGC_SET_FIELD(MasterVolume, Data->MasterVolume);
    UGC_SET_FIELD(SFXVolume, Data->SFXVolume);
    UGC_SET_FIELD(BGMVolume, Data->BGMVolume);
    UGC_SET_FIELD(Culture, Data->Culture);
    UGC_SET_FIELD(bMotionBlurEnabled, Data->bMotionBlurEnabled);
}

/** 项目扩展修改草稿后调用，同步预览、脏标记和界面通知。 */
void UUGCSettingsViewModel::MarkEdited()
{
    if (!Service || bSaving || bTesting)
        return;
    Service->Preview();
    UpdateDraft();
    UGC_SET_FIELD(Notice, FText());
    UGC_SET_FIELD(bDirty, true);
    Publish();
}

/** 设置并预览线性总增益，重复调整仍使用同一份草稿。
 * @param Value 归一化增益，0 静音，1 原音量。
 */
void UUGCSettingsViewModel::SetMasterVolume(float Value)
{
    if (!Service || bSaving || bTesting)
        return;
    if (auto* Data = Service->GetPreferencesDraft())
    {
        Data->MasterVolume = Value;
        MarkEdited();
    }
}

/** 修改当前设置项并发起预览，不直接持久化。
 * @param ID 设置项的稳定标识。
 * @param Direction 递增为 1，递减为 -1。
 */
void UUGCSettingsViewModel::Adjust(FName ID, int32 Direction)
{
    if (!Service || bSaving || bTesting || Direction == 0)
        return;
    auto* D = Service->GetPreferencesDraft();
    if (!D)
        return;
    const float Delta = Direction * 0.05f;
    if (ID == "Master")
    {
        SetMasterVolume(MasterVolume + Delta);
        return;
    }
    if (ID == "SFX")
        D->SFXVolume += Delta;
    else if (ID == "BGM")
        D->BGMVolume += Delta;
    else if (ID == "Language")
    {
        const auto Codes = UUGCDeveloperSettings::Get()->CultureCodes();
        D->Culture = Codes[(FMath::Max(0, Codes.Find(Culture)) + Codes.Num() + (Direction > 0 ? 1 : -1)) % Codes.Num()];
    }
    else if (ID == "Blur")
        D->bMotionBlurEnabled = !bMotionBlurEnabled;
    else if (ID == "Mode")
    {
        auto Previous = Sizes[ResolutionIndex];
        UGC_SET_FIELD(Mode, (Mode + 3 + Direction) % 3);
        RefreshSizes(Previous);
    }
    else if (ID == "Resolution" && Sizes.Num() && Mode != EWindowMode::WindowedFullscreen)
    {
        UGC_SET_FIELD(ResolutionIndex, (ResolutionIndex + Sizes.Num() + Direction) % Sizes.Num());
    }
    else if (ID.ToString().StartsWith(TEXT("Extra")))
    {
        const int32 I = FCString::Atoi(*ID.ToString().Mid(5));
        if (Extensions.IsValidIndex(I))
            Extensions[I]->Adjust(D, Direction);
    }
    else
        return;
    MarkEdited();
    if (ID == "SFX")
        Service->PreviewSFX();
}

/** 按默认键重新做冲突检查后重置单项。
 * @param Index 当前绑定数组中的下标。
 */
void UUGCSettingsViewModel::ResetBinding(int32 Index)
{
    if (!Bindings.IsValidIndex(Index))
        return;
    CaptureIndex = Index;
    Capture(Bindings[Index].Default);
}

/** 结束按键捕获。保留键、错误设备和冲突键均不写入映射。
 * @param Key 本次捕获的键鼠或手柄按键。
 */
void UUGCSettingsViewModel::Capture(FKey Key)
{
    const int32 I = CaptureIndex;
    CaptureIndex = INDEX_NONE;
    if (!Bindings.IsValidIndex(I))
        return;
    if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
    {
        UGC_SET_FIELD(Notice, FText());
        return;
    }
    const FText Error = UGC::CanAssign(Bindings, I, Key);
    UGC_SET_FIELD(Notice, Error);
    if (Error.IsEmpty())
    {
        Bindings[I].Key = Key;
        UGC_SET_FIELD(bDirty, true);
    }
}

/** 同时重置偏好、键位与显示模式，直到应用前均可撤销。 */
void UUGCSettingsViewModel::ResetToDefaults()
{
    if (bSaving || bTesting || !Service)
        return;
    Service->Defaults();
    for (auto& Row : Bindings)
        Row.Key = Row.Default;
    UGC_SET_FIELD(Mode, int32(EWindowMode::WindowedFullscreen));
    RefreshSizes(FIntPoint::ZeroValue);
    MarkEdited();
}

/** 退出按键捕获和显示试用，丢弃未应用的偏好。 */
void UUGCSettingsViewModel::Cancel()
{
    if (!Service || bSaving)
        return;
    bTesting = false;
    Service->Cancel();
    CaptureIndex = INDEX_NONE;
    UGC_SET_FIELD(bDirty, false);
}

/** 先检查所有键位，再按需启动视频模式确认；其余数据在确认后提交。 */
void UUGCSettingsViewModel::Apply()
{
    if (bSaving || bTesting || !bDirty || !Service || Service->bReadOnly)
        return;
    for (int32 I = 0; I < Bindings.Num(); ++I)
    {
        if (Bindings[I].Key == Bindings[I].Original)
            continue;
        const FText Error = UGC::CanAssign(Bindings, I, Bindings[I].Key);
        if (!Error.IsEmpty())
        {
            UGC_SET_FIELD(Notice, Error);
            return;
        }
    }
    auto* Video = UGameUserSettings::GetGameUserSettings();
    const auto Size = Sizes[ResolutionIndex];
    if (Mode != Video->GetFullscreenMode() ||
        (Mode != EWindowMode::WindowedFullscreen && Size != Video->GetScreenResolution()))
    {
        bTesting = Service->BeginVideoPreview(Size, EWindowMode::Type(Mode));
        Deadline = FPlatformTime::Seconds() + 15.0;
        if (!bTesting)
            UGC_SET_FIELD(Notice, UGC::Text("Failed"));
        return;
    }
    Commit();
}

/** 决定是否继续提交其他设置。
 * @param bKeep 玩家是否同意保留新显示模式。
 */
void UUGCSettingsViewModel::ConfirmVideo(bool bKeep)
{
    if (!bTesting)
        return;
    bTesting = false;
    const bool Accepted = Service->FinishVideoPreview(bKeep);
    ReadVideo();
    if (Accepted)
        Commit();
    else
        Publish();
}

/** 键位成功写入后再提交用户偏好，各自保留重试基准。 */
void UUGCSettingsViewModel::Commit()
{
    UGC_SET_FIELD(bSaving, true);
    UGC_SET_FIELD(Notice, UGC::Text("Busy"));
    const auto Weak = TWeakObjectPtr(this);
    UGC::CommitBindings(Player, Bindings, [Weak](bool bInput) {
        auto* VM = Weak.Get();
        if (!VM)
            return;
        auto Complete = [Weak](bool bOK) {
            auto* Self = Weak.Get();
            if (!Self)
                return;
            Self->SetField(Self->bSaving, false, TEXT("bSaving"));
            Self->SetField(Self->bDirty, !bOK, TEXT("bDirty"));
            Self->SetField(Self->Notice, UGC::Text(bOK ? "Applied" : "Failed"), TEXT("Notice"));
            Self->Publish();
        };
        if (!bInput)
        {
            Complete(false);
            return;
        }
        // 键位与偏好分开写盘。偏好失败后重试也必须以最新键位为基准。
        for (auto& Row : VM->Bindings)
            Row.Original = Row.Key;
        VM->Service->Commit(Complete);
    });
}
