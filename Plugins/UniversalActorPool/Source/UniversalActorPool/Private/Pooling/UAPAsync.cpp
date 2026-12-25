#include "Pooling/UAPWorldSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"

/** 只排队，不同步加载。@param Job 保存软引用及激活参数的值副本。 */
int32 UUAPWorldSubsystem::QueueLoad(FUAPLoadJob Job)
{
    check(IsInGameThread());
    if (bClosed || Job.Type.IsNull())
        return 0;
    Job.Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Job.Type.ToSoftObjectPath());
    if (!Job.Handle)
        return 0;
    do
    {
        LastRequest = LastRequest == MAX_int32 ? 1 : LastRequest + 1;
    } while (Jobs.Contains(LastRequest));
    Jobs.Add(LastRequest, MoveTemp(Job));
    if (!Pump.IsValid())
        Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::PumpLoads));
    return LastRequest;
}

int32 UUAPWorldSubsystem::PrewarmAsync(TSoftClassPtr<AActor> Type, int32 Count)
{
    FUAPLoadJob Job;
    Job.Target = Count;
    Job.Type = Type;
    return Count > 0 ? QueueLoad(MoveTemp(Job)) : 0;
}

int32 UUAPWorldSubsystem::AcquireAsync(TSoftClassPtr<AActor> Type, const FTransform& Transform)
{
    FUAPLoadJob Job;
    Job.Type = Type;
    Job.bBorrow = true;
    Job.Transform = Transform;
    return QueueLoad(MoveTemp(Job));
}

bool UUAPWorldSubsystem::CancelAsync(int32 RequestId)
{
    FUAPLoadJob Removed;
    if (!Jobs.RemoveAndCopyValue(RequestId, Removed))
        return false;
    Removed.Handle->CancelHandle();
    return true;
}

/**
 * 跨帧处理已完成加载的任务。SpawnActor 和蓝图回调可能重入，遍历请求号快照。
 * @param Delta 两次调度间隔；预算按帧计数，与帧时长无关。
 */
bool UUAPWorldSubsystem::PumpLoads(float Delta)
{
    if (bClosed || !GetWorld() || GetWorld()->bIsTearingDown)
    {
        Pump.Reset();
        return false;
    }
    int32 Budget = FMath::Clamp(GetDefault<UUAPSettings>()->AsyncBudget, 1, 128);
    TArray<int32> Ids;
    Jobs.GetKeys(Ids);
    Ids.Sort();
    for (int32 Id : Ids)
    {
        if (!Budget || bClosed)
            break;
        const auto* Pending = Jobs.Find(Id);
        if (!Pending || !Pending->Handle->HasLoadCompleted())
            continue;
        FUAPLoadJob Job = *Pending;
        UClass* Type = Job.Type.Get();
        auto Pool = Bucket(Type);
        FUAPLease Lease;
        bool Success = false;
        if (Pool && Job.bBorrow)
        {
            Jobs.Remove(Id);
            const int32 Before = Pool->Stats.Created;
            Lease = Acquire(Type, Job.Transform);
            Job.Created = Pool->Stats.Created - Before;
            Success = Lease.Actor.IsValid();
            --Budget;
        }
        else if (Pool)
        {
            const int32 Target = FMath::Min(Job.Target, Pool->Limit - Pool->Active.Num());
            while (Budget > 0 && Jobs.Contains(Id) && Pool->Idle.Num() < Target)
            {
                --Budget;
                if (!Prewarm(Type, Pool->Idle.Num() + 1))
                    break;
                ++Job.Created;
            }
            auto* Current = Jobs.Find(Id);
            if (!Current)
                continue;
            Current->Created = Job.Created;
            if (!Budget && Pool->Idle.Num() < Target)
                continue;
            Success = Pool->Idle.Num() >= Job.Target;
        }
        Jobs.Remove(Id);
        if (!bClosed)
            OnAsyncFinishedNative.Broadcast(Id, Success, Job.Created, Lease);
        if (!bClosed)
            OnAsyncFinished.Broadcast(Id, Success, Job.Created, Lease);
    }
    if (Jobs.Num())
        return true;
    Pump.Reset();
    return false;
}
