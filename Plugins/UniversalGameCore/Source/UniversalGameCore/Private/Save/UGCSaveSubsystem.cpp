#include "Save/UGCSaveSubsystem.h"
#include "Persistence/UGCSaveStore.h"
#include "Config/UGCDeveloperSettings.h"
#include "GameFramework/Pawn.h"
#include "Containers/Ticker.h"

using FProgressStore = TUGCSaveStore<UUGCProgressSave>;
namespace
{
FString SlotName(int32 Index)
{
    return FString::Printf(TEXT("UGC_Progress_%02d"), Index + 1);
}
TSoftObjectPtr<UWorld> CurrentMap(const UObject* Context)
{
    const UWorld* W = Context->GetWorld();
    if (!W)
        return {};
    const FString Package = UWorld::RemovePIEPrefix(W->GetOutermost()->GetName());
    return TSoftObjectPtr<UWorld>(FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package)));
}
} // namespace

void UUGCSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Slots.SetNum(FMath::Clamp(UUGCDeveloperSettings::Get()->SlotCount, 1, 12));
}

void UUGCSaveSubsystem::Deinitialize()
{
    bClosed = true;
    FTSTicker::GetCoreTicker().RemoveTicker(Timeout);
    Super::Deinitialize();
}

/** 为蓝图返回当前进度，类型不符或尚未进入游戏时为空。
 * @param Type 调用方需要的进度子类，决定输出引脚类型。
 */
UUGCProgressSave* UUGCSaveSubsystem::ReadProgress(TSubclassOf<UUGCProgressSave> Type) const
{
    return Current && Type && Current->IsA(Type) ? Current.Get() : nullptr;
}

/** 核对配置白名单和打包资源是否存在。
 * @param Map 候选地图的软引用。
 */
bool UUGCSaveSubsystem::Allowed(const TSoftObjectPtr<UWorld>& Map) const
{
    const auto* C = UUGCDeveloperSettings::Get();
    return !Map.IsNull() && (Map == C->StartMap || C->AdditionalMaps.Contains(Map)) &&
           FPackageName::DoesPackageExist(Map.GetLongPackageName());
}

bool UUGCSaveSubsystem::IsPlaying() const
{
    return Allowed(CurrentMap(this));
}

/** 解除忙碌状态并清理临时引用，允许监听者发起下一次请求。
 * @param Index 完成的槽号，-1 表示列表或无指定槽。
 * @param Result 本次操作的最终状态。
 */
void UUGCSaveSubsystem::Finish(int32 Index, EUGCResult Result)
{
    Candidate = nullptr;
    Loading = INDEX_NONE;
    bBusy = false;
    OnFinished.Broadcast(Index, Result);
}

/** 串行读取所有槽位元数据，完成时以索引 -1 广播结果。 */
void UUGCSaveSubsystem::RefreshSlots()
{
    if (bBusy)
        return;
    bBusy = true;
    Scan(0);
}

/** 当前槽读取完成后再处理下一槽，避免多个回调竞争。
 * @param Index 本次读取的槽号。
 */
void UUGCSaveSubsystem::Scan(int32 Index)
{
    if (!Slots.IsValidIndex(Index))
    {
        Finish(INDEX_NONE, EUGCResult::Ok);
        return;
    }
    FProgressStore::LoadAsync(SlotName(Index), 0, UUGCDeveloperSettings::Get()->ProgressSaveClass,
                              [Weak = TWeakObjectPtr(this), Index](EUGCResult Result, UUGCProgressSave* Save) {
                                  auto* Self = Weak.Get();
                                  if (!Self || Self->bClosed)
                                      return;
                                  auto& Slot = Self->Slots[Index];
                                  Slot = FUGCSlot();
                                  Slot.Status = Result;
                                  if (Save)
                                  {
                                      Slot.SavedAt = Save->SavedAt;
                                      Slot.Seconds = Save->Seconds;
                                      if (!Self->Allowed(Save->Map))
                                          Slot.Status = EUGCResult::Incompatible;
                                  }
                                  Self->Scan(Index + 1);
                              });
}

/** 创建空进度并打开开始地图，不覆盖已有槽位。 */
void UUGCSaveSubsystem::NewGame()
{
    if (bBusy)
        return;
    const auto* Config = UUGCDeveloperSettings::Get();
    if (!Allowed(Config->StartMap))
    {
        Finish(INDEX_NONE, EUGCResult::Failed);
        return;
    }
    Current = FProgressStore::Create(Config->ProgressSaveClass);
    if (!Current)
    {
        Finish(INDEX_NONE, EUGCResult::Failed);
        return;
    }
    StartSeconds = 0;
    MarkProgressDirty();
    OnNewGame.Broadcast();
    UGameplayStatics::OpenLevelBySoftObjectPtr(this, Config->StartMap);
}

/** 受理一次保存请求。返回 true 仅代表已受理，写盘结果见 OnFinished。
 * @param Index 从 0 开始的槽号，覆盖提示由调用方负责。
 */
bool UUGCSaveSubsystem::RequestSave(int32 Index)
{
    if (bBusy || !Slots.IsValidIndex(Index) || !IsPlaying() || !Current)
        return false;
    const FUGCSlot Expected = Slots[Index];
    if (Expected.Status != EUGCResult::Empty && Expected.Status != EUGCResult::Ok)
        return false;
    bBusy = true;
    // 写入前重新检查磁盘，防止另一个会话写入了当前版本无法读取的进度。
    FProgressStore::LoadAsync(
        SlotName(Index), 0, UUGCDeveloperSettings::Get()->ProgressSaveClass,
        [Weak = TWeakObjectPtr(this), Index, Expected](EUGCResult Result, UUGCProgressSave* Previous) {
            auto* Self = Weak.Get();
            if (!Self || Self->bClosed)
                return;
            if (Result != Expected.Status ||
                (Previous && (Previous->SavedAt != Expected.SavedAt || !Self->Allowed(Previous->Map))))
            {
                Self->Finish(Index, EUGCResult::Failed);
                Self->RefreshSlots();
                return;
            }
            if (!Self->IsPlaying())
            {
                Self->Finish(Index, EUGCResult::Failed);
                return;
            }
            Self->Candidate = DuplicateObject(Self->Current.Get(), GetTransientPackage());
            auto* Save = Self->Candidate.Get();
            Save->Map = CurrentMap(Self);
            Save->SavedAt = FDateTime::UtcNow();
            Save->Seconds = Self->StartSeconds + Self->GetWorld()->GetTimeSeconds();
            auto* Pawn = UGameplayStatics::GetPlayerPawn(Self, 0);
            if (UUGCDeveloperSettings::Get()->bRequirePawnCapture &&
                (!IsValid(Pawn) || !Pawn->Implements<UUGCSaveParticipant>()))
            {
                Self->Finish(Index, EUGCResult::Failed);
                return;
            }
            if (Pawn && Pawn->Implements<UUGCSaveParticipant>() &&
                !IUGCSaveParticipant::Execute_CaptureProgress(Pawn, Save))
            {
                Self->Finish(Index, EUGCResult::Failed);
                return;
            }
            const uint64 CapturedRevision = Self->ProgressRevision;
            FProgressStore::SaveAsync(SlotName(Index), 0, Save, [Weak, Index, CapturedRevision](bool Success) {
                auto* S = Weak.Get();
                if (!S || S->bClosed)
                    return;
                if (Success)
                {
                    S->SavedRevision = CapturedRevision;
                    auto& Slot = S->Slots[Index];
                    Slot.Status = EUGCResult::Ok;
                    Slot.SavedAt = S->Candidate->SavedAt;
                    Slot.Seconds = S->Candidate->Seconds;
                }
                S->Finish(Index, Success ? EUGCResult::Ok : EUGCResult::Failed);
            });
        });
    return true;
}

/** 校验进度、地图和数据版本后切图，等待角色就绪再恢复。
 * @param Index 从 0 开始的槽号，越界或忙碌时拒绝。
 */
bool UUGCSaveSubsystem::RequestLoad(int32 Index)
{
    if (bBusy || !Slots.IsValidIndex(Index))
        return false;
    bBusy = true;
    FProgressStore::LoadAsync(
        SlotName(Index), 0, UUGCDeveloperSettings::Get()->ProgressSaveClass,
        [Weak = TWeakObjectPtr(this), Index](EUGCResult Result, UUGCProgressSave* Save) {
            auto* Self = Weak.Get();
            if (!Self || Self->bClosed)
                return;
            if (!Save)
            {
                Self->Finish(Index, Result);
                return;
            }
            if (!Self->Allowed(Save->Map))
            {
                Self->Finish(Index, EUGCResult::Incompatible);
                return;
            }
            Self->Loading = Index;
            Self->Candidate = Save;
            Self->Timeout = FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateWeakLambda(Self,
                                                  [Weak](float) {
                                                      if (auto* S = Weak.Get(); S && S->Loading != INDEX_NONE)
                                                          S->Finish(S->Loading, EUGCResult::RestoreError);
                                                      return false;
                                                  }),
                30.f);
            UGameplayStatics::OpenLevelBySoftObjectPtr(Self, Save->Map);
        });
    return true;
}

/** 在允许的游戏地图中恢复待加载记录。没有角色时可在生成完成后重试。 */
void UUGCSaveSubsystem::PlayerReady()
{
    if (!IsPlaying())
        return;
    if (Loading == INDEX_NONE)
    {
        if (!Current)
        {
            Current = FProgressStore::Create(UUGCDeveloperSettings::Get()->ProgressSaveClass);
            MarkProgressDirty();
        }
        return;
    }
    if (!Candidate || CurrentMap(this) != Candidate->Map)
        return;
    auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!IsValid(Pawn) && UUGCDeveloperSettings::Get()->bRequirePawnCapture)
        return;
    FTSTicker::GetCoreTicker().RemoveTicker(Timeout);
    const int32 Index = Loading;
    Loading = INDEX_NONE;
    const bool Participant = IsValid(Pawn) && Pawn->Implements<UUGCSaveParticipant>();
    if ((!Participant && UUGCDeveloperSettings::Get()->bRequirePawnCapture) ||
        (Participant && !IUGCSaveParticipant::Execute_RestoreProgress(Pawn, Candidate)))
    {
        Finish(Index, EUGCResult::RestoreError);
        return;
    }
    Current = Candidate;
    SavedRevision = ProgressRevision;
    StartSeconds = Current->Seconds;
    Finish(Index, EUGCResult::Ok);
}
