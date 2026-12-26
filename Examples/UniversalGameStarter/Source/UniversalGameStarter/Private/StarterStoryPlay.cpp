#include "StarterGame.h"
#include "UGInteraction.h"
#include "Engine/Texture2D.h"
#include "UGQuest.h"
#include "UGDialogue.h"
#include "NativeGameplayTags.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Routing/UGCUISubsystem.h"
#include "Widgets/UGCPage.h"
#include "ViewModels/UGCMenuViewModel.h"
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
#include "UAchievements.h"
#endif

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_KeeperChat,"UI.Page.Keeper");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BeaconLog,"UI.Page.QuestLog");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_KeeperHistory,"UI.Page.History");

namespace
{
/** @param Key 示例专属表中的稳定键，避免污染框架默认菜单。 */
FText StoryText(const TCHAR* Key)
{
    return FText::FromStringTable(TEXT("/Game/UniversalGameStarter/Story/ST_Keeper.ST_Keeper"),Key);
}

/** @param GI 读取当前槽的进度和奖励。 */
FText Objective(UGameInstance* GI)
{
    const auto R=GI->GetSubsystem<UUGQuestService>()->GetRecord("Beacon");
    if (R.State==EUGQuestState::Completed)
        return FText::Format(FText::FromString(TEXT("{0}    /    {1}  {2}")),StoryText(TEXT("Finished")),
            StoryText(TEXT("Coins")),FText::AsNumber(GI->GetSubsystem<UUGStoryBus>()->ReadValue("Coins")));
    if (R.State==EUGQuestState::Ready) return StoryText(TEXT("Return"));
    if (R.State==EUGQuestState::Active) return FText::Format(FText::FromString(TEXT("{0}  0/1")),StoryText(TEXT("Search")));
    return StoryText(TEXT("OfferHint"));
}

/** @param Rows 页面行。 @param Id 稳定操作名。 @param Label 显示文本。 @param Enabled 是否允许选择。 */
void AddStoryRow(TArray<FUGCRow>& Rows,FName Id,FText Label,bool Enabled=true)
{
    auto& Row=Rows.AddDefaulted_GetRef();
    Row.ID=Id;
    Row.Label=Label;
    Row.bEnabled=Enabled;
    Row.bReadOnly=!Enabled;
}
}

/** 在练习场起点旁放置守灯人和灯笼，角色外观及布局均归示例所有。 */
void AStarterPawn::CreateKeeper()
{
    auto* NPC=GetWorld()->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(NPC);
    NPC->SetRootComponent(Root);
    Root->RegisterComponent();
    NPC->SetActorLocation(FVector(-320,155,54));
    auto Part=[NPC,Root](const TCHAR* Shape,FVector Location,FVector Size,bool Gold)
    {
        auto* Mesh=NewObject<UStaticMeshComponent>(NPC);
        Mesh->SetupAttachment(Root);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"),Shape,Shape)));
        Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,Gold?
            TEXT("/Game/UniversalGameStarter/Art/M_Player.M_Player"):TEXT("/Game/UniversalGameStarter/Art/M_Edge.M_Edge")));
        Mesh->SetRelativeLocation(Location);
        Mesh->SetRelativeScale3D(Size);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->RegisterComponent();
    };
    Part(TEXT("Cylinder"),{0,0,0},{.64,.64,1.02},false);
    Part(TEXT("Sphere"),{0,0,73},{.54,.54,.54},true);
    Part(TEXT("Cone"),{0,0,114},{.88,.88,.58},false);
    Part(TEXT("Cylinder"),{0,-48,28},{.055,.055,1.56},true);
    Part(TEXT("Sphere"),{0,-48,112},{.26,.26,.32},true);
    auto* Glow=NewObject<UPointLightComponent>(NPC);
    Glow->SetupAttachment(Root);
    Glow->SetRelativeLocation(FVector(-20,-60,118));
    Glow->SetLightColor(FLinearColor(1,.48f,.08f));
    Glow->SetIntensity(75);
    Glow->SetAttenuationRadius(290);
    Glow->RegisterComponent();
    Keeper=NewObject<UUGInteraction>(NPC);
    Keeper->TargetId="Keeper";
    Keeper->Prompt=StoryText(TEXT("Talk"));
    Keeper->Radius=210;
    Keeper->RegisterComponent();
    Keeper->OnUsed.AddDynamic(this,&ThisClass::TalkToKeeper);
    GetGameInstance()->GetSubsystem<UUGStoryBus>()->OnEvent.AddDynamic(this,&ThisClass::OnStoryEvent);
}

/** @param User 发起对话的玩家。 */
void AStarterPawn::TalkToKeeper(AActor* User)
{
    auto* D=LoadObject<UUGDialogue>(nullptr,TEXT("/Game/UniversalGameStarter/Story/D_Keeper.D_Keeper"));
    GetGameInstance()->GetSubsystem<UUGDialogueService>()->BeginDialogue(D,User);
}

/** @param Event 先拾取后接任务也能完成。提交事件只负责通知外部系统。 */
void AStarterPawn::OnStoryEvent(const FUGStoryEvent& Event)
{
    if (Event.Subject!="Beacon") return;
    if (Event.Tag.GetTagName()=="Story.Quest.Accepted" && bCollected)
        GetGameInstance()->GetSubsystem<UUGStoryBus>()->Send("Story.Collect","Crystal_01",this);
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    if (Event.Tag.GetTagName()=="Story.Quest.Completed")
        GetGameInstance()->GetSubsystem<UUAchievements>()->Unlock("BeaconKeeper");
#endif
}

FText AStarterPawn::StoryHint()
{
    if (Keeper && UUGInteraction::Best(this,{Keeper.Get()})) return Keeper->Prompt;
    return Objective(GetGameInstance());
}

/** 使用现有 CommonUI 页面栈，保持对话和任务插件可以脱离界面独立编译。 */
void AStarterController::RegisterStory()
{
    auto* UI=GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>();
    auto* Menu=UI->GetMenu();
    if (!Menu || !Menu->Saves->IsPlaying()) return;
    auto* GI=GetGameInstance();
    auto* Quest=GI->GetSubsystem<UUGQuestService>();
    auto* Dialogue=GI->GetSubsystem<UUGDialogueService>();
    if (!Quest->RegisterQuest(LoadObject<UUGQuest>(nullptr,TEXT("/Game/UniversalGameStarter/Story/Q_Beacon.Q_Beacon")))) return;
    auto& Chat=Menu->Sections.AddDefaulted_GetRef();
    Chat.Route=TAG_KeeperChat;
    Chat.bShowOnMain=false;
    Chat.bDialogue=true;
    Chat.HeadingColor=[Dialogue](){
        auto* B=Dialogue->Current.Get();
        return B && B->Speaker?B->Speaker->NameColor:FLinearColor::White;
    };
    Chat.Portrait=[Dialogue]()->UTexture2D* {
        auto* B=Dialogue->Current.Get();
        if (!B || !B->Speaker) return nullptr;
        auto Image=B->Speaker->Portraits.FindRef(B->Expression);
        if (Image.IsNull()) Image=B->Speaker->Portraits.FindRef(NAME_None);
        return Image.LoadSynchronous();
    };
    Chat.Title=[Dialogue](){
        auto* B=Dialogue->Current.Get();
        return B && B->Speaker?B->Speaker->DisplayName:StoryText(TEXT("Keeper"));
    };
    Chat.Build=[Dialogue](TArray<FUGCRow>& Rows,FText& Hint){
        Hint=Dialogue->VisibleText();
        if (Dialogue->Options.IsEmpty()) AddStoryRow(Rows,"Continue",StoryText(TEXT("Next")));
        for (int32 I=0;I<Dialogue->Options.Num();++I)
            AddStoryRow(Rows,FName(*FString::Printf(TEXT("Answer%d"),I)),Dialogue->Options[I]);
    };
    Chat.Execute=[Dialogue](FName Action){
        Dialogue->Advance(Action=="Continue"?0:FCString::Atoi(*Action.ToString().Mid(6)));
    };
    Chat.OnLeave=[Dialogue]{Dialogue->Cancel();};
    auto& Log=Menu->Sections.AddDefaulted_GetRef();
    Log.Route=TAG_BeaconLog;
    Log.bShowOnMain=false;
    Log.bShowInPause=true;
    Log.Title=[](){return StoryText(TEXT("Journal"));};
    Log.Build=[GI,Quest](TArray<FUGCRow>& Rows,FText& Hint){
        AddStoryRow(Rows,"Name",StoryText(TEXT("Title")),false);
        AddStoryRow(Rows,"Goal",Objective(GI),false);
        if (Quest->GetRecord("Beacon").State==EUGQuestState::Active)
            AddStoryRow(Rows,"Abandon",StoryText(TEXT("Abandon")));
    };
    Log.Execute=[Quest](FName Action){if (Action=="Abandon") Quest->StopQuest("Beacon");};
    auto& History=Menu->Sections.AddDefaulted_GetRef();
    History.Route=TAG_KeeperHistory;
    History.bShowOnMain=false;
    History.bShowInPause=true;
    History.Title=[](){return StoryText(TEXT("History"));};
    History.Build=[Dialogue](TArray<FUGCRow>& Rows,FText& Hint){
        const auto Lines=Dialogue->History().Lines;
        if (!Lines.Num()) Hint=StoryText(TEXT("EmptyLog"));
        for (int32 I=FMath::Max(0,Lines.Num()-6);I<Lines.Num();++I)
            AddStoryRow(Rows,NAME_None,FText::FromString(Lines[I]),false);
    };
    Dialogue->OnChanged.AddUniqueDynamic(this,&ThisClass::RefreshDialogue);
}

void AStarterController::RefreshDialogue()
{
    auto* UI=GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>();
    auto* Page=UI->Top();
    if (!Page) return;
    if (GetGameInstance()->GetSubsystem<UUGDialogueService>()->Current)
    {
        if (Page->Route==TAG_KeeperChat) UI->Refresh();
        else if (Page->IsRoute("UI.State.Playing")) UI->PushPage(TAG_KeeperChat);
    }
    else if (Page->Route==TAG_KeeperChat) UI->PopTop();
}
