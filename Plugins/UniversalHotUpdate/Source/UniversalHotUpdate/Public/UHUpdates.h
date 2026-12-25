#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UHUpdates.generated.h"

class UUGDRegistry;
class IHttpRequest;

/** 更新来源只允许项目指定的 HTTPS 地址。公钥用 Base64 编码的 DER SubjectPublicKeyInfo。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Hot Update"))
class UNIVERSALHOTUPDATE_API UUHSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category = "UH Release")
    FString Endpoint;
    UPROPERTY(Config, EditAnywhere, Category = "UH Release")
    FString PublicKey;
    UPROPERTY(Config, EditAnywhere, Category = "UH Release")
    int32 ClientBuild = 1;
    UPROPERTY(Config, EditAnywhere, Category = "UH Release")
    TSoftObjectPtr<UWorld> ActivationMap;
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};

UENUM(BlueprintType)
enum class EUHResult : uint8
{
    Idle,
    Downloading,
    Ready,
    Applied,
    RolledBack,
    Busy,
    NoEndpoint,
    TransferFailed,
    InvalidSignature,
    Incompatible,
    InvalidValues,
    NotNewer,
    NotReady,
    WrongMap,
    StorageError
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUHUpdateEvent, EUHResult, Result);

/** 只更新 Balance 数值。下载、验签与生效分开，避免一局游戏中途替换规则。 */
UCLASS()
class UNIVERSALHOTUPDATE_API UUHUpdates : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UPROPERTY(BlueprintReadOnly, Category = "Hot Update")
    int32 ActiveVersion = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Hot Update")
    int32 PendingVersion = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Hot Update")
    EUHResult LastResult = EUHResult::Idle;
    UPROPERTY(BlueprintAssignable, Category = "Hot Update")
    FUHUpdateEvent OnResult;
    FSimpleMulticastDelegate OnStateChanged;
    /** 请求配置中的地址，最大 256 KiB。成功仅进入待应用状态。 */
    UFUNCTION(BlueprintCallable, Category = "Hot Update")
    EUHResult Download();
    /** 验证离线包或平台下载渠道交付的内容。
     * @param Envelope 含 payload 与 signature 的签名 JSON，禁止直接传入裸配置。
     */
    UFUNCTION(BlueprintCallable, Category = "Hot Update")
    EUHResult Stage(const FString& Envelope);
    /** 仅在设置指定的地图切换，写盘成功后再一次性通知监听者。 */
    UFUNCTION(BlueprintCallable, Category = "Hot Update")
    EUHResult Activate();
    /** 回到上次可用版本或内置表。最低可接受的新版本号不会随回滚降低。 */
    UFUNCTION(BlueprintCallable, Category = "Hot Update")
    EUHResult Rollback();
    /** 取消传输并丢弃暂存包，不动已生效版本。 */
    UFUNCTION(BlueprintCallable, Category = "Hot Update")
    void Cancel();

    /** 验证签名、项目、平台、版本和逐行范围，不修改当前状态。
     * @param Envelope 完整签名文件。
     * @param Version 输出已验证的内容版本。
     * @param Values 成功时接收整组有效数值。
     */
    EUHResult Inspect(const FString& Envelope, int32& Version, TMap<FName, float>& Values) const;

private:
    /** 同步更新结果并通知界面。
     * @param Result 下载、校验或持久化的结果。
     */
    UFUNCTION()
    void TableReady(FName Id, bool bReady);
    EUHResult Report(EUHResult Result);
    EUHResult Commit(bool bRevert);
    void Restore();
    UPROPERTY(Transient)
    TObjectPtr<UUGDRegistry> Data;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
    FString Pending, Current, Previous;
    int32 Highest = 0;
    bool bRestored = false;
};
