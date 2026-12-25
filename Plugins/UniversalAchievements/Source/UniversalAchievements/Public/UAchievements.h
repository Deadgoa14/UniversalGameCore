#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UAchievements.generated.h"

UENUM(BlueprintType)
enum class EUACountMode : uint8
{
    Add,
    Highest,
    Unlock
};

/** 成就 ID 使用行名，改文案不会导致进度丢失。PlatformId 留空时只记录本地成就。 */
USTRUCT(BlueprintType)
struct UNIVERSALACHIEVEMENTS_API FUAchievementRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    FString English;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    FString Chinese;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    int32 Target = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    EUACountMode Mode = EUACountMode::Unlock;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    FString PlatformId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
    bool bHidden = false;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Achievements"))
class UNIVERSALACHIEVEMENTS_API UUASettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category = "UA Catalog")
    TSoftObjectPtr<UDataTable> Catalog;
    UPROPERTY(Config, EditAnywhere, Category = "UA Catalog")
    FName PlatformService;
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};

/** 一个账户的一条记录。事件去重只对尚未完成的累计成就保留。 */
USTRUCT()
struct FUARecord
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Value = 0;
    UPROPERTY()
    bool bUnlocked = false;
    UPROPERTY()
    bool bPending = false;
    UPROPERTY()
    TSet<FGuid> Events;
};

/** 独立于游戏进度存档的本地账户记录。 */
UCLASS()
class UNIVERSALACHIEVEMENTS_API UUAProfile : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY()
    int32 Version = 1;
    UPROPERTY()
    FString Owner;
    UPROPERTY()
    TMap<FName, FUARecord> Records;
};

USTRUCT(BlueprintType)
struct FUAStatus
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    FName Id;
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    FText Title;
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    int32 Value = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    int32 Target = 1;
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    bool bUnlocked = false;
    UPROPERTY(BlueprintReadOnly, Category = "Achievement")
    bool bPending = false;
};

/** 平台实现负责查询和发布最终解锁。每次回调必须回到游戏线程。 */
class UNIVERSALACHIEVEMENTS_API IUAProvider
{
public:
    virtual ~IUAProvider() = default;
    /** 返回带平台前缀的登录账户，未登录时返回空。 */
    virtual FString Account() const = 0;
    /** @param Done 返回查询结果及远端已解锁的 API 名集合。 */
    virtual void Query(TFunction<void(bool, TSet<FString>)> Done) = 0;
    /** @param Ids 需提交的完整解锁列表。
     * @param Done 只在平台确认写入后报告成功。
     */
    virtual void Publish(const TSet<FString>& Ids, TFunction<void(bool)> Done) = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUAEvent, FName, Id);

/** 单本地玩家的成就服务。数据先落盘，再按已登录的平台账户查询、合并和回传。 */
UCLASS()
class UNIVERSALACHIEVEMENTS_API UUAchievements : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UPROPERTY(BlueprintAssignable, Category = "Achievement")
    FUAEvent OnUnlocked;
    UPROPERTY(BlueprintAssignable, Category = "Achievement")
    FUAEvent OnChanged;
    /** 用自定义提供方替换默认 OSS 服务，并重新绑定账户。
     * @param Provider 新平台提供方，传空回到本地模式。
     */
    void SetProvider(TSharedPtr<IUAProvider> Provider);

    /** 按目标类型累计、取最大值或一次解锁。只在新进度已落盘时返回 true。
     * @param Id 成就表的稳定行名。
     * @param Amount 正数增量或绝对最高值。
     * @param EventId 同一业务事件的稳定标识。累计型成就必须提供非零 GUID。
     */
    UFUNCTION(BlueprintCallable, Category = "Achievement")
    bool RecordProgress(FName Id, int32 Amount, FGuid EventId);
    /** @param Id 要直接解锁的成就行名。已完成时不会重复通知。 */
    UFUNCTION(BlueprintCallable, Category = "Achievement")
    bool Unlock(FName Id);
    /** 返回按 ID 排序的进度副本。未完成的隐藏成就不泄露名称。 */
    UFUNCTION(BlueprintPure, Category = "Achievement")
    TArray<FUAStatus> List() const;
    /** 主动同步当前登录账户，已有请求时不重复提交。 */
    UFUNCTION(BlueprintCallable, Category = "Achievement")
    void Sync();
    /** 仅用于为未配置平台的项目切换本地用户。
     * @param User 稳定本地用户 ID，不使用显示昵称。
     */
    UFUNCTION(BlueprintCallable, Category = "Achievement")
    bool SelectLocalUser(const FString& User);

private:
    bool Open(const FString& Account);
    bool Save(UUAProfile* Candidate);
    bool Update(FName Id, int32 Amount, FGuid EventId, bool bForce);
    bool TickSync(float Delta);
    bool Matches(uint64 Token) const;
    void Complete(bool bOK);
    UPROPERTY(Transient)
    TObjectPtr<UUAProfile> Profile;
    UPROPERTY(Transient)
    TObjectPtr<UDataTable> Definitions;
    TSharedPtr<IUAProvider> Backend;
    FTSTicker::FDelegateHandle Timer;
    FString Slot;
    bool bInFlight = false;
    bool bWaiting = false;
    uint64 Generation = 0;
    double Next = 0;
    int32 Failures = 0;
};
