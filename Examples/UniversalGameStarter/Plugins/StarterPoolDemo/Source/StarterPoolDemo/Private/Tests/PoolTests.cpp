#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Pooling/UAPWorldSubsystem.h"
#include "Examples/UAPExample.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

/** 对三类 Actor 循环借还，并检查跨世界、旧代次和外部销毁。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUAPReuse, "UAP.Pool.Reuse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 创建两个独立测试世界，验证容量、重复归还和跨世界拒绝路径。 */
bool FUAPReuse::RunTest(const FString&)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    auto* Other = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(Other);
    auto* Pool = World->GetSubsystem<UUAPWorldSubsystem>();
    if (!TestNotNull(TEXT("pool created"), Pool))
        return false;
    for (UClass* Type : {AUAPProjectile::StaticClass(), AUAPEffect::StaticClass(), AUAPNumber::StaticClass()})
    {
        Pool->SetCapacity(Type, 32);
        TestEqual(TEXT("prewarm"), Pool->Prewarm(Type, 32), 32);
        FUAPLease Old;
        for (int32 Round = 0; Round < 100; ++Round)
        {
            TArray<FUAPLease> Leases;
            for (int32 I = 0; I < 32; ++I)
                Leases.Add(Pool->Acquire(Type, FTransform::Identity));
            TestFalse(TEXT("capped"), Pool->Acquire(Type, FTransform::Identity).Actor.IsValid());
            TestFalse(TEXT("cross-world"), Other->GetSubsystem<UUAPWorldSubsystem>()->Release(Leases[0]));
            if (Round)
                TestFalse(TEXT("stale"), Pool->Release(Old));
            for (auto& Lease : Leases)
                if (!Pool->Release(Lease))
                    AddError(TEXT("release failed"));
            Old = Leases.Last();
            TestFalse(TEXT("duplicate"), Pool->Release(Old));
        }
        const auto Stats = Pool->GetStats(Type);
        TestEqual(TEXT("created"), Stats.Created, 32);
        TestEqual(TEXT("reused"), Stats.Reused, 3200);
        TestEqual(TEXT("idle"), Stats.Idle, 32);
        TestEqual(TEXT("active"), Stats.Active, 0);
        auto Lease = Pool->Acquire(Type, FTransform::Identity);
        Lease.Actor->Destroy();
        TestFalse(TEXT("destroyed"), Pool->Release(Lease));
        TestEqual(TEXT("active after destroy"), Pool->GetStats(Type).Active, 0);
    }
    Pool->ClearIdle();
    GEngine->DestroyWorldContext(Other);
    GEngine->DestroyWorldContext(World);
    Other->DestroyWorld(false);
    World->DestroyWorld(false);
    return true;
}
#endif
