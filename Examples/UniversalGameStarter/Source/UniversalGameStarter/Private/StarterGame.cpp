#include "StarterGame.h"
#include "UGInteraction.h"
#include "UGDialogue.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "EnhancedInputComponent.h"
#include "Config/UGCDeveloperSettings.h"
#include "Routing/UGCUISubsystem.h"
#include "Localization/UGCText.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "CommonInputSubsystem.h"
#include "Materials/MaterialInterface.h"
#if STARTER_WITH_UNIVERSALGAMEDATA
#include "UGDRegistry.h"
#endif
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
#include "UAchievements.h"
#endif

UStarterCameraTab::UStarterCameraTab()
{
    if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("UGCSeedAssets")))
        return;
    Title = UGC::Text("Camera");
    Label = UGC::Text("Sensitivity");
}

/** 把镜头灵敏度转为百分比，配置类不兼容时返回不可用提示。
 * @param Draft 设置服务的编辑副本。
 */
FText UStarterCameraTab::Value_Implementation(UUGCPreferencesSave* Draft) const
{
    const auto* Data = Cast<UStarterPreferences>(Draft);
    return Data ? FText::AsPercent(Data->Sensitivity) : UGC::Text("Unavailable");
}

/** 按步长调整灵敏度，保持在 20% 到 200% 之间。
 * @param Draft 当前项目偏好副本。
 * @param Direction 正数增加，负数减少。
 */
void UStarterCameraTab::Adjust_Implementation(UUGCPreferencesSave* Draft, int32 Direction)
{
    if (auto* Data = Cast<UStarterPreferences>(Draft))
        Data->Sensitivity = FMath::Clamp(Data->Sensitivity + Direction * .1f, .2f, 2.f);
}

AStarterGameMode::AStarterGameMode()
{
    DefaultPawnClass = AStarterPawn::StaticClass();
    PlayerControllerClass = AStarterController::StaticClass();
}

void AStarterController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController())
        return;
    GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>()->StartUI();
    RegisterFeatures();
    RegisterStory();
    if (auto* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/UniversalGameStarter/Audio/Ambience.Ambience")))
        Music = UGameplayStatics::SpawnSound2D(this, Sound);
}

/** 解除本关订阅并停止循环音乐。
 * @param Reason 结束播放的引擎原因。
 */
void AStarterController::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* GI = GetGameInstance())
    {
        if (auto* D=GI->GetSubsystem<UUGDialogueService>()) D->OnChanged.RemoveAll(this);
        if (auto* Saves = GI->GetSubsystem<UUGCSaveSubsystem>())
            Saves->OnNewGame.RemoveAll(this);
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
        if (auto* Ach = GI->GetSubsystem<UUAchievements>())
            Ach->OnUnlocked.RemoveDynamic(this, &ThisClass::ShowUnlock);
#endif
    }
    if (IsValid(Music))
        Music->Stop();
    Super::EndPlay(Reason);
}

AStarterPawn::AStarterPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    auto* Orb = CreateDefaultSubobject<UStaticMeshComponent>("Player");
    RootComponent = Orb;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Orb->SetStaticMesh(Mesh.Object);
    if (!IsRunningCommandlet() || !FParse::Param(FCommandLine::Get(), TEXT("UGCSeedAssets")))
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> PlayerMat(
            TEXT("/Game/UniversalGameStarter/Art/M_Player.M_Player"));
        if (PlayerMat.Succeeded())
            Orb->SetMaterial(0, PlayerMat.Object);
    }
    Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Boom = CreateDefaultSubobject<USpringArmComponent>("Boom");
    Boom->SetupAttachment(RootComponent);
    Boom->TargetArmLength = 1190;
    Boom->bDoCollisionTest = false;
    Boom->SetRelativeRotation(FRotator(-54, 0, 0));
    auto* Camera = CreateDefaultSubobject<UCameraComponent>("Camera");
    Camera->SetupAttachment(Boom);
    Camera->FieldOfView = 66;
}

void AStarterPawn::BeginPlay()
{
    Super::BeginPlay();
    if (!GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>()->IsPlaying())
    {
        SetActorTickEnabled(false);
        SetActorHiddenInGame(true);
        return;
    }
    for (TActorIterator<AActor> I(GetWorld()); I; ++I)
        if (I->ActorHasTag("Crystal_01"))
        {
            Crystal = *I;
            break;
        }
    CreateKeeper();
    Pickup = LoadObject<USoundBase>(nullptr, TEXT("/Game/UniversalGameStarter/Audio/Pickup.Pickup"));
    UpdateCrystal();
}

/** 为宿主的游戏上下文绑定增强输入。
 * @param Input 当前角色拥有的输入组件。
 */
void AStarterPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    auto* Enhanced = Cast<UEnhancedInputComponent>(Input);
    auto* Context = UUGCDeveloperSettings::Get()->GameplayContext.LoadSynchronous();
    if (!Enhanced || !Context)
        return;
    for (const auto& M : Context->GetMappings())
    {
        if (!M.Action)
            continue;
        const bool Once = M.Action->GetName().Contains(TEXT("Pause")) || M.Action->GetName().Contains(TEXT("Interact"));
        Enhanced->BindAction(M.Action, Once ? ETriggerEvent::Started : ETriggerEvent::Triggered, this,
                             &ThisClass::Action);
    }
}

/** 将增强输入的动作映射到移动、暂停或拾取操作。
 * @param Instance 含源动作和触发状态的输入实例。
 */
void AStarterPawn::Action(const FInputActionInstance& Instance)
{
    FString Name = Instance.GetSourceAction()->GetName();
    Name.RemoveFromStart(TEXT("IA_"));
    Name.RemoveFromEnd(TEXT("Pad"));
    if (Name == TEXT("Pause"))
    {
        if (auto* PC = Cast<APlayerController>(GetController()))
            PC->GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>()->TogglePause();
    }
    else if (Name == TEXT("Interact"))
    {
        if (Keeper && Keeper->Use(this)) return;
        if (!bCollected && Crystal && FVector::Dist2D(GetActorLocation(), Crystal->GetActorLocation()) < PickupRadius)
        {
            bCollected = true;
            GetGameInstance()->GetSubsystem<UUGStoryBus>()->Send("Story.Collect","Crystal_01",this);
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
            GetGameInstance()->GetSubsystem<UUAchievements>()->Unlock("GemHunter");
#endif
            GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>()->MarkProgressDirty();
            UpdateCrystal();
            if (Pickup)
                UGameplayStatics::PlaySound2D(this, Pickup);
        }
    }
    else
    {
        FVector Delta = FVector::ZeroVector;
        if (Name == TEXT("Forward"))
            Delta.X = 1;
        if (Name == TEXT("Backwards"))
            Delta.X = -1;
        if (Name == TEXT("Left"))
            Delta.Y = -1;
        if (Name == TEXT("Right"))
            Delta.Y = 1;
        AddMovementInput(FRotator(0, Boom->GetComponentRotation().Yaw, 0).RotateVector(Delta));
    }
}

/** 首次取得数值表后缓存本局参数，并按实际位移计算路程。
 * @param Delta 当前帧模拟时长，单位为秒。
 */
void AStarterPawn::Tick(float Delta)
{
    Super::Tick(Delta);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !PC->GetLocalPlayer())
        return;
#if STARTER_WITH_UNIVERSALGAMEDATA
    if (!bLoadedBalance)
    {
        auto* Data = GetGameInstance()->GetSubsystem<UUGDRegistry>();
        if (Data->GetTable("Balance"))
        {
            Speed = Data->GetNumber("MoveSpeed", Speed);
            PickupRadius = Data->GetNumber("PickupRadius", PickupRadius);
            Boom->TargetArmLength = Data->GetNumber("CameraDistance", Boom->TargetArmLength);
            bLoadedBalance = true;
        }
    }
#endif
    const FVector Before = GetActorLocation();
    auto Pos = Before + ConsumeMovementInputVector().GetClampedToMaxSize(1) * Delta * Speed;
    Pos.X = FMath::Clamp(Pos.X, -780., 780.);
    Pos.Y = FMath::Clamp(Pos.Y, -780., 780.);
    if (!Pos.Equals(GetActorLocation(), UE_KINDA_SMALL_NUMBER) && SetActorLocation(Pos))
        GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>()->MarkProgressDirty();
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    Travel += FVector::Dist2D(Before, GetActorLocation());
    const int32 Meters = FMath::FloorToInt(Travel * .01f);
    if (Meters > LastMeter)
    {
        LastMeter = Meters;
        GetGameInstance()->GetSubsystem<UUAchievements>()->RecordProgress("Trailblazer", Meters, FGuid());
    }
#endif
    float X, Y;
    PC->GetInputMouseDelta(X, Y);
    auto* Service = GetGameInstance()->GetSubsystem<UUGCSettingsSubsystem>();
    if (const auto* Prefs = Service->GetPreferences<UStarterPreferences>())
        Boom->SetRelativeRotation(FRotator(-54, Boom->GetRelativeRotation().Yaw + X * .13f * Prefs->Sensitivity, 0));
    HUDTime -= Delta;
    if (HUDTime > 0)
        return;
    HUDTime = .35f;
    const auto Keys = UGC::Bindings(PC->GetLocalPlayer());
    const auto* Common = PC->GetLocalPlayer()->GetSubsystem<UCommonInputSubsystem>();
    const bool Pad = Common && Common->GetCurrentInputType() == ECommonInputType::Gamepad;
    auto Key = [&Keys, Pad](FName Name) {
        if (Pad)
            Name = FName(*(Name.ToString() + TEXT("Pad")));
        for (const auto& Row : Keys)
            if (Row.Name == Name)
                return Row.Key.GetDisplayName().ToString();
        return FString(TEXT("?"));
    };
    FText Controls = FText::Format(UGC::Text("Controls"),
                                   FText::FromString(Key("Forward") + TEXT(" ") + Key("Left") + TEXT(" ") +
                                                     Key("Backwards") + TEXT(" ") + Key("Right")),
                                   FText::FromString(Key("Interact")), FText::FromString(Key("Pause")));
    if (const auto* ControllerUI = Cast<AStarterController>(PC);
        ControllerUI && !ControllerUI->UnlockNotice().IsEmpty())
    {
        PC->GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>()->SetHUDText(ControllerUI->UnlockNotice());
        return;
    }
    PC->GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>()->SetHUDText(FText::Format(
        FText::FromString(TEXT("{0}     /     {1}")), StoryHint(), Controls));
}

void AStarterPawn::UpdateCrystal()
{
    if (Crystal)
        Crystal->SetActorHiddenInGame(bCollected);
}

/** 把位置和已拾取物品的稳定 ID 写入项目存档。
 * @param Target 进度子系统提供的待保存副本。
 */
bool AStarterPawn::CaptureProgress_Implementation(UUGCProgressSave* Target)
{
    auto* Data = Cast<UStarterSaveGame>(Target);
    if (!Data)
        return false;
    Data->Position = GetActorLocation();
    if (bCollected)
        Data->Collected.Add("Crystal_01");
    else
        Data->Collected.Remove("Crystal_01");
    return true;
}

/** 先校验宿主进度类型，再恢复角色位置与物品显示。
 * @param Source 已完成版本校验的进度。
 */
bool AStarterPawn::RestoreProgress_Implementation(UUGCProgressSave* Source)
{
    auto* Data = Cast<UStarterSaveGame>(Source);
    if (!Data)
        return false;
    bCollected = Data->Collected.Contains("Crystal_01");
    SetActorLocation(Data->Position);
    UpdateCrystal();
    return true;
}
