#include "StarterFeatureChecks.h"
#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "ViewModels/UGCMenuViewModel.h"
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
#include "UAchievements.h"
#endif
#if STARTER_WITH_UNIVERSALGAMEDATA
#include "UGDRegistry.h"
#endif
#if STARTER_WITH_UNIVERSALHOTUPDATE
#include "UHUpdates.h"
#endif

namespace StarterChecks
{
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
/** 注入受控平台回执，验证断线重试和不同登录账号间的隔离。 */
class FTestPlatform final : public IUAProvider
{
public:
    FString User = TEXT("Test:One");
    bool bFail = true;
    int32 Writes = 0;
    FString Account() const override { return User; }
    void Query(TFunction<void(bool, TSet<FString>)> Done) override
    {
        TSet<FString> Remote;
        if (User == TEXT("Test:One"))
            Remote.Add(TEXT("UGC_FIRST_GEM"));
        Done(true, Remote);
    }
    void Publish(const TSet<FString>& Ids, TFunction<void(bool)> Done) override
    {
        if (Ids.Contains(TEXT("UGC_FIRST_RUN")))
            ++Writes;
        Done(!bFail);
    }
};

static FUAStatus Status(UUAchievements* Service, FName Id)
{
    for (const auto& Row : Service->List())
        if (Row.Id == Id)
            return Row;
    return {};
}

/** @param Service 使用测试目录的账户服务，不访问开发者本人的存档。 */
static bool CheckAccounts(UUAchievements* Service)
{
    auto Backend = MakeShared<FTestPlatform>();
    Service->SetProvider(Backend);
    if (!Status(Service, "GemHunter").bUnlocked || !Service->Unlock("FirstRun") || Service->Unlock("FirstRun") ||
        !Status(Service, "FirstRun").bPending)
        return false;
    Backend->bFail = false;
    Service->Sync();
    if (Status(Service, "FirstRun").bPending || Backend->Writes != 2)
        return false;
    Backend->User = TEXT("Test:Two");
    Service->SetProvider(Backend);
    if (Status(Service, "GemHunter").bUnlocked)
        return false;
    const auto Event = FGuid::NewGuid();
    if (!Service->RecordProgress("Veteran", 1, Event) || Service->RecordProgress("Veteran", 1, Event) ||
        Status(Service, "Veteran").Value != 1 || !Service->RecordProgress("Trailblazer", 5, {}) ||
        Service->RecordProgress("Trailblazer", 2, {}))
        return false;
    Service->SetProvider(nullptr);
    return Service->List().Num() == 5 && Status(Service, "Veteran").Value == 0;
}
#endif

/** @param World 等待当前实例的异步表加载完成。 */
bool Ready(UWorld* World)
{
#if STARTER_WITH_UNIVERSALGAMEDATA
    return World->GetGameInstance()->GetSubsystem<UUGDRegistry>()->GetTable("Balance") != nullptr;
#else
    return true;
#endif
}

/** 启动前验证签名、范围和旧版本保护。
 * @param World 仅允许在主菜单生效。
 * @param Menu 通过玩家实际使用的命令进入更新页。
 */
bool BeforePlay(UWorld* World, UUGCMenuViewModel* Menu)
{
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    if (!CheckAccounts(World->GetGameInstance()->GetSubsystem<UUAchievements>()))
        return false;
#endif
#if STARTER_WITH_UNIVERSALGAMEDATA
    auto* Data = World->GetGameInstance()->GetSubsystem<UUGDRegistry>();
    FUGDBalanceRow Base;
    if (!Data->Read("Balance", "MoveSpeed", Base) || Base.Value != 465 || Data->GetNumber("NotAKey", 37) != 37)
        return false;
#endif
#if STARTER_WITH_UNIVERSALHOTUPDATE
    auto* Update = World->GetGameInstance()->GetSubsystem<UUHUpdates>();
    FString Envelope;
    if (!FFileHelper::LoadFileToString(Envelope,
                                       *(FPaths::ProjectContentDir() / TEXT("UniversalGameStarter/Updates/demo.json"))))
        return false;
    FString Tampered = Envelope;
    Tampered[15] = Tampered[15] == 'A' ? 'B' : 'A';
    if (Update->Stage(Tampered) != EUHResult::InvalidSignature)
        return false;
#if WITH_EDITOR
    for (const FString Stem : {TEXT("out-of-range"), TEXT("missing-row"), TEXT("wrong-schema")})
    {
        FString Bad;
        if (!FFileHelper::LoadFileToString(Bad,
                                           *(FPaths::ProjectDir() / TEXT("Tools/Tables") / (Stem + TEXT(".json")))))
            return false;
        if (Update->Stage(Bad) != (Stem == TEXT("wrong-schema") ? EUHResult::Incompatible : EUHResult::InvalidValues))
            return false;
    }
#endif
    Menu->Invoke("UI.Page.Updates");
    Menu->Invoke("Demo");
    if (Update->PendingVersion != 1 || Data->GetNumber("MoveSpeed", 0) != 465)
        return false;
    Menu->Invoke("Activate");
    if (Update->ActiveVersion != 1 || Data->GetNumber("MoveSpeed", 0) != 620 ||
        Data->GetNumber("PickupRadius", 0) != 240)
        return false;
    UE_LOG(LogTemp, Display, TEXT("UGC_UPDATE verified 465 -> 620; duplicate rejected"));
#endif
    return true;
}

bool DuringPlay(UWorld* World)
{
#if STARTER_WITH_UNIVERSALHOTUPDATE
    if (World->GetGameInstance()->GetSubsystem<UUHUpdates>()->Rollback() != EUHResult::WrongMap)
        return false;
#endif
    return true;
}

bool AfterPickup(UWorld* World, UUGCMenuViewModel* Menu)
{
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    auto* Service = World->GetGameInstance()->GetSubsystem<UUAchievements>();
    if (!Status(Service, "FirstRun").bUnlocked || !Status(Service, "GemHunter").bUnlocked || !Status(Service, "BeaconKeeper").bUnlocked ||
        Status(Service, "Veteran").Value != 1)
        return false;
    Menu->Invoke("UI.Page.Achievements");
    UE_LOG(LogTemp, Display, TEXT("UGC_ACHIEVEMENTS account, retry, dedup, pickup passed"));
#endif
    return true;
}

/** @param World 第二次启动时，验证账户持久化和已签名补丁恢复，再主动回退。 */
bool Restart(UWorld* World)
{
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    auto* Service = World->GetGameInstance()->GetSubsystem<UUAchievements>();
    if (!Status(Service, "GemHunter").bUnlocked || Status(Service, "Veteran").Value != 1)
        return false;
#endif
#if STARTER_WITH_UNIVERSALHOTUPDATE
    auto* Update = World->GetGameInstance()->GetSubsystem<UUHUpdates>();
    auto* Data = World->GetGameInstance()->GetSubsystem<UUGDRegistry>();
    if (Update->ActiveVersion != 1 || Data->GetNumber("MoveSpeed", 0) != 620 ||
        Update->Rollback() != EUHResult::RolledBack || Data->GetNumber("MoveSpeed", 0) != 465)
        return false;
    FString Replay;
    if (!FFileHelper::LoadFileToString(
            Replay, *(FPaths::ProjectContentDir() / TEXT("UniversalGameStarter/Updates/demo.json"))) ||
        Update->Stage(Replay) != EUHResult::NotNewer)
        return false;
    UE_LOG(LogTemp, Display, TEXT("UGC_UPDATE disk restore and rollback passed"));
#endif
    return true;
}
} // namespace StarterChecks
#endif
