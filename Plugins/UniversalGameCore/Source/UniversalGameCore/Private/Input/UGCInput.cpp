#include "Input/UGCInput.h"
#include "Config/UGCDeveloperSettings.h"
#include "Localization/UGCText.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"

/** 将引擎回执转交给当前提交请求，避免重复执行回调。
 * @param SlotName 引擎键位存档名。
 * @param UserIndex 本地用户索引。
 * @param bSuccess 写盘是否成功。
 */
void UUGCInputUserSettings::OnAsyncSaveComplete(const FString& SlotName, int32 UserIndex, bool bSuccess)
{
    Super::OnAsyncSaveComplete(SlotName, UserIndex, bSuccess);
    auto Done = MoveTemp(Pending);
    if (Done)
        Done(bSuccess);
}

/** 读取当前玩家的可重绑定动作，保留设备、槽位和原键。
 * @param Player 持有 Enhanced Input 配置的本地玩家。
 */
TArray<FUGCBinding> UGC::Bindings(ULocalPlayer* Player)
{
    TArray<FUGCBinding> Out;
    auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player);
    auto* Settings = Input ? Input->GetUserSettings() : nullptr;
    if (!Settings)
        return Out;
    if (auto* Context = UUGCDeveloperSettings::Get()->GameplayContext.LoadSynchronous())
        Settings->RegisterInputMappingContext(Context);
    auto* Profile = Settings->GetActiveKeyProfile();
    if (!Profile)
        return Out;
    for (const auto& Pair : Profile->GetPlayerMappingRows())
    {
        for (const auto& Mapping : Pair.Value.Mappings)
        {
            if (!Mapping.GetDefaultKey().IsValid())
                continue;
            auto& Row = Out.AddDefaulted_GetRef();
            Row.Name = Mapping.GetMappingName();
            Row.Hardware = Mapping.GetHardwareDeviceId().HardwareDeviceIdentifier;
            Row.Label = Mapping.GetDisplayName();
            Row.Key = Row.Original = Mapping.GetCurrentKey();
            Row.Default = Mapping.GetDefaultKey();
            Row.bPad = Row.Default.IsGamepadKey();
            Row.Slot = Mapping.GetSlot();
        }
    }
    Out.Sort([](const FUGCBinding& A, const FUGCBinding& B) {
        return A.Name == B.Name ? A.Slot < B.Slot : A.Name.LexicalLess(B.Name);
    });
    return Out;
}

/** 校验设备、保留键和重复键，空文本表示允许绑定。
 * @param Rows 编辑会话的全部候选映射。
 * @param Index 正在编辑的行号。
 * @param Key 新按键。
 */
FText UGC::CanAssign(const TArray<FUGCBinding>& Rows, int32 Index, FKey Key)
{
    if (!Rows.IsValidIndex(Index) || !Key.IsValid() || Key.IsAnalog() || Key.IsGamepadKey() != Rows[Index].bPad ||
        Key == EKeys::Escape || Key == EKeys::Enter || Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Right ||
        Key == EKeys::Gamepad_FaceButton_Bottom)
        return Text("Reserved");
    for (int32 I = 0; I < Rows.Num(); ++I)
        if (I != Index && Rows[I].Key == Key && Rows[I].bPad == Rows[Index].bPad)
            return FText::Format(Text("Conflict"), Rows[I].Label);
    return FText::GetEmpty();
}

/** 先校验整批变更，再重建映射和保存。映射失败时撤销已写入的行。
 * @param Player 对应本地玩家。
 * @param Rows 待应用的键位草稿。
 * @param Done 请求完成时接收成功或失败。
 */
void UGC::CommitBindings(ULocalPlayer* Player, const TArray<FUGCBinding>& Rows, TFunction<void(bool)> Done)
{
    if (!Rows.ContainsByPredicate([](const auto& R) { return R.Key != R.Original; }))
    {
        Done(true);
        return;
    }
    auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player);
    auto* Settings = Input ? Input->GetUserSettings() : nullptr;
    auto* Typed = Cast<UUGCInputUserSettings>(Settings);
    if (!Settings || (Typed && Typed->Pending))
    {
        Done(false);
        return;
    }
    for (int32 I = 0; I < Rows.Num(); ++I)
        if (Rows[I].Key != Rows[I].Original && !CanAssign(Rows, I, Rows[I].Key).IsEmpty())
        {
            Done(false);
            return;
        }
    TArray<FMapPlayerKeyArgs> Undo;
    for (const auto& Row : Rows)
    {
        if (Row.Key == Row.Original)
            continue;
        FMapPlayerKeyArgs Args;
        Args.MappingName = Row.Name;
        Args.HardwareDeviceId = Row.Hardware;
        Args.Slot = Row.Slot;
        Args.NewKey = Row.Key;
        Args.bCreateMatchingSlotIfNeeded = false;
        FGameplayTagContainer Errors;
        Settings->MapPlayerKey(Args, Errors);
        if (!Errors.IsEmpty())
        {
            for (auto& Prev : Undo)
                Settings->MapPlayerKey(Prev, Errors);
            Input->RequestRebuildControlMappings();
            Done(false);
            return;
        }
        Args.NewKey = Row.Original;
        Undo.Add(Args);
    }
    Settings->ApplySettings();
    Input->RequestRebuildControlMappings();
    if (Typed)
    {
        Typed->Pending = MoveTemp(Done);
        Typed->AsyncSaveSettings();
    }
    else
    {
        Settings->SaveSettings();
        Done(true);
    }
}
