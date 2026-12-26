#include "UGDialogue.h"
#include "JsonObjectConverter.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"

namespace {const FName TranscriptKey("UniversalDialogue.v1");}

FString UUGDialogueBeat::Problem() const
{
    if (Type==EUGBeat::End) return Links.IsEmpty()?TEXT(""):TEXT("End cannot have outgoing links");
    if (Type==EUGBeat::SubDialogue && Child.IsNull()) return TEXT("Missing child");
    if (Links.IsEmpty()) return TEXT("Missing exit");
    if (Type==EUGBeat::Choice)
        for (const auto& Link:Links) if (Link.Label.IsEmpty()) return TEXT("Missing choice text");
    return {};
}

/** @param Collection 先建立游戏实例内的事件总线。 */
void UUGDialogueService::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UUGStoryBus>();
    Bus=GetGameInstance()->GetSubsystem<UUGStoryBus>();
    Timer=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&ThisClass::Tick),0.04f);
}

void UUGDialogueService::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(Timer);
    OnChanged.Clear();
    Cancel();
    Super::Deinitialize();
}

FUGTranscript UUGDialogueService::History()
{
    FUGTranscript Log;
    if (const FString* Data=Bus->Progress()->ModuleData.Find(TranscriptKey))
        FJsonObjectConverter::JsonObjectStringToUStruct(*Data,&Log);
    return Log;
}

/** @param Selection 玩家选择的稳定出口 ID，非选择节点留空。 */
void UUGDialogueService::Remember(FName Selection)
{
    auto Log=History();
    if (Current->Type==EUGBeat::End) Log.Completed.Add(Flow->StoryId);
    else if (!Selection.IsNone())
        Log.Choices.Add(Flow->StoryId.ToString()+TEXT(".")+Current->Id.ToString(),Selection);
    else
    {
        const FString Who=Current->Speaker ? Current->Speaker->DisplayName.ToString()+TEXT("  ") : FString();
        Log.Lines.Add(Who+Current->Text.ToString());
        if (Log.Lines.Num()>128) Log.Lines.RemoveAt(0);
    }
    FString Json;
    FJsonObjectConverter::UStructToJsonObjectString(Log,Json,0,0,0,nullptr,false);
    Bus->Progress()->ModuleData.Add(TranscriptKey,Json);
    Bus->Dirty();
}

/** @param Asset 根对话。 @param Participant 交互对象。 */
bool UUGDialogueService::BeginDialogue(UUGDialogue* Asset,UObject* Participant)
{
    if (Flow || bRunning || !Asset || !Asset->ValidateFlow().IsEmpty()) return false;
    Flow=Asset;
    Context.Sender=Participant;
    Context.Subject=Asset->StoryId;
    Scene=GetWorld();
    Slot=Bus->Progress();
    return Seek(Flow->Entry);
}

void UUGDialogueService::Cancel()
{
    if (IsValid(Playing)) Playing->Stop();
    Playing=nullptr;
    Current=nullptr;
    Flow=nullptr;
    Options.Reset();
    Visible.Reset();
    Parents.Reset();
    Returns.Reset();
    Context={};
    OnChanged.Broadcast();
}

/** 直接跳过逻辑节点，限制循环与子对话深度。
 * @param Id 下一节点标识。
 */
bool UUGDialogueService::Seek(FName Id)
{
    TGuardValue<bool> Guard(bRunning,true);
    if (IsValid(Playing)) Playing->Stop();
    Playing=nullptr;
    for (int32 Budget=0; Budget<128 && Flow; ++Budget)
    {
        Current=Cast<UUGDialogueBeat>(Flow->Find(Id));
        if (!Current) break;
        Options.Reset();
        Visible.Reset();
        Age=0;
#if WITH_EDITOR
        Bus->ActiveNodes.Add(Flow->StoryId,Id);
#endif
        Current->Enter(Bus,Context);
        if (!Current) return false;
        const auto Type=Current->Type;
        if (Type==EUGBeat::End)
        {
            Remember();
            if (!Parents.IsEmpty()) { Flow=Parents.Pop(); Id=Returns.Pop(); continue; }
            const auto Done=Flow->StoryId;
            Cancel();
            Bus->Send("Story.Dialogue.Completed",Done,this);
            return true;
        }
        if (Type==EUGBeat::Delay) {OnChanged.Broadcast();return true;}
        for (int32 I=0; I<Current->Links.Num(); ++I)
            if (Current->Links[I].Allows(Bus,Context)) Visible.Add(I);
        if (Visible.IsEmpty()) break;
        if (Type==EUGBeat::Line || Type==EUGBeat::Choice)
        {
            if (Type==EUGBeat::Choice)
                for (int32 I:Visible) Options.Add(Current->Links[I].Label);
            Remember();
            auto Voice=Current->Voice;
            if (Voice.IsNull() && Current->Speaker) Voice=Current->Speaker->Voice;
            if (auto* Sound=Voice.LoadSynchronous())
                Playing=UGameplayStatics::SpawnSound2D(this,Sound);
            OnChanged.Broadcast();
            return true;
        }
        const int32 I=Type==EUGBeat::Random?FMath::RandHelper(Visible.Num()):0;
        Id=Current->Links[Visible[I]].Target;
        if (Type==EUGBeat::SubDialogue)
        {
            auto* Child=Current->Child.LoadSynchronous();
            if (!Child || Parents.Num()>=12 || !Child->ValidateFlow().IsEmpty()) break;
            Parents.Add(Flow);
            Returns.Add(Id);
            Flow=Child;
            Id=Flow->Entry;
        }
    }
    Cancel();
    return false;
}

/** @param Index 可见分支索引。再次判断条件，避免选择过时分支。 */
bool UUGDialogueService::Advance(int32 Index)
{
    if (!Current || bRunning || Current->Type==EUGBeat::Delay) return false;
    if (Slot.Get()!=Bus->Progress() || GetWorld()!=Scene.Get()) {Cancel();return false;}
    if (VisibleText().ToString()!=Current->Text.ToString())
    {
        Age=Current->Text.ToString().Len()/CharactersPerSecond+0.1f;
        OnChanged.Broadcast();
        return true;
    }
    if (Current->Type!=EUGBeat::Choice) return Seek(Current->Next(Bus,Context));
    if (!Visible.IsValidIndex(Index)) return false;
    const auto& Link=Current->Links[Visible[Index]];
    if (!Link.Allows(Bus,Context)) return false;
    Remember(Link.Target);
    return Seek(Link.Target);
}

FText UUGDialogueService::VisibleText() const
{
    if (!Current) return {};
    const FString Full=Current->Text.ToString();
    if (CharactersPerSecond<=0 || Age*CharactersPerSecond>=Full.Len()) return Current->Text;
    return FText::FromString(Full.Left(FMath::FloorToInt(Age*CharactersPerSecond)));
}

void UUGDialogueService::Skip()
{
    for (int32 N=0; N<128 && Current && !bRunning && Current->Type!=EUGBeat::Choice; ++N)
        if (!Seek(Current->Next(Bus,Context))) break;
}

/** @param Delta 经过秒数。换图或读档后丢弃原世界的会话。 */
bool UUGDialogueService::Tick(float Delta)
{
    if (!Current || bRunning) return true;
    if (Slot.Get()!=Bus->Progress() || !Scene.IsValid() || GetWorld()!=Scene.Get()) {Cancel();return true;}
    const auto Before=VisibleText();
    Age+=Delta;
    if (Current->Type==EUGBeat::Delay && Age>=Current->Seconds) Seek(Current->Next(Bus,Context));
    else if (bAutoPlay && Current->Type==EUGBeat::Line && Age>=Current->Seconds+
        (CharactersPerSecond>0?Current->Text.ToString().Len()/CharactersPerSecond:0) &&
        (!IsValid(Playing)||!Playing->IsPlaying())) Advance();
    else if (!Before.EqualTo(VisibleText())) OnChanged.Broadcast();
    return true;
}
