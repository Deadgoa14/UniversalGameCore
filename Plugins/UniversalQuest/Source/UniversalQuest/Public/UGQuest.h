#pragma once
#include "CoreMinimal.h"
#include "UGStory.h"
#include "UGQuest.generated.h"

UENUM(BlueprintType)
enum class EUGQuestState : uint8 { Locked, Available, Active, Ready, Completed, Failed, Abandoned };

/** 同一阶段的目标并行计数。Subject 留空时接受该标签下的所有对象。 */
USTRUCT(BlueprintType)
struct UNIVERSALQUEST_API FUGGoal
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Quest")
    FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Quest")
    FText Label;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Quest")
    FGameplayTag Tag;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Quest")
    FName Subject;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Quest", meta=(ClampMin=1))
    int32 Count = 1;
    UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Quest")
    TObjectPtr<UUGStoryCondition> Filter;
};

/** 每个节点表示一个任务阶段，连接可按条件分支，末阶段完成后等待提交。 */
UCLASS()
class UNIVERSALQUEST_API UUGQuestStage : public UUGFlowNode
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
    TArray<FUGGoal> Goals;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest", meta=(ClampMin=0))
    float TimeLimit = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
    bool bAnyGoal = false;
    virtual FString Kind() const override { return TEXT("Stage"); }
    virtual FString Problem() const override;
};

/** 在 Content Browser 中创建的静态任务定义。 */
UCLASS(BlueprintType)
class UNIVERSALQUEST_API UUGQuest : public UUGFlowAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
    FText Title;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
    bool bRepeatable = false;
    UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Quest")
    TObjectPtr<UUGStoryCondition> Prerequisite;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
    TMap<FName,int32> RewardValues;
    UPROPERTY(EditAnywhere, Instanced, Category="Quest")
    TArray<TObjectPtr<UUGStoryAction>> Rewards;
    virtual UClass* NodeType() const override { return UUGQuestStage::StaticClass(); }
};

/** 按任务、阶段和目标 ID 存储；定义资产不保存玩家进度。 */
USTRUCT(BlueprintType)
struct UNIVERSALQUEST_API FUGQuestRecord
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Quest")
    EUGQuestState State = EUGQuestState::Available;
    UPROPERTY(BlueprintReadOnly, Category="Quest")
    FName Stage;
    UPROPERTY(BlueprintReadOnly, Category="Quest")
    TMap<FName,int32> Counts;
    UPROPERTY(BlueprintReadOnly, Category="Quest")
    float Remaining = 0;
    UPROPERTY(BlueprintReadOnly, Category="Quest")
    int32 Completions = 0;
    UPROPERTY()
    TSet<FGuid> Seen;
};

USTRUCT()
struct FUGQuestBook
{
    GENERATED_BODY()
    UPROPERTY()
    TMap<FName,FUGQuestRecord> Records;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUGQuestChanged,FName,QuestId);

/** 注册一次定义后通过游戏事件推进任务，不需要任务插件引用对话或 UI。 */
UCLASS()
class UNIVERSALQUEST_API UUGQuestService : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    /** @param Quest 显式注册的定义。同一 ID 不能指向两个不同资产。 */
    UFUNCTION(BlueprintCallable, Category="Quest")
    bool RegisterQuest(UUGQuest* Quest);
    /** @param Id 任务标识。返回副本，避免 UI 修改内部状态。 */
    UFUNCTION(BlueprintCallable, Category="Quest")
    FUGQuestRecord GetRecord(FName Id);
    /** @param Id 任务标识。 */
    UFUNCTION(BlueprintCallable, Category="Quest")
    bool Accept(FName Id);
    /** @param Id 只有待提交状态可领取奖励。 */
    UFUNCTION(BlueprintCallable, Category="Quest")
    bool Submit(FName Id);
    /** @param Id 任务标识。 @param Failed 为真时标记失败，否则主动放弃。 */
    UFUNCTION(BlueprintCallable, Category="Quest")
    bool StopQuest(FName Id, bool Failed=false);
    UPROPERTY(BlueprintAssignable, Category="Quest")
    FUGQuestChanged OnChanged;
    UPROPERTY(Transient,BlueprintReadOnly, Category="Quest")
    TMap<FName,TObjectPtr<UUGQuest>> Definitions;
private:
    UPROPERTY(Transient)
    TObjectPtr<UUGStoryBus> Bus;
    FUGQuestBook Book;
    TWeakObjectPtr<UUGCProgressSave> Slot;
    bool bValid=true;
    FTSTicker::FDelegateHandle Timer;
    void Sync();
    void SaveRecord(FName Id);
    void Advance(FName Id,UUGQuestStage* Node,const FUGStoryEvent& Event);
    void StartStage(FName Id,FName Stage,const FUGStoryEvent& Event);
    bool Tick(float Delta);
    UFUNCTION()
    void Receive(const FUGStoryEvent& Event);
};
