#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UGDialogue.h"
#include "UGQuest.h"
#include "UGInteraction.h"
#include "Kismet/GameplayStatics.h"

namespace
{
/** 独立测试世界，仅使用内存中的会话数据。 */
struct FStoryWorld
{
    UGameInstance* GI=NewObject<UGameInstance>(GEngine);
    FStoryWorld() { GI->InitializeStandalone(); }
    ~FStoryWorld()
    {
        UWorld* W=GI->GetWorld();
        GI->Shutdown();
        GEngine->DestroyWorldContext(W);
        W->DestroyWorld(false);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuestFlowTest,"UGC.Story.Quest",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
/** 两个并行目标、跨阶段事件去重、重复领奖、重接、放弃及失败。 */
bool FQuestFlowTest::RunTest(const FString&)
{
    FStoryWorld Env;
    auto* Bus=Env.GI->GetSubsystem<UUGStoryBus>();
    auto* Service=Env.GI->GetSubsystem<UUGQuestService>();
    auto* Q=NewObject<UUGQuest>();
    Q->StoryId="TestMission";
    Q->Entry="StageA";
    Q->RewardValues.Add("Token",20);
    auto* A=NewObject<UUGQuestStage>(Q);
    auto* B=NewObject<UUGQuestStage>(Q);
    Q->Nodes.Add(A);
    Q->Nodes.Add(B);
    A->Id=Q->Entry;
    B->Id="StageB";
    auto& Kill=A->Goals.AddDefaulted_GetRef();
    Kill.Id="Monsters";
    Kill.Tag=FGameplayTag::RequestGameplayTag("Story.Kill");
    Kill.Subject="Slime";
    Kill.Count=2;
    auto& Loot=A->Goals.AddDefaulted_GetRef();
    Loot.Id="Keys";
    Loot.Tag=FGameplayTag::RequestGameplayTag("Story.Collect");
    B->Goals.Add(Loot);
    A->Links.AddDefaulted_GetRef().Target=B->Id;
    TestTrue(TEXT("register"),Service->RegisterQuest(Q));
    TestTrue(TEXT("accept"),Service->Accept(Q->StoryId));
    TestFalse(TEXT("cannot accept twice"),Service->Accept(Q->StoryId));
    TestFalse(TEXT("no early reward"),Service->Submit(Q->StoryId));
    FUGStoryEvent E;
    E.Tag=FGameplayTag::RequestGameplayTag("Story.Kill");
    E.Subject="Slime";
    E.Serial=FGuid::NewGuid();
    Bus->Publish(E);
    Bus->Publish(E);
    Bus->Send("Story.Kill","Other");
    TestEqual(TEXT("dedup"),Service->GetRecord(Q->StoryId).Counts.FindRef("Monsters"),1);
    Bus->Send("Story.Kill","Slime",nullptr,99);
    TestEqual(TEXT("parallel"),Service->GetRecord(Q->StoryId).Stage,A->Id);
    E.Tag=FGameplayTag::RequestGameplayTag("Story.Collect");
    E.Serial=FGuid::NewGuid();
    Bus->Publish(E);
    Bus->Publish(E);
    TestEqual(TEXT("next stage"),Service->GetRecord(Q->StoryId).Stage,B->Id);
    TestFalse(TEXT("replay cannot advance"),Service->Submit(Q->StoryId));
    Bus->Send("Story.Collect","Key");
    TestTrue(TEXT("claim"),Service->Submit(Q->StoryId));
    TestFalse(TEXT("double claim"),Service->Submit(Q->StoryId));
    TestEqual(TEXT("coins"),Bus->ReadValue("Token"),20);
    TestFalse(TEXT("not repeatable"),Service->Accept(Q->StoryId));
    Q->bRepeatable=true;
    TestTrue(TEXT("repeat"),Service->Accept(Q->StoryId));
    TestTrue(TEXT("abandon"),Service->StopQuest(Q->StoryId));
    TestTrue(TEXT("retry"),Service->Accept(Q->StoryId));
    TestTrue(TEXT("fail"),Service->StopQuest(Q->StoryId,true));
    TestEqual(TEXT("reward retained"),Service->GetRecord(Q->StoryId).Completions,1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperTest,"UGC.Story.Dialogue",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
/** 真实资产上的拒绝、接受、取消、回访及交付，检查记录序列化。 */
bool FKeeperTest::RunTest(const FString&)
{
    FStoryWorld Env;
    auto* Q=LoadObject<UUGQuest>(nullptr,TEXT("/Game/UniversalGameStarter/Story/Q_Beacon.Q_Beacon"));
    auto* D=LoadObject<UUGDialogue>(nullptr,TEXT("/Game/UniversalGameStarter/Story/D_Keeper.D_Keeper"));
    auto* Service=Env.GI->GetSubsystem<UUGQuestService>();
    auto* Talk=Env.GI->GetSubsystem<UUGDialogueService>();
    auto* Bus=Env.GI->GetSubsystem<UUGStoryBus>();
    if (!TestTrue(TEXT("valid assets"),D && D->ValidateFlow().IsEmpty() && Service->RegisterQuest(Q))) return false;
    if (!Talk->BeginDialogue(D,nullptr)) return false;
    TestFalse(TEXT("bad index"),Talk->Advance(2));
    TestTrue(TEXT("decline"),Talk->Advance(1));
    TestTrue(TEXT("decline leaves quest available"),Service->GetRecord("Beacon").State==EUGQuestState::Available);
    Talk->BeginDialogue(D,nullptr);
    Talk->Advance(0);
    Talk->Cancel();
    Talk->BeginDialogue(D,nullptr);
    if (!TestTrue(TEXT("waiting"),Talk->Current && Talk->Current->Id=="Waiting")) return false;
    Talk->Skip();
    Bus->Send("Story.Collect","Crystal_01");
    Talk->BeginDialogue(D,nullptr);
    Talk->Advance();
    Talk->Skip();
    Talk->BeginDialogue(D,nullptr);
    TestTrue(TEXT("completed branch"),Talk->Current && Talk->Current->Id=="Done");
    Talk->Skip();
    TestEqual(TEXT("record choice"),Talk->History().Choices.FindRef(TEXT("Keeper.Offer")),FName("Accepted"));
    TArray<uint8> Bytes;
    UGameplayStatics::SaveGameToMemory(Bus->Progress(),Bytes);
    auto* Copy=Cast<UUGCProgressSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    TestTrue(TEXT("save extensions"),Copy && Copy->ModuleData.Num()==2 && Copy->StoryValues.FindRef("Coins")==100);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryErrorsTest,"UGC.Story.Validation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
/** 防止错误连线和逻辑死循环锁死游戏。 */
bool FStoryErrorsTest::RunTest(const FString&)
{
    FStoryWorld Env;
    auto* D=NewObject<UUGDialogue>();
    D->StoryId="Broken";
    D->Entry="Start";
    auto* N=NewObject<UUGDialogueBeat>(D);
    N->Id="Start";
    N->Type=EUGBeat::Branch;
    D->Nodes.Add(N);
    N->Links.AddDefaulted_GetRef().Target="Gone";
    TestFalse(TEXT("dangling"),D->ValidateFlow().IsEmpty());
    N->Links[0].Target=N->Id;
    auto* Talk=Env.GI->GetSubsystem<UUGDialogueService>();
    TestFalse(TEXT("loop"),Talk->BeginDialogue(D,nullptr));
    TestNull(TEXT("closed"),Talk->Current.Get());
    D->Nodes.Add(N);
    TestFalse(TEXT("duplicate"),D->ValidateFlow().IsEmpty());
    return true;
}
#endif
