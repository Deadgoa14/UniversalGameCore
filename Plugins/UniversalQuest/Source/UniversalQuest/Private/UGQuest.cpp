#include "UGQuest.h"
#include "JsonObjectConverter.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Save/UGCSaveSubsystem.h"

namespace
{
const FName BookKey("UniversalQuest.v1");
FName StateKey(FName Id) { return FName(*(TEXT("Quest.")+Id.ToString())); }
}

/** 空目标只允许在限时生存阶段使用。 */
FString UUGQuestStage::Problem() const
{
    if (Goals.IsEmpty() && TimeLimit<=0) return TEXT("Add a goal or survival timer");
    TSet<FName> Keys;
    for (const auto& Goal:Goals)
    {
        if (Goal.Id.IsNone() || Keys.Contains(Goal.Id) || !Goal.Tag.IsValid() || Goal.Count<1) return TEXT("Invalid objective");
        Keys.Add(Goal.Id);
    }
    return {};
}

/** @param Collection 确保事件队列先初始化。 */
void UUGQuestService::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UUGStoryBus>();
    Bus=GetGameInstance()->GetSubsystem<UUGStoryBus>();
    Bus->OnEvent.AddDynamic(this,&ThisClass::Receive);
    Timer=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&ThisClass::Tick),0.2f);
}

void UUGQuestService::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(Timer);
    if (Bus) Bus->OnEvent.RemoveAll(this);
    Super::Deinitialize();
}

/** 换槽后惰性恢复，不把上一局的数据带到新游戏。无法解析的记录禁止改写。 */
void UUGQuestService::Sync()
{
    auto* Current=Bus->Progress();
    if (Slot.Get()==Current) return;
    Slot=Current;
    Book={};
    const auto* Data=Current->ModuleData.Find(BookKey);
    bValid=!Data || FJsonObjectConverter::JsonObjectStringToUStruct(*Data,&Book);
    if (!bValid) Book={};
}

/** @param Id 变更的任务，先记录再通知，避免重入导致重复领奖。 */
void UUGQuestService::SaveRecord(FName Id)
{
    const auto& R=Book.Records.FindChecked(Id);
    FString Json;
    FJsonObjectConverter::UStructToJsonObjectString(Book,Json,0,0,0,nullptr,false);
    Slot->ModuleData.Add(BookKey,Json);
    Bus->SetValue(StateKey(Id),static_cast<int32>(R.State));
    Bus->Dirty();
#if WITH_EDITOR
    Bus->ActiveNodes.Add(Id,R.Stage);
#endif
    OnChanged.Broadcast(Id);
}

bool UUGQuestService::RegisterQuest(UUGQuest* Quest)
{
    if (!IsValid(Quest) || !Quest->ValidateFlow().IsEmpty()) return false;
    if (auto* Existing=Definitions.Find(Quest->StoryId)) return Existing->Get()==Quest;
    Definitions.Add(Quest->StoryId,Quest);
    return true;
}

/** @param Id 未注册、前置条件未满足或存档异常时返回 Locked。 */
FUGQuestRecord UUGQuestService::GetRecord(FName Id)
{
    Sync();
    auto R=Book.Records.FindRef(Id);
    auto* Q=Definitions.FindRef(Id).Get();
    if (!bValid || !Q || (R.State==EUGQuestState::Available && Q->Prerequisite && !Q->Prerequisite->Evaluate(Bus,{})))
        R.State=EUGQuestState::Locked;
    return R;
}

/** @param Id 任务。 @param Stage 新阶段。 @param Event 触发进入的上下文。 */
void UUGQuestService::StartStage(FName Id,FName Stage,const FUGStoryEvent& Event)
{
    auto* Node=Cast<UUGQuestStage>(Definitions[Id]->Find(Stage));
    if (!Node) return;
    auto& R=Book.Records.FindChecked(Id);
    R.Stage=Stage;
    R.Counts.Reset();
    R.Remaining=Node->TimeLimit;
    SaveRecord(Id);
    Node->Enter(Bus,Event);
}

/** @param Id 接受新任务或开启下一轮可重复任务。 */
bool UUGQuestService::Accept(FName Id)
{
    auto Previous=GetRecord(Id);
    auto* Q=Definitions.FindRef(Id).Get();
    if (!Q || !bValid || Previous.State==EUGQuestState::Active || Previous.State==EUGQuestState::Ready ||
        Previous.State==EUGQuestState::Locked || (Previous.State==EUGQuestState::Completed && !Q->bRepeatable) ||
        (Q->Prerequisite && !Q->Prerequisite->Evaluate(Bus,{}))) return false;
    auto& R=Book.Records.Add(Id);
    R.State=EUGQuestState::Active;
    R.Completions=Previous.Completions;
    StartStage(Id,Q->Entry,{});
    Bus->Send("Story.Quest.Accepted",Id,this);
    return true;
}

/** @param Id 任务。 @param Failed 失败和主动放弃发送不同的通知。 */
bool UUGQuestService::StopQuest(FName Id,bool Failed)
{
    auto R=GetRecord(Id);
    if (R.State!=EUGQuestState::Active && R.State!=EUGQuestState::Ready) return false;
    Book.Records[Id].State=Failed?EUGQuestState::Failed:EUGQuestState::Abandoned;
    SaveRecord(Id);
    Bus->Send(Failed?"Story.Quest.Failed":"Story.Quest.Abandoned",Id,this);
    return true;
}

/** @param Id 状态先切到已完成，再执行外部奖励回调。 */
bool UUGQuestService::Submit(FName Id)
{
    if (GetRecord(Id).State!=EUGQuestState::Ready) return false;
    auto* Q=Definitions[Id].Get();
    auto& R=Book.Records[Id];
    R.State=EUGQuestState::Completed;
    ++R.Completions;
    for (const auto& Pair:Q->RewardValues)
        Bus->SetValue(Pair.Key,int32(FMath::Clamp<int64>(int64(Bus->ReadValue(Pair.Key))+Pair.Value,MIN_int32,MAX_int32)));
    SaveRecord(Id);
    FUGStoryEvent E;
    E.Subject=Id;
    E.Tag=FGameplayTag::RequestGameplayTag("Story.Quest.Completed");
    E.Sender=this;
    for (UUGStoryAction* Action:Q->Rewards) if (Action) Action->Execute(Bus,E);
    Bus->Publish(E);
    return true;
}

/** @param Event 依据标签、目标和可扩展过滤条件匹配。每个事件最多推进同一任务的一个阶段。 */
void UUGQuestService::Receive(const FUGStoryEvent& Event)
{
    Sync();
    if (!bValid) return;
    if (Event.Tag.GetTagName()=="Story.Quest.Accept") { Accept(Event.Subject); return; }
    if (Event.Tag.GetTagName()=="Story.Quest.Submit") { Submit(Event.Subject); return; }
    TArray<FName> Ids;
    Book.Records.GetKeys(Ids);
    for (auto Id:Ids)
    {
        auto* Q=Definitions.FindRef(Id).Get();
        auto R=Book.Records.FindRef(Id);
        if (!Q || R.State!=EUGQuestState::Active || R.Seen.Contains(Event.Serial)) continue;
        auto* Node=Cast<UUGQuestStage>(Q->Find(R.Stage));
        if (!Node || Node->Goals.IsEmpty()) continue;
        int32 Done=0;
        bool Changed=false;
        for (const auto& Goal:Node->Goals)
        {
            auto& N=R.Counts.FindOrAdd(Goal.Id);
            if (N<Goal.Count && Event.Tag.MatchesTag(Goal.Tag) &&
                (Goal.Subject.IsNone() || Goal.Subject==Event.Subject) && (!Goal.Filter || Goal.Filter->Evaluate(Bus,Event)))
            {
                N+=FMath::Min(Goal.Count-N,Event.Amount);
                Changed=true;
            }
            if (N>=Goal.Count) ++Done;
        }
        if (!Changed) continue;
        R.Seen.Add(Event.Serial);
        Book.Records.Add(Id,R);
        if (Done==(Node->Goals.Num()) || (Node->bAnyGoal && Done>0)) Advance(Id,Node,Event);
        else SaveRecord(Id);
    }
}

/** @param Id 当前任务。 @param Node 已完成阶段。 @param Event 最后一个目标的事件。 */
void UUGQuestService::Advance(FName Id,UUGQuestStage* Node,const FUGStoryEvent& Event)
{
    const auto Next=Node->Next(Bus,Event);
    if (!Next.IsNone()) { StartStage(Id,Next,Event);return; }
    if (!Node->Links.IsEmpty()) { StopQuest(Id,true); return; }
    Book.Records[Id].State=EUGQuestState::Ready;
    SaveRecord(Id);
    Bus->Send("Story.Quest.Ready",Id,this);
}

/** @param Delta 本轮经过的秒数。暂停、切图与主菜单期间不消耗时间。 */
bool UUGQuestService::Tick(float Delta)
{
    auto* W=GetWorld();
    if (!W || !W->HasBegunPlay() || W->IsPaused() || !GetGameInstance()->GetSubsystem<UUGCSaveSubsystem>()->IsPlaying()) return true;
    Sync();
    TArray<FName> Ids;
    Book.Records.GetKeys(Ids);
    for (auto Id:Ids)
    {
        auto R=Book.Records.FindRef(Id);
        auto* Q=Definitions.FindRef(Id).Get();
        if (!Q || R.State!=EUGQuestState::Active || R.Remaining<=0) continue;
        auto* Node=Cast<UUGQuestStage>(Q->Find(R.Stage));
        if (!Node) continue;
        Book.Records[Id].Remaining=FMath::Max(0.f,R.Remaining-Delta);
        if (R.Remaining>Delta) SaveRecord(Id);
        else if (Node->Goals.IsEmpty()) Advance(Id,Node,{});
        else StopQuest(Id,true);
    }
    return true;
}
