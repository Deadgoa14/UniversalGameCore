#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UGStory.h"
#include "UGInteraction.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUGUsed, AActor*, User);

/** 给任意 NPC 或物品添加该组件。相同距离优先选择 Priority 较高的目标。 */
UCLASS(ClassGroup=Universal, meta=(BlueprintSpawnableComponent))
class UNIVERSALINTERACTION_API UUGInteraction : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
    FName TargetId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
    FText Prompt;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin=1))
    float Radius = 180;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
    int32 Priority = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
    bool bAvailable = true;
    UPROPERTY(EditAnywhere, Instanced, Category="Interaction")
    TObjectPtr<UUGStoryCondition> Condition;
    UPROPERTY(BlueprintAssignable, Category="Interaction")
    FUGUsed OnUsed;
    /** @param User 交互发起者，执行前重新验证世界、距离与条件。 */
    UFUNCTION(BlueprintCallable, Category="Interaction")
    bool Use(AActor* User);
    /** @param User 搜索中心。 @param Candidates 宿主通过触发器或查询提供的候选列表。 */
    UFUNCTION(BlueprintPure, Category="Interaction")
    static UUGInteraction* Best(AActor* User, const TArray<UUGInteraction*>& Candidates);
private:
    bool CanUse(AActor* User) const;
};
