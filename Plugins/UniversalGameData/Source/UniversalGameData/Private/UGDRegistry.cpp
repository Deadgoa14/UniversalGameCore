#include "UGDRegistry.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

/** 启动时仅预取数值表。@param Collection 本实例的子系统集合。 */
void UUGDRegistry::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Preload("Balance");
}

void UUGDRegistry::Deinitialize()
{
    for (auto& Item : Pending)
        if (Item.Value)
            Item.Value->CancelHandle();
    Pending.Reset();
    Cache.Reset();
    Super::Deinitialize();
}

/** 加载完成时先持有资源再释放句柄。@param TableId 配置表键。 */
bool UUGDRegistry::Preload(FName TableId)
{
    if (GetTable(TableId))
    {
        OnReady.Broadcast(TableId, true);
        return true;
    }
    if (Pending.Contains(TableId))
        return true;
    const auto Ref = GetDefault<UUGDSettings>()->Tables.FindRef(TableId);
    if (Ref.IsNull())
        return false;
    auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        Ref.ToSoftObjectPath(), FStreamableDelegate::CreateWeakLambda(this, [this, TableId, Ref] {
            if (!Pending.Contains(TableId))
                return;
            auto* Table = Ref.Get();
            FName Bad;
            if (TableId == "Balance" && !ValidateTable(Table, Bad))
            {
                UE_LOG(LogTemp, Warning, TEXT("Invalid balance row: %s"), *Bad.ToString());
                Table = nullptr;
            }
            if (Table)
                Cache.Add(TableId, Table);
            Pending.Remove(TableId);
            OnReady.Broadcast(TableId, Table != nullptr);
        }));
    if (!Handle)
        return false;
    Pending.Add(TableId, Handle);
    return true;
}

/** 只访问缓存，未完成异步加载时返回空。
 * @param TableId 项目注册的稳定表 ID。
 */
UDataTable* UUGDRegistry::GetTable(FName TableId) const
{
    return Cache.FindRef(TableId);
}

/** 一行错误即拒绝整张数值表，防止部分数据悄悄回退。
 * @param Table 传入只读 DataTable。
 * @param InvalidRow 首个坏行的 ID。
 */
bool UUGDRegistry::ValidateTable(const UDataTable* Table, FName& InvalidRow)
{
    InvalidRow = NAME_None;
    if (!Table || Table->GetRowStruct() != FUGDBalanceRow::StaticStruct() || Table->GetRowMap().IsEmpty())
        return false;
    for (auto& Pair : Table->GetRowMap())
    {
        const auto* Row = reinterpret_cast<const FUGDBalanceRow*>(Pair.Value);
        if (Pair.Key.IsNone() || !Row || !FMath::IsFinite(Row->Value) || !FMath::IsFinite(Row->Minimum) ||
            !FMath::IsFinite(Row->Maximum) || !FMath::IsWithinInclusive(Row->Value, Row->Minimum, Row->Maximum))
        {
            InvalidRow = Pair.Key;
            return false;
        }
    }
    return true;
}

/** 优先取覆盖值，缺行时保持调用者给出的安全默认值。
 * @param RowId Balance 行名。
 * @param Fallback 表尚未加载或行缺失时的值。
 */
float UUGDRegistry::GetNumber(FName RowId, float Fallback) const
{
    if (const float* Found = Overrides.Find(RowId))
        return *Found;
    FUGDBalanceRow Base;
    return Read("Balance", RowId, Base) ? Base.Value : Fallback;
}

/** 校验每个键和边界，禁止部分生效。
 * @param Values 受信来源提供的完整候选集。
 */
bool UUGDRegistry::ValidateOverrides(const TMap<FName, float>& Values) const
{
    for (auto& Item : Values)
    {
        FUGDBalanceRow Base;
        if (!Read("Balance", Item.Key, Base) || !FMath::IsFinite(Item.Value) ||
            !FMath::IsWithinInclusive(Item.Value, Base.Minimum, Base.Maximum))
            return false;
    }
    return true;
}

/** 验证后替换整个内存覆盖层，变更时通知订阅者。
 * @param Values 本次完整覆盖内容。
 */
bool UUGDRegistry::ReplaceOverrides(const TMap<FName, float>& Values)
{
    if (!ValidateOverrides(Values))
        return false;
    Overrides = Values;
    OnBalanceChanged.Broadcast();
    return true;
}
