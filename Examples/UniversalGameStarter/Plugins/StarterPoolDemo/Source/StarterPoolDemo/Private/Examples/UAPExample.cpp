#include "Examples/UAPExample.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

AUAPExample::AUAPExample()
{
    PrimaryActorTick.bCanEverTick = true;
    Shape = CreateDefaultSubobject<UStaticMeshComponent>("Shape");
    RootComponent = Shape;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Shape->SetStaticMesh(Ball.Object);
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

/** 开始新一轮生命周期，清除上次借用的状态。
 * @param Lease 当前世代的凭证，超时后用于归还。
 */
void AUAPExample::OnPoolAcquire_Implementation(FUAPLease Lease)
{
    Ticket = Lease;
    Age = 0;
    Velocity = FVector::ZeroVector;
}

/** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
void AUAPExample::OnPoolRelease_Implementation()
{
    Ticket = {};
    Velocity = FVector::ZeroVector;
    Age = 0;
}

/** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
 * @param Delta 当前帧间隔，单位秒。
 */
void AUAPExample::Tick(float Delta)
{
    Super::Tick(Delta);
    Age += Delta;
    AddActorWorldOffset(Velocity * Delta);
    if (Age >= 1.f)
        GetWorld()->GetSubsystem<UUAPWorldSubsystem>()->Release(Ticket);
}

/** 开始新一轮生命周期，清除上次借用的状态。
 * @param Lease 当前世代的凭证，超时后用于归还。
 */
void AUAPProjectile::OnPoolAcquire_Implementation(FUAPLease Lease)
{
    Super::OnPoolAcquire_Implementation(Lease);
    bHit = false;
    Velocity = GetActorForwardVector() * 460;
    SetActorScale3D(FVector(.36, .13, .13));
}

/** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
 * @param Delta 当前帧间隔，单位秒。
 */
void AUAPProjectile::Tick(float Delta)
{
    if (!bHit && Age + Delta >= 1)
    {
        bHit = true;
        auto* Pool = GetWorld()->GetSubsystem<UUAPWorldSubsystem>();
        const FTransform Hit(GetActorLocation());
        Pool->Acquire(AUAPEffect::StaticClass(), Hit);
        Pool->Acquire(AUAPNumber::StaticClass(), Hit);
    }
    Super::Tick(Delta);
}

AUAPEffect::AUAPEffect()
{
    Shape->SetVisibility(false);
    for (int32 I = 0; I < 10; ++I)
    {
        auto* Spark = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Spark%d"), I));
        Spark->SetupAttachment(Shape);
        Spark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Spark->SetStaticMesh(Shape->GetStaticMesh());
        Sparks.Add(Spark);
    }
}

/** 开始新一轮生命周期，清除上次借用的状态。
 * @param Lease 当前世代的凭证，超时后用于归还。
 */
void AUAPEffect::OnPoolAcquire_Implementation(FUAPLease Lease)
{
    Super::OnPoolAcquire_Implementation(Lease);
    for (auto& Spark : Sparks)
    {
        Spark->SetRelativeLocation(FVector::ZeroVector);
        Spark->SetVisibility(true);
    }
}
/** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
void AUAPEffect::OnPoolRelease_Implementation()
{
    for (auto& Spark : Sparks)
        Spark->SetVisibility(false);
    Super::OnPoolRelease_Implementation();
}

/** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
 * @param Delta 当前帧间隔，单位秒。
 */
void AUAPEffect::Tick(float Delta)
{
    for (int32 I = 0; I < Sparks.Num(); ++I)
    {
        const float A = 2 * PI * I / Sparks.Num();
        Sparks[I]->SetRelativeLocation(
            FVector(FMath::Cos(A) * Age * 105, 0, FMath::Sin(A) * Age * 105 - 80 * Age * Age));
        Sparks[I]->SetRelativeScale3D(FVector(.07 * (1 - Age)));
    }
    Super::Tick(Delta);
}

AUAPNumber::AUAPNumber()
{
    Shape->SetVisibility(false);
    Number = CreateDefaultSubobject<UTextRenderComponent>("Number");
    Number->SetupAttachment(Shape);
    Number->SetRelativeRotation(FRotator(0, 90, 0));
    Number->SetWorldSize(38);
    Number->SetTextRenderColor(FColor(255, 196, 77));
}

/** 开始新一轮生命周期，清除上次借用的状态。
 * @param Lease 当前世代的凭证，超时后用于归还。
 */
void AUAPNumber::OnPoolAcquire_Implementation(FUAPLease Lease)
{
    Super::OnPoolAcquire_Implementation(Lease);
    Number->SetText(FText::AsNumber(FMath::RandRange(80, 240)));
    Velocity = FVector(0, 0, 120);
}

/** 归还前清空本次的模拟或显示状态，防止下一次播放残留。 */
void AUAPNumber::OnPoolRelease_Implementation()
{
    Number->SetText(FText());
    Super::OnPoolRelease_Implementation();
}

AUAPDemo::AUAPDemo()
{
    PrimaryActorTick.bCanEverTick = true;
    Stats = CreateDefaultSubobject<UTextRenderComponent>("Counters");
    RootComponent = Stats;
    Stats->SetWorldSize(22);
    Stats->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
    Stats->SetTextRenderColor(FColor(95, 226, 191));
}

/** 启动三个示例类的异步预热并设置演示相机。 */
void AUAPDemo::BeginPlay()
{
    Super::BeginPlay();
    auto* Pool = GetWorld()->GetSubsystem<UUAPWorldSubsystem>();
    for (UClass* T : {AUAPProjectile::StaticClass(), AUAPEffect::StaticClass(), AUAPNumber::StaticClass()})
        Pool->PrewarmAsync(TSoftClassPtr<AActor>(T), 12);
    auto* Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(0, 720, 115), FRotator(0, -90, 0));
    if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        PC->bAutoManageActiveCameraTarget = false;
        PC->SetViewTarget(Camera);
    }
}

/** 按帧推进示例动画或寿命，不通过销毁对象结束动画。
 * @param Delta 当前帧间隔，单位秒。
 */
void AUAPDemo::Tick(float Delta)
{
    Super::Tick(Delta);
    Elapsed += Delta;
    if (Elapsed < .22f)
        return;
    Elapsed = 0;
    auto* Pool = GetWorld()->GetSubsystem<UUAPWorldSubsystem>();
    Pool->Acquire(AUAPProjectile::StaticClass(), FTransform(FVector(-240, 0, 60)));
    auto S = Pool->GetStats(AUAPProjectile::StaticClass());
    Stats->SetText(FText::FromString(
        FString::Printf(TEXT("PROJECTILES     created %d     reused %d     active %d     idle %d     failed %d"),
                        S.Created, S.Reused, S.Active, S.Idle, S.Failed)));
}
