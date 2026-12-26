#include "UGStory.h"
#include "Save/UGCSaveSubsystem.h"
#include "Engine/GameInstance.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(UGTalk, "Story.Interact");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGCollect, "Story.Collect");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGKill, "Story.Kill");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGReach, "Story.Reach");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGDeliver, "Story.Deliver");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGEscort, "Story.Escort");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGDialogueDone, "Story.Dialogue.Completed");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGAccept, "Story.Quest.Accept");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGAccepted, "Story.Quest.Accepted");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGReady, "Story.Quest.Ready");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGSubmit, "Story.Quest.Submit");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGComplete, "Story.Quest.Completed");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGFailed, "Story.Quest.Failed");
UE_DEFINE_GAMEPLAY_TAG_STATIC(UGAbandon, "Story.Quest.Abandoned");

/** 同一轮最多处理 256 个事件，阻止蓝图互相广播导致无限递归。
 * @param Event 发布到当前游戏实例的事件。
 */
bool UUGStoryBus::Publish(FUGStoryEvent Event)
{
    if (!Event.Tag.IsValid() || Event.Amount <= 0 || Pending.Num() >= 256)
        return false;
    if (!Event.Serial.IsValid()) Event.Serial = FGuid::NewGuid();
    Pending.Add(Event);
    if (bDispatching) return true;
    TGuardValue<bool> Guard(bDispatching, true);
    for (int32 I=0; I<Pending.Num(); ++I)
    {
        const auto Copy = Pending[I];
#if WITH_EDITOR
        if (Trace.Num() >= 100) Trace.RemoveAt(0);
        Trace.Add(FString::Printf(TEXT("%s   %s   ×%d"), *Copy.Tag.ToString(), *Copy.Subject.ToString(), Copy.Amount));
#endif
        OnEvent.Broadcast(Copy);
    }
    Pending.Reset();
    return true;
}

/** @param TagName 已注册的标签。 @param Subject 目标。 @param Sender 来源。 @param Amount 数量。 */
bool UUGStoryBus::Send(FName TagName, FName Subject, UObject* Sender, int32 Amount)
{
    FUGStoryEvent E;
    E.Tag = FGameplayTag::RequestGameplayTag(TagName,false);
    E.Subject = Subject;
    E.Sender = Sender;
    E.Amount = Amount;
    return Publish(E);
}

UUGCProgressSave* UUGStoryBus::Progress()
{
    auto* Saves = GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>();
    if (Saves && Saves->GetProgress()) return Saves->GetProgress();
    if (!Session) Session = NewObject<UUGCProgressSave>(this);
    return Session;
}

void UUGStoryBus::Dirty()
{
    if (auto* Saves = GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>()) Saves->MarkProgressDirty();
}

int32 UUGStoryBus::ReadValue(FName Name) { return Progress()->StoryValues.FindRef(Name); }

/** @param Name 玩家槽变量。 @param Value 只有发生变化才标记未保存。 */
void UUGStoryBus::SetValue(FName Name, int32 Value)
{
    if (Name.IsNone() || ReadValue(Name)==Value) return;
    Progress()->StoryValues.Add(Name, Value);
    Dirty();
}

bool FUGStoryLink::Allows(UUGStoryBus* Bus, const FUGStoryEvent& Event) const
{
    return (ValueKey.IsNone() || Bus->ReadValue(ValueKey)==RequiredValue) && (!Condition || Condition->Evaluate(Bus,Event));
}

/** @param Bus 事件队列。 @param Event 触发条件和蓝图动作共用的上下文。 */
void UUGFlowNode::Enter(UUGStoryBus* Bus, const FUGStoryEvent& Event) const
{
    for (UUGStoryAction* Action : Actions) if (Action) Action->Execute(Bus,Event);
    if (Emit.IsValid()) Bus->Send(Emit.GetTagName(),Subject,Event.Sender);
}

FName UUGFlowNode::Next(UUGStoryBus* Bus, const FUGStoryEvent& Event) const
{
    for (const auto& Link : Links) if (Link.Allows(Bus,Event)) return Link.Target;
    return NAME_None;
}

UUGFlowNode* UUGFlowAsset::Find(FName Id) const
{
    for (UUGFlowNode* Node : Nodes) if (Node && Node->Id==Id) return Node;
    return nullptr;
}

/** 共享的编辑器与运行时校验，拒绝有歧义的跳转。 */
FString UUGFlowAsset::ValidateFlow() const
{
    if (StoryId.IsNone() || Entry.IsNone() || !Find(Entry)) return TEXT("Missing StoryId or Entry");
    TSet<FName> Seen;
    for (UUGFlowNode* Node : Nodes)
    {
        if (!Node || !Node->IsA(NodeType()) || Node->Id.IsNone() || Seen.Contains(Node->Id))
            return TEXT("Invalid node or duplicate ID");
        Seen.Add(Node->Id);
        const FString Error = Node->Problem();
        if (!Error.IsEmpty()) return Node->Id.ToString()+TEXT("  ")+Error;
        for (const auto& Link : Node->Links)
            if (!Find(Link.Target)) return Node->Id.ToString()+TEXT("  Broken link");
    }
    return {};
}
