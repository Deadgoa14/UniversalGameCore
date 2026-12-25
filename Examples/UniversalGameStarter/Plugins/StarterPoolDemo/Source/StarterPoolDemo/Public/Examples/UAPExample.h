#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Pooling/UAPWorldSubsystem.h"
#include "UAPExample.generated.h"

/** 演示角色的公用借用期，寿命结束后通过原始凭证归还。 */
UCLASS(Abstract)
class STARTERPOOLDEMO_API AUAPExample : public AActor, public IUAPPoolable
{
    GENERATED_BODY()
public:
    AUAPExample();
    /** 开始新一轮生命周期，清除上次借用的状态。
     * @param Lease 当前世代的凭证，超时后用于归还。
     */
    virtual void OnPoolAcquire_Implementation(FUAPLease Lease) override;
    /** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
    virtual void OnPoolRelease_Implementation() override;
    /** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
     * @param Delta 当前帧间隔，单位秒。
     */
    virtual void Tick(float Delta) override;

protected:
    FUAPLease Ticket;
    float Age = 0;
    FVector Velocity = FVector::ZeroVector;
    UPROPERTY()
    TObjectPtr<class UStaticMeshComponent> Shape;
};

UCLASS()
class STARTERPOOLDEMO_API AUAPProjectile : public AUAPExample
{
    GENERATED_BODY()
public:
    /** 开始新一轮生命周期，清除上次借用的状态。
     * @param Lease 当前世代的凭证，超时后用于归还。
     */
    virtual void OnPoolAcquire_Implementation(FUAPLease Lease) override;
    /** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
     * @param Delta 当前帧间隔，单位秒。
     */
    virtual void Tick(float Delta) override;

private:
    bool bHit = false;
};

UCLASS()
class STARTERPOOLDEMO_API AUAPEffect : public AUAPExample
{
    GENERATED_BODY()
public:
    AUAPEffect();
    /** 开始新一轮生命周期，清除上次借用的状态。
     * @param Lease 当前世代的凭证，超时后用于归还。
     */
    virtual void OnPoolAcquire_Implementation(FUAPLease Lease) override;
    /** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
    virtual void OnPoolRelease_Implementation() override;
    /** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
     * @param Delta 当前帧间隔，单位秒。
     */
    virtual void Tick(float Delta) override;

private:
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Sparks;
};

UCLASS()
class STARTERPOOLDEMO_API AUAPNumber : public AUAPExample
{
    GENERATED_BODY()
public:
    AUAPNumber();
    /** 开始新一轮生命周期，清除上次借用的状态。
     * @param Lease 当前世代的凭证，超时后用于归还。
     */
    virtual void OnPoolAcquire_Implementation(FUAPLease Lease) override;
    /** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
    virtual void OnPoolRelease_Implementation() override;

private:
    UPROPERTY()
    TObjectPtr<class UTextRenderComponent> Number;
};

/** 演示关卡驱动器，独立于核心和宿主 GameMode。 */
UCLASS()
class STARTERPOOLDEMO_API AUAPDemo : public AActor
{
    GENERATED_BODY()
public:
    AUAPDemo();
    /** 启动三个示例类的异步预热并设置演示相机。 */
    virtual void BeginPlay() override;
    /** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
     * @param Delta 当前帧间隔，单位秒。
     */
    virtual void Tick(float Delta) override;

private:
    UPROPERTY()
    TObjectPtr<UTextRenderComponent> Stats;
    float Elapsed = 0;
};
