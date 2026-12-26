#include "StarterAssets.h"
#include "UGDialogue.h"
#include "UGQuest.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"

namespace
{
const FString StoryRoot=TEXT("/Game/UniversalGameStarter/Story/");

/** @param Name 仅生成缺失的示例资产，绝不重置用户已有节点。 */
template<class T> T* MakeStory(const TCHAR* Name)
{
    const FString Path=StoryRoot+Name;
    if (FPackageName::DoesPackageExist(Path)) return nullptr;
    return NewObject<T>(CreatePackage(*Path),Name,RF_Public|RF_Standalone);
}

/** @param Asset 注册并保存顶层资产以及其内嵌的节点对象。 */
void SaveStory(UObject* Asset)
{
    FAssetRegistryModule::AssetCreated(Asset);
    auto* P=Asset->GetOutermost();
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    const FString File=FPackageName::LongPackageNameToFilename(P->GetName(),FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(P,Asset,*File,Args)) UE_LOG(LogTemp,Error,TEXT("Cannot save %s"),*File);
}
}

/** 使用稳定的字符串表键和显式阶段 ID 构建一套可在编辑器中修改的示例。 */
void UStarterAssets::SeedStory()
{
    if (auto* Table=MakeStory<UStringTable>(TEXT("ST_Keeper")))
    {
        TArray<FString> Lines;
        if (!FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectDir()/TEXT("Tools/Story.tsv"))))
        {
            UE_LOG(LogTemp,Error,TEXT("Missing Story.tsv"));
            return;
        }
        auto Data=Table->GetMutableStringTable();
        Data->SetNamespace(TEXT("StarterKeeper"));
        for (const auto& Line:Lines)
        {
            TArray<FString> Fields;
            if (Line.ParseIntoArray(Fields,TEXT("\t"))==3)
                Data->SetSourceString(FTextKey(Fields[0]),Fields[1],FString());
        }
        SaveStory(Table);
    }
    auto T=[](const TCHAR* Key){return FText::FromStringTable(TEXT("/Game/UniversalGameStarter/Story/ST_Keeper.ST_Keeper"),Key);};
    auto* Keeper=MakeStory<UUGSpeaker>(TEXT("DA_Keeper"));
    if (Keeper)
    {
        Keeper->CharacterId="Keeper";
        Keeper->DisplayName=T(TEXT("Keeper"));
        Keeper->NameColor=FLinearColor(1,.62f,.18f);
        SaveStory(Keeper);
    }
    else Keeper=LoadObject<UUGSpeaker>(nullptr,*(StoryRoot+TEXT("DA_Keeper.DA_Keeper")));
    if (auto* Quest=MakeStory<UUGQuest>(TEXT("Q_Beacon")))
    {
        Quest->StoryId="Beacon";
        Quest->Entry="Find";
        Quest->Title=T(TEXT("Title"));
        Quest->RewardValues.Add("Coins",100);
        auto* Stage=NewObject<UUGQuestStage>(Quest);
        Stage->Id="Find";
        Stage->Position=FIntPoint(0,0);
        Stage->Text=T(TEXT("Search"));
        auto& Goal=Stage->Goals.AddDefaulted_GetRef();
        Goal.Id="Blue";
        Goal.Tag=FGameplayTag::RequestGameplayTag("Story.Collect");
        Goal.Subject="Crystal_01";
        Goal.Label=Stage->Text;
        Quest->Nodes.Add(Stage);
        SaveStory(Quest);
    }
    if (auto* D=MakeStory<UUGDialogue>(TEXT("D_Keeper")))
    {
        D->StoryId="Keeper";
        D->Entry="Check";
        auto Beat=[&](FName Id,EUGBeat Type,int32 X,int32 Y)
        {
            auto* B=NewObject<UUGDialogueBeat>(D);
            B->Id=Id;
            B->Type=Type;
            B->Position=FIntPoint(X,Y);
            B->Speaker=Keeper;
            if (Type==EUGBeat::Choice || Type==EUGBeat::Line) B->Text=T(*Id.ToString());
            D->Nodes.Add(B);
            return B;
        };
        auto Link=[&](UUGDialogueBeat* B,FName Id,const TCHAR* Label=nullptr,int32 State=-1)
        {
            auto& L=B->Links.AddDefaulted_GetRef();
            L.Target=Id;
            if (Label) L.Label=T(Label);
            if (State>=0) { L.ValueKey="Quest.Beacon"; L.RequiredValue=State; }
        };
        auto* Check=Beat("Check",EUGBeat::Branch,0,180);
        Link(Check,"Done",nullptr,int32(EUGQuestState::Completed));
        Link(Check,"Submit",nullptr,int32(EUGQuestState::Ready));
        Link(Check,"Waiting",nullptr,int32(EUGQuestState::Active));
        Link(Check,"Offer");
        auto* Offer=Beat("Offer",EUGBeat::Choice,370,520);
        Link(Offer,"Accepted",TEXT("Yes"));
        Link(Offer,"End",TEXT("No"));
        auto* Submit=Beat("Submit",EUGBeat::Choice,370,160);
        Link(Submit,"Reward",TEXT("Give"));
        Link(Submit,"End",TEXT("No"));
        auto* Accepted=Beat("Accepted",EUGBeat::Line,850,520);
        Accepted->Emit=FGameplayTag::RequestGameplayTag("Story.Quest.Accept");
        Accepted->Subject="Beacon";
        auto* Reward=Beat("Reward",EUGBeat::Line,850,160);
        Reward->Emit=FGameplayTag::RequestGameplayTag("Story.Quest.Submit");
        Reward->Subject="Beacon";
        Link(Accepted,"End");
        Link(Reward,"End");
        Link(Beat("Done",EUGBeat::Line,370,0),"End");
        Link(Beat("Waiting",EUGBeat::Line,370,340),"End");
        Beat("End",EUGBeat::End,1320,260);
        SaveStory(D);
    }
}
