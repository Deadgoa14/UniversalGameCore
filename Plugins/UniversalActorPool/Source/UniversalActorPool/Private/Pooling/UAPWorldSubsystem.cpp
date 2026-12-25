#include "Pooling/UAPWorldSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LatentActions.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

/** 按项目规则排队预热，当前帧不阻塞加载。
 * @param World 即将开始游戏的世界。
 */
void UUAPWorldSubsystem::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    for (const auto& Pair : GetDefault<UUAPSettings>()->Rules)
    {
        if (Pair.Value.Warm > 0)
            PrewarmAsync(Pair.Key, Pair.Value.Warm);
    }
}

void UUAPWorldSubsystem::Deinitialize()
{
    bClosed = true;
    FTSTicker::GetCoreTicker().RemoveTicker(Pump);
    for (auto& Pair : Jobs)
        Pair.Value.Handle->CancelHandle();
    Jobs.Reset();
    LoadedTypes.Reset();
    OnAsyncFinished.Clear();
    OnAsyncFinishedNative.Clear();
    Buckets.Reset();
    Super::Deinitialize();
}

/** 延迟创建按类隔离的池，拒绝抽象类或未实现接口的类。
 * @param Type 已加载的目标类。
 */
TSharedPtr<FUAPBucket> UUAPWorldSubsystem::Bucket(UClass* Type)
{
    check(IsInGameThread());
    if (!Type || bClosed || Type->HasAnyClassFlags(CLASS_Abstract) ||
        !Type->ImplementsInterface(UUAPPoolable::StaticClass()))
        return nullptr;
    auto& Entry = Buckets.FindOrAdd(Type);
    if (!Entry)
    {
        Entry = MakeShared<FUAPBucket>();
        LoadedTypes.Add(Type);
        if (const auto* Rule = GetDefault<UUAPSettings>()->Rules.Find(TSoftClassPtr<AActor>(Type)))
            Entry->Limit = FMath::Max(1, Rule->Capacity);
    }
    return Entry;
}

/** 调整该类的实例上限。缩容时先销毁多余空闲对象，已借出的对象在归还时处理。
 * @param Type 实现 UAPPoolable 的类。
 * @param Count 活跃与空闲实例合计上限，最少为 1。
 */
void UUAPWorldSubsystem::SetCapacity(TSubclassOf<AActor> Type, int32 Count)
{
    if (auto Pool = Bucket(Type))
    {
        Pool->Limit = FMath::Max(1, Count);
        while (Pool->Idle.Num() && Pool->Idle.Num() + Pool->Active.Num() > Pool->Limit)
            if (auto* A = Pool->Idle.Pop().Get())
                A->Destroy();
    }
}

/** 在游戏线程按容量创建临时实例，重入时也计入在建数量。
 * @param Type 待创建的类。
 * @param Pool 接收实例及统计的桶。
 */
AActor* UUAPWorldSubsystem::Spawn(UClass* Type, FUAPBucket& Pool)
{
    if (Pool.Spawning + Pool.Active.Num() + Pool.Idle.Num() >= Pool.Limit)
        return nullptr;
    TGuardValue<int32> Guard(Pool.Spawning, Pool.Spawning + 1);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    auto* A = GetWorld()->SpawnActor<AActor>(Type, FTransform::Identity, Params);
    if (!IsValid(A))
        return nullptr;
    A->OnDestroyed.AddUniqueDynamic(this, &ThisClass::Destroyed);
    ++Pool.Stats.Created;
    return A;
}

/** 隐藏归还对象，停止计时、碰撞及组件更新。
 * @param Actor 已完成业务清理的有效实例。
 */
void UUAPWorldSubsystem::Park(AActor* Actor)
{
    Actor->SetActorEnableCollision(false);
    Actor->SetActorTickEnabled(false);
    Actor->SetActorHiddenInGame(true);
    Actor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Actor->SetOwner(nullptr);
    Actor->SetInstigator(nullptr);
    auto& Timers = GetWorld()->GetTimerManager();
    Timers.ClearAllTimersForObject(Actor);
    Actor->SetLifeSpan(0);
    GetWorld()->GetLatentActionManager().RemoveActionsForObject(Actor);
    for (auto* Component : Actor->GetComponents())
    {
        Timers.ClearAllTimersForObject(Component);
        Component->SetComponentTickEnabled(false);
    }
}

/** 同步补齐空闲对象，返回本次创建数。大批量请改用 PrewarmAsync。
 * @param Type 池的 Actor 类。
 * @param Count 目标空闲数量，非新增数量。
 */
int32 UUAPWorldSubsystem::Prewarm(TSubclassOf<AActor> Type, int32 Count)
{
    auto Pool = Bucket(Type);
    if (!Pool)
        return 0;
    int32 Added = 0;
    while (Pool->Idle.Num() < Count)
    {
        auto* A = Spawn(Type, *Pool);
        if (!A)
            break;
        Park(A);
        Pool->Idle.Add(A);
        ++Added;
    }
    return Added;
}

/** 优先复用空闲对象，达到上限时返回空凭证。
 * @param Type 已加载且实现池化接口的 Actor 类。
 * @param Transform 本次激活的世界变换。
 */
FUAPLease UUAPWorldSubsystem::Acquire(TSubclassOf<AActor> Type, const FTransform& Transform)
{
    auto Pool = Bucket(Type);
    if (!Pool)
        return {};
    AActor* Actor = nullptr;
    while (!Actor && Pool->Idle.Num())
        Actor = Pool->Idle.Pop().Get();
    if (Actor)
        ++Pool->Stats.Reused;
    else
        Actor = Spawn(Type, *Pool);
    if (!Actor)
    {
        ++Pool->Stats.Failed;
        return {};
    }
    FUAPLease Lease;
    Lease.Actor = Actor;
    Lease.Generation = ++Next;
    Pool->Active.Add(Actor, Lease.Generation);
    Actor->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
    Actor->SetActorHiddenInGame(false);
    Actor->SetActorEnableCollision(Type->GetDefaultObject<AActor>()->GetActorEnableCollision());
    Actor->SetActorTickEnabled(Actor->PrimaryActorTick.bStartWithTickEnabled);
    for (auto* Component : Actor->GetComponents())
        Component->SetComponentTickEnabled(Component->PrimaryComponentTick.bStartWithTickEnabled);
    IUAPPoolable::Execute_OnPoolAcquire(Actor, Lease);
    return Resolve(Lease) ? Lease : FUAPLease();
}

/** 只在借用仍有效时返回 Actor。
 * @param Lease 延迟回调按值捕获的凭证。
 */
AActor* UUAPWorldSubsystem::Resolve(const FUAPLease& Lease)
{
    auto* A = Lease.Actor.Get();
    if (!A || !A->GetWorld() || !Lease.Generation)
        return nullptr;
    auto* Owner = A->GetWorld()->GetSubsystem<UUAPWorldSubsystem>();
    auto Pool = Owner ? Owner->Buckets.FindRef(A->GetClass()) : nullptr;
    return Pool && Pool->Active.FindRef(A) == Lease.Generation ? A : nullptr;
}

/** 核验世界和代次后回收对象。重复归还或持有过期凭证时返回 false。
 * @param Lease 当次借出时返回的原始凭证。
 */
bool UUAPWorldSubsystem::Release(const FUAPLease& Lease)
{
    check(IsInGameThread());
    auto* A = Resolve(Lease);
    if (!A || A->GetWorld() != GetWorld())
        return false;
    auto Pool = Buckets.FindRef(A->GetClass());
    Pool->Active.Remove(A);
    TGuardValue<int32> Guard(Pool->Spawning, Pool->Spawning + 1);
    IUAPPoolable::Execute_OnPoolRelease(A);
    if (!IsValid(A))
        return true;
    Park(A);
    if (Pool->Idle.Num() + Pool->Active.Num() >= Pool->Limit)
        A->Destroy();
    else
        Pool->Idle.Add(A);
    return true;
}

/** 剔除被外部销毁的对象，避免虚占容量。
 * @param Actor 收到销毁通知的池化对象。
 */
void UUAPWorldSubsystem::Destroyed(AActor* Actor)
{
    if (auto Pool = Buckets.FindRef(Actor->GetClass()))
    {
        Pool->Active.Remove(Actor);
        Pool->Idle.RemoveSwap(Actor);
    }
}

/** 读取当前世界的统计快照，不会创建池。
 * @param Type 需要检查的 Actor 类。
 */
FUAPPoolStats UUAPWorldSubsystem::GetStats(TSubclassOf<AActor> Type) const
{
    auto Pool = Buckets.FindRef(Type);
    if (!Pool)
        return {};
    auto Result = Pool->Stats;
    Result.Active = Pool->Active.Num();
    Result.Idle = Pool->Idle.Num();
    return Result;
}

/** 释放空闲实例，保留在用对象和累计统计。 */
void UUAPWorldSubsystem::ClearIdle()
{
    TArray<TWeakObjectPtr<AActor>> ToDestroy;
    for (auto& Pair : Buckets)
    {
        ToDestroy.Append(Pair.Value->Idle);
        Pair.Value->Idle.Reset();
    }
    for (const auto& Weak : ToDestroy)
        if (auto* A = Weak.Get())
            A->Destroy();
}
