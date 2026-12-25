#include "UAOnline.h"
#include "Engine/GameInstance.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineAchievementsInterface.h"

/** Steam 等 OSS v1 提供方。只写已达成的项目，避免 Steam 将任意正数误判为完成。 */
class FUAOnline final : public IUAProvider
{
    TWeakObjectPtr<UGameInstance> Instance;
    FName Service;
    /** @param API 当前账户可用的成就接口。无匹配平台时返回空。 */
    FUniqueNetIdPtr GetUser(IOnlineAchievementsPtr& API) const
    {
        if (!Instance.IsValid() || !Instance->GetWorld())
            return {};
        auto* OSS = Online::GetSubsystem(Instance->GetWorld());
        if (!OSS || OSS->GetSubsystemName() != Service)
            return {};
        auto Identity = OSS->GetIdentityInterface();
        API = OSS->GetAchievementsInterface();
        if (!Identity || !API || Identity->GetLoginStatus(0) != ELoginStatus::LoggedIn)
            return {};
        return Identity->GetUniquePlayerId(0);
    }

public:
    FUAOnline(UGameInstance* GI, FName Name) : Instance(GI), Service(Name) {}
    virtual FString Account() const override
    {
        IOnlineAchievementsPtr API;
        auto Id = GetUser(API);
        return Id && Id->IsValid() ? Service.ToString() + TEXT(":") + Id->ToString() : FString();
    }
    /** @param Done 查询完成后将平台缓存转换为与本地无关的稳定 ID。 */
    virtual void Query(TFunction<void(bool, TSet<FString>)> Done) override
    {
        IOnlineAchievementsPtr API;
        auto Id = GetUser(API);
        if (!Id)
        {
            Done(false, {});
            return;
        }
        API->QueryAchievements(
            *Id,
            FOnQueryAchievementsCompleteDelegate::CreateLambda([API, Id, Done](const FUniqueNetId& Player, bool OK) {
                TArray<FOnlineAchievement> Rows;
                OK = OK && Player == *Id && API->GetCachedAchievements(Player, Rows) == EOnlineCachedResult::Success;
                TSet<FString> Remote;
                for (const auto& Row : Rows)
                    if (Row.Progress >= 100.f)
                        Remote.Add(Row.Id);
                Done(OK, MoveTemp(Remote));
            }));
    }
    /** @param Ids 已达标的后台 API 名。
     * @param Done 成功回执只覆盖本次提交的集合。
     */
    virtual void Publish(const TSet<FString>& Ids, TFunction<void(bool)> Done) override
    {
        IOnlineAchievementsPtr API;
        auto Id = GetUser(API);
        if (!Id)
        {
            Done(false);
            return;
        }
        FOnlineAchievementsWriteRef Write = MakeShared<FOnlineAchievementsWrite, ESPMode::ThreadSafe>();
        for (const FString& Key : Ids)
        {
            FOnlineAchievement Item;
            if (API->GetCachedAchievement(*Id, Key, Item) != EOnlineCachedResult::Success)
            {
                Done(false);
                return;
            }
            Write->SetFloatStat(Key, 100.f);
        }
        API->WriteAchievements(
            *Id, Write,
            FOnAchievementsWrittenDelegate::CreateLambda(
                [Done, Id, Write](const FUniqueNetId& Player, bool OK) { Done(OK && Player == *Id); }));
    }
};

TSharedPtr<IUAProvider> MakeUAOnline(UGameInstance* Instance, FName Service)
{
    return MakeShared<FUAOnline>(Instance, Service);
}
