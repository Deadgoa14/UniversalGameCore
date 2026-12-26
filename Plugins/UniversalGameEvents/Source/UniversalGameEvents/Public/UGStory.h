#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameplayTagContainer.h"
#include "Persistence/UGCGameSave.h"
#include "UGStory.generated.h"

/** 可跨系统发送的事实。重试同一事件时复用 Serial。 */
USTRUCT(BlueprintType)
struct UNIVERSALGAMEEVENTS_API FUGStoryEvent
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event")
    FGameplayTag Tag;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event")
    FName Subject;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event")
    int32 Amount = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event")
    FGuid Serial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event")
    TObjectPtr<UObject> Sender;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUGStorySignal, const FUGStoryEvent&, Event);

/** 单个 GameInstance 的事件队列，嵌套发送按先进先出顺序处理。 */
UCLASS()
class UNIVERSALGAMEEVENTS_API UUGStoryBus : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable, Category="Story")
    FUGStorySignal OnEvent;
    /** @param Event 标签、目标、增量和可选的幂等标识。 */
    UFUNCTION(BlueprintCallable, Category="Story")
    bool Publish(FUGStoryEvent Event);
    /** @param TagName 已注册事件标签。 @param Subject 业务 ID。 @param Sender 来源。 @param Amount 增量。 */
    bool Send(FName TagName, FName Subject, UObject* Sender = nullptr, int32 Amount = 1);
    /** 当前存档；独立运行尚未建立存档时使用本局临时状态。 */
    UUGCProgressSave* Progress();
    void Dirty();
    /** @param Name 槽内变量名。 */
    UFUNCTION(BlueprintPure, Category="Story")
    int32 ReadValue(FName Name);
    /** @param Name 槽内变量名。 @param Value 新值。 */
    UFUNCTION(BlueprintCallable, Category="Story")
    void SetValue(FName Name, int32 Value);
#if WITH_EDITOR
    TArray<FString> Trace;
    TMap<FName,FName> ActiveNodes;
#endif
private:
    UPROPERTY(Transient)
    TObjectPtr<UUGCProgressSave> Session;
    UPROPERTY(Transient)
    TArray<FUGStoryEvent> Pending;
    bool bDispatching = false;
};

/** 自定义条件应无副作用，选项展示和确认时都会检查。 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class UNIVERSALGAMEEVENTS_API UUGStoryCondition : public UObject
{
    GENERATED_BODY()
public:
    /** @param Bus 当前世界的状态与事件。 @param Event 本次触发上下文。 */
    UFUNCTION(BlueprintNativeEvent, Category="Story")
    bool Evaluate(UUGStoryBus* Bus, const FUGStoryEvent& Event) const;
    virtual bool Evaluate_Implementation(UUGStoryBus*, const FUGStoryEvent&) const { return false; }
};

/** 可由蓝图实现的剧情动作，禁止在共享资产对象上存放玩家进度。 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class UNIVERSALGAMEEVENTS_API UUGStoryAction : public UObject
{
    GENERATED_BODY()
public:
    /** @param Bus 当前游戏事件系统。 @param Event 触发该动作的事件。 */
    UFUNCTION(BlueprintNativeEvent, Category="Story")
    void Execute(UUGStoryBus* Bus, const FUGStoryEvent& Event) const;
    virtual void Execute_Implementation(UUGStoryBus*, const FUGStoryEvent&) const {}
};

/** 连接按数组顺序判断。未设置条件的出口可作为最后的默认分支。 */
USTRUCT(BlueprintType)
struct UNIVERSALGAMEEVENTS_API FUGStoryLink
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flow")
    FName Target;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flow")
    FText Label;
#if WITH_EDITORONLY_DATA
    UPROPERTY()
    FGuid TextId;
#endif
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flow")
    FName ValueKey;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flow")
    int32 RequiredValue = 0;
    UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Flow")
    TObjectPtr<UUGStoryCondition> Condition;
    /** @param Bus 当前存档上下文。 @param Event 触发数据。 */
    bool Allows(UUGStoryBus* Bus, const FUGStoryEvent& Event) const;
};

/** 节点只保存运行时数据，不引用 GraphEditor 类型。ID 在拖动和重新连线后保持稳定。 */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class UNIVERSALGAMEEVENTS_API UUGFlowNode : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Flow")
    FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    FText Text;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    TArray<FUGStoryLink> Links;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    FGameplayTag Emit;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    FName Subject;
    UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Flow")
    TArray<TObjectPtr<UUGStoryAction>> Actions;
#if WITH_EDITORONLY_DATA
    UPROPERTY()
    FIntPoint Position;
#endif
    /** @param Bus 当前存档上下文。 @param Event 上游事件。 */
    void Enter(UUGStoryBus* Bus, const FUGStoryEvent& Event) const;
    /** @param Bus 当前存档上下文。 @param Event 上游事件。 */
    FName Next(UUGStoryBus* Bus, const FUGStoryEvent& Event) const;
    virtual FString Kind() const { return GetClass()->GetName(); }
    virtual FString Problem() const { return {}; }
};

/** 通过“数据资产”创建具体对话或任务，运行时按稳定 ID 跳转。 */
UCLASS(Abstract, BlueprintType)
class UNIVERSALGAMEEVENTS_API UUGFlowAsset : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    FName StoryId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow")
    FName Entry;
    UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Flow")
    TArray<TObjectPtr<UUGFlowNode>> Nodes;
    virtual UClass* NodeType() const { return UUGFlowNode::StaticClass(); }
    /** @param Id 节点稳定 ID。 */
    UUGFlowNode* Find(FName Id) const;
    /** 检查缺少入口、重复 ID、非法节点及断开的出口。 */
    UFUNCTION(BlueprintPure, Category="Story")
    FString ValidateFlow() const;
};
