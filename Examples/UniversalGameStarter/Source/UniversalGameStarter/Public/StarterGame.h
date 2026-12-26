#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Save/UGCSaveSubsystem.h"
#include "ViewModels/UGCSettingsViewModel.h"
#include "UGStory.h"
#include "StarterGame.generated.h"

/** 宿主自己的数据类型。核心插件不引用这些类。 */
UCLASS(Blueprintable)
class UStarterSaveGame : public UUGCProgressSave
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadWrite, Category = "Sample")
    FVector Position = FVector::ZeroVector;
    UPROPERTY(BlueprintReadWrite, Category = "Sample")
    TSet<FName> Collected;
    virtual bool IsPayloadValid_Implementation() const override
    {
        return !Position.ContainsNaN() && Position.Size() < 100000;
    }
};

UCLASS(Blueprintable)
class UStarterPreferences : public UUGCPreferencesSave
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sample")
    float Sensitivity = 1;
};

/** 仅在项目目录注册的额外设置页。 */
UCLASS()
class UStarterCameraTab : public UUGCPreferencePage
{
    GENERATED_BODY()
public:
    UStarterCameraTab();
    /** 把镜头灵敏度转为百分比，配置类不兼容时返回不可用提示。
     * @param Draft 设置服务的编辑副本。
     */
    virtual FText Value_Implementation(UUGCPreferencesSave* Draft) const override;
    /** 按步长调整灵敏度，保持在 20% 到 200% 之间。
     * @param Draft 当前项目偏好副本。
     * @param Direction 正数增加，负数减少。
     */
    virtual void Adjust_Implementation(UUGCPreferencesSave* Draft, int32 Direction) override;
};

UCLASS()
class AStarterController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    /** 解除本关订阅并停止循环音乐。
     * @param Reason 结束播放的引擎原因。
     */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    FText UnlockNotice() const;

private:
    /** 为当前本地玩家注册已启用的功能页，避免核心插件反向依赖宿主。 */
    void RegisterFeatures();
    /** 接入示例独有的对话、日志和历史页面。 */
    void RegisterStory();
    UFUNCTION()
    void RefreshDialogue();
    /** 在 HUD 短暂显示第一次解锁的成就名。
     * @param Id 来自成就表的行名。
     */
    UFUNCTION()
    void ShowUnlock(FName Id);
    void RefreshFeaturePage();
    FText Banner;
    double BannerUntil = 0;
    UPROPERTY(Transient)
    TObjectPtr<class UAudioComponent> Music;
};

UCLASS()
class AStarterGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AStarterGameMode();
};

/** 顶视练习场。资产与玩法均由宿主负责。 */
UCLASS()
class AStarterPawn : public APawn, public IUGCSaveParticipant
{
    GENERATED_BODY()
public:
    AStarterPawn();
    virtual void BeginPlay() override;
    /** 首次取得数值表后缓存本局参数，并按实际位移计算路程。
     * @param Delta 当前帧模拟时长，单位为秒。
     */
    virtual void Tick(float Delta) override;
    /** 为宿主的游戏上下文绑定增强输入。
     * @param Input 当前角色拥有的输入组件。
     */
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    /** 把位置和已拾取物品的稳定 ID 写入项目存档。
     * @param Target 进度子系统提供的待保存副本。
     */
    virtual bool CaptureProgress_Implementation(UUGCProgressSave* Target) override;
    /** 先校验宿主进度类型，再恢复角色位置与物品显示。
     * @param Source 已完成版本校验的进度。
     */
    virtual bool RestoreProgress_Implementation(UUGCProgressSave* Source) override;

private:
    /** 将增强输入的动作映射到移动、暂停或拾取操作。
     * @param Instance 含源动作和触发状态的输入实例。
     */
    void Action(const struct FInputActionInstance& Instance);
    void UpdateCrystal();
    void CreateKeeper();
    FText StoryHint();
    UPROPERTY(Transient)
    TObjectPtr<class UUGInteraction> Keeper;
    UFUNCTION()
    void TalkToKeeper(AActor* User);
    UFUNCTION()
    void OnStoryEvent(const struct FUGStoryEvent& Event);
    UPROPERTY()
    TObjectPtr<class USpringArmComponent> Boom;
    UPROPERTY()
    TObjectPtr<AActor> Crystal;
    UPROPERTY()
    TObjectPtr<class USoundBase> Pickup;
    bool bCollected = false;
    float HUDTime = 0;
    float Speed = 465.f;
    float PickupRadius = 190.f;
    float Travel = 0;
    int32 LastMeter = 0;
    bool bLoadedBalance = false;
};
