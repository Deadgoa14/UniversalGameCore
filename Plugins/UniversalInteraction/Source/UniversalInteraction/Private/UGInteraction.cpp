#include "UGInteraction.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

/** @param User 发起者，禁止跨世界、失效及超出距离的访问。 */
bool UUGInteraction::CanUse(AActor* User) const
{
    if (!bAvailable || TargetId.IsNone() || !IsValid(User) || !IsValid(GetOwner()) || !GetWorld() ||
        GetWorld()!=User->GetWorld() || !GetWorld()->GetGameInstance() || Radius<=0 ||
        FVector::DistSquared(GetOwner()->GetActorLocation(),User->GetActorLocation())>FMath::Square(Radius)) return false;
    FUGStoryEvent E;
    E.Subject=TargetId;
    E.Sender=User;
    E.Tag=FGameplayTag::RequestGameplayTag("Story.Interact");
    return !Condition || Condition->Evaluate(GetWorld()->GetGameInstance()->GetSubsystem<UUGStoryBus>(),E);
}

/** @param User 触发事件的角色。 */
bool UUGInteraction::Use(AActor* User)
{
    if (!CanUse(User)) return false;
    if (!GetWorld()->GetGameInstance()->GetSubsystem<UUGStoryBus>()->Send("Story.Interact",TargetId,User)) return false;
    OnUsed.Broadcast(User);
    return true;
}

/** @param User 交互发起者。 @param Candidates 有界列表，无需每帧遍历场景。 */
UUGInteraction* UUGInteraction::Best(AActor* User, const TArray<UUGInteraction*>& Candidates)
{
    UUGInteraction* Result=nullptr;
    for (auto* Item : Candidates)
        if (IsValid(Item) && Item->CanUse(User) && (!Result || Item->Priority>Result->Priority ||
            (Item->Priority==Result->Priority && User->GetSquaredDistanceTo(Item->GetOwner())<User->GetSquaredDistanceTo(Result->GetOwner()))))
            Result=Item;
    return Result;
}
