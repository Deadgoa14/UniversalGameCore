#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Pooling/UAPWorldSubsystem.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

namespace
{
/** 在真实编辑器帧上观察调度预算、蓝图加载、旧请求取消与租借归还。 */
class FCheckAsyncPool final : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    UWorld* World = nullptr;
    UUAPWorldSubsystem* Pool = nullptr;
    TSoftClassPtr<AActor> Type{
        FSoftObjectPath(TEXT("/Game/UniversalGameStarter/Pool/BP_PooledProjectile.BP_PooledProjectile_C"))};
    int32 Previous = 0, Cancelled = 0, Warm = 0, Borrow = 0, Target = 0;
    FUAPLease Lease;
    bool bWarmed = false;
    double Start = 0;

public:
    explicit FCheckAsyncPool(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (!Pool)
        {
            Start = FPlatformTime::Seconds();
            World = UWorld::CreateWorld(EWorldType::Game, false);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
            Pool = World->GetSubsystem<UUAPWorldSubsystem>();
            Pool->OnAsyncFinishedNative.AddLambda([this](int32 Id, bool OK, int32 Count, FUAPLease Result) {
                if (Id == Cancelled)
                    Test->AddError(TEXT("cancelled request completed"));
                if (Id == Warm)
                {
                    Test->TestEqual(TEXT("count"), Count, Target);
                    bWarmed = OK;
                }
                if (Id == Borrow)
                    Lease = Result;
            });
            Target = FMath::Min(64, GetDefault<UUAPSettings>()->AsyncBudget * 2 + 1);
            Cancelled = Pool->AcquireAsync(Type, FTransform::Identity);
            Test->TestTrue(TEXT("cancel pending borrow"), Pool->CancelAsync(Cancelled));
            Warm = Pool->PrewarmAsync(Type, Target);
            Test->TestTrue(TEXT("accepted"), Warm != 0);
            Test->TestFalse(TEXT("not synchronous"), bWarmed);
            return false;
        }
        if (Type.Get())
        {
            const int32 Now = Pool->GetStats(Type.Get()).Created;
            Test->TestTrue(TEXT("frame budget"), Now - Previous <= GetDefault<UUAPSettings>()->AsyncBudget);
            Previous = Now;
        }
        if (bWarmed && !Borrow)
            Borrow = Pool->AcquireAsync(Type, FTransform(FVector(123, 0, 0)));
        if (!Lease.Actor.IsValid() && FPlatformTime::Seconds() - Start < 12)
            return false;
        Test->TestTrue(TEXT("leased after asynchronous load"), Lease.Actor.IsValid());
        if (Lease.Actor.IsValid())
        {
            Test->TestEqual(TEXT("reuse"), Pool->GetStats(Type.Get()).Created, Target);
            Test->TestEqual(TEXT("transform"), Lease.Actor->GetActorLocation().X, 123.);
            Test->TestTrue(TEXT("release"), Pool->Release(Lease));
        }
        Pool->PrewarmAsync(Type, Target + 1);
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
        return true;
    }
};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUAPAsyncTest, "UAP.Pool.Async",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 把测试放到后续帧，确保异步加载与预热不会在调用帧内完成。 */
bool FUAPAsyncTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckAsyncPool(this));
    return true;
}
#endif
