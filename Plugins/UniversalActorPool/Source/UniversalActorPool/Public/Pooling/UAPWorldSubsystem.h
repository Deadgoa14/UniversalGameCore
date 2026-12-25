#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/DeveloperSettings.h"
#include "UAPWorldSubsystem.generated.h"

/** 借用凭证。延迟回调应按值捕获整个凭证，不能用 Actor 指针替代代次。 */
USTRUCT(BlueprintType)
struct UNIVERSALACTORPOOL_API FUAPLease
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    TWeakObjectPtr<AActor> Actor;
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int64 Generation = 0;
};

USTRUCT(BlueprintType)
struct UNIVERSALACTORPOOL_API FUAPPoolStats
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int32 Created = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int32 Reused = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int32 Active = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int32 Idle = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Pool")
    int32 Failed = 0;
};

UINTERFACE(Blueprintable)
class UNIVERSALACTORPOOL_API UUAPPoolable : public UInterface
{
    GENERATED_BODY()
};

/** 按借用重置特效、速度、动画、委托等自定义状态。回调期间不可嵌套归还同一对象。 */
class UNIVERSALACTORPOOL_API IUAPPoolable
{
    GENERATED_BODY()
public:
    /** 每次借出都调用，在这里复位速度、伤害和特效。
     * @param Lease 仅本次借用有效的归还凭证。
     */
    UFUNCTION(BlueprintNativeEvent, Category = "Pool")
    void OnPoolAcquire(FUAPLease Lease);
    /** 清除自定义委托与临时状态，不要在回调中重复归还。 */
    UFUNCTION(BlueprintNativeEvent, Category = "Pool")
    void OnPoolRelease();
};

USTRUCT(BlueprintType)
struct FUAPRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category = "Pool", meta = (ClampMin = "1"))
    int32 Capacity = 64;
    UPROPERTY(EditAnywhere, Category = "Pool", meta = (ClampMin = "0"))
    int32 Warm = 0;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Actor Pool"))
class UNIVERSALACTORPOOL_API UUAPSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category = "Pool")
    TMap<TSoftClassPtr<AActor>, FUAPRule> Rules;
    /** 所有异步请求共用的每帧创建上限。 */
    UPROPERTY(Config, EditAnywhere, Category = "Pool", meta = (ClampMin = "1", ClampMax = "128"))
    int32 AsyncBudget = 4;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FUAPAsyncResult, int32, RequestId, bool, bSuccess, int32, Created,
                                              FUAPLease, Lease);
DECLARE_MULTICAST_DELEGATE_FourParams(FUAPNativeResult, int32, bool, int32, FUAPLease);

/** 请求存活时由 StreamableHandle 保持蓝图类及其硬依赖。 */
struct FUAPLoadJob
{
    TSoftClassPtr<AActor> Type;
    TSharedPtr<struct FStreamableHandle> Handle;
    FTransform Transform = FTransform::Identity;
    int32 Target = 0;
    int32 Created = 0;
    bool bBorrow = false;
};

struct FUAPBucket
{
    int32 Limit = 64;
    TArray<TWeakObjectPtr<AActor>> Idle;
    TMap<TWeakObjectPtr<AActor>, int64> Active;
    FUAPPoolStats Stats;
    int32 Spawning = 0;
};

/** 每个游戏世界独立拥有的 Actor 池。游戏线程调用，耗尽时返回空凭证，不回收活跃实例。 */
UCLASS()
class UNIVERSALACTORPOOL_API UUAPWorldSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    /** 按 RequestId 匹配结果。预热返回新建数，借出返回凭证。取消和切图不派发结果。 */
    UPROPERTY(BlueprintAssignable, Category = "Universal Actor Pool")
    FUAPAsyncResult OnAsyncFinished;
    FUAPNativeResult OnAsyncFinishedNative;

    /**
     * 异步加载蓝图类，按帧补齐空闲实例。达到容量但未满足请求时回报失败和实际创建数。
     * @param Type 实现 UAPPoolable 的 Actor 软类引用，必须纳入 Cook。
     * @param Count 期望池中可用的空闲数量。
     * @return 请求号，0 表示未受理。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    int32 PrewarmAsync(TSoftClassPtr<AActor> Type, int32 Count);

    /**
     * 加载完成后在游戏线程借出一个对象。先绑定 OnAsyncFinished 再调用。
     * @param Type 目标 Actor 类的软引用。
     * @param Transform 激活时的世界位置、旋转和缩放。
     * @return 请求号，0 表示未受理。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    int32 AcquireAsync(TSoftClassPtr<AActor> Type, const FTransform& Transform);

    /** 取消未完成的加载，已入池的对象保留。
     * @param RequestId 当前世界的请求号。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    bool CancelAsync(int32 RequestId);

    /** 按项目规则排队预热，当前帧不阻塞加载。
     * @param World 即将开始游戏的世界。
     */
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    /** 调整该类的实例上限。缩容时先销毁多余空闲对象，已借出的对象在归还时处理。
     * @param Type 实现 UAPPoolable 的类。
     * @param Count 活跃与空闲实例合计上限，最少为 1。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    void SetCapacity(TSubclassOf<AActor> Type, int32 Count);
    /** 同步补齐空闲对象，返回本次创建数。大批量请改用 PrewarmAsync。
     * @param Type 池的 Actor 类。
     * @param Count 目标空闲数量，非新增数量。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    int32 Prewarm(TSubclassOf<AActor> Type, int32 Count);
    /** 优先复用空闲对象，达到上限时返回空凭证。
     * @param Type 已加载且实现池化接口的 Actor 类。
     * @param Transform 本次激活的世界变换。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    FUAPLease Acquire(TSubclassOf<AActor> Type, const FTransform& Transform);
    /** 核验世界和代次后回收对象。重复归还或持有过期凭证时返回 false。
     * @param Lease 当次借出时返回的原始凭证。
     */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    bool Release(const FUAPLease& Lease);
    /** 读取当前世界的统计快照，不会创建池。
     * @param Type 需要检查的 Actor 类。
     */
    UFUNCTION(BlueprintPure, Category = "Universal Actor Pool")
    FUAPPoolStats GetStats(TSubclassOf<AActor> Type) const;
    /** 释放空闲实例，保留在用对象和累计统计。 */
    UFUNCTION(BlueprintCallable, Category = "Universal Actor Pool")
    void ClearIdle();
    /** 只在借用仍有效时返回 Actor。
     * @param Lease 延迟回调按值捕获的凭证。
     */
    UFUNCTION(BlueprintPure, Category = "Universal Actor Pool")
    static AActor* Resolve(const FUAPLease& Lease);

private:
    /** 创建软引用加载请求，交由统一帧调度器处理。
     * @param Job 按值保存的目标和参数。
     */
    int32 QueueLoad(FUAPLoadJob Job);
    /** 消费当前帧共享预算，无待处理请求时移除调度器。
     * @param Delta 两次回调间隔，单位秒。
     */
    bool PumpLoads(float Delta);
    int32 LastRequest = 0;
    FTSTicker::FDelegateHandle Pump;
    TMap<int32, FUAPLoadJob> Jobs;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UClass>> LoadedTypes;
    TMap<UClass*, TSharedPtr<FUAPBucket>> Buckets;
    /** 延迟创建按类隔离的池，拒绝抽象类或未实现接口的类。
     * @param Type 已加载的目标类。
     */
    TSharedPtr<FUAPBucket> Bucket(UClass* Type);
    /** 在游戏线程按容量创建临时实例，重入时也计入在建数量。
     * @param Type 待创建的类。
     * @param Pool 接收实例及统计的桶。
     */
    AActor* Spawn(UClass* Type, FUAPBucket& Pool);
    /** 隐藏归还对象，停止计时、碰撞及组件更新。
     * @param Actor 已完成业务清理的有效实例。
     */
    void Park(AActor* Actor);
    /** 剔除被外部销毁的对象，避免虚占容量。
     * @param Actor 收到销毁通知的池化对象。
     */
    UFUNCTION()
    void Destroyed(AActor* Actor);
    int64 Next = 0;
    bool bClosed = false;
};
