#include "UGFlowGraph.h"
#include "ScopedTransaction.h"

/** @param A 拖出端口。 @param B 放置端口。禁止跨图或同向连线。 */
const FPinConnectionResponse UUGFlowSchema::CanCreateConnection(const UEdGraphPin* A,const UEdGraphPin* B) const
{
    if (!A || !B || A->Direction==B->Direction || A->GetOwningNode()==B->GetOwningNode() ||
        A->GetOwningNode()->GetGraph()!=B->GetOwningNode()->GetGraph())
        return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW,TEXT("Connect output to input"));
    return FPinConnectionResponse(A->Direction==EGPD_Output?CONNECT_RESPONSE_BREAK_OTHERS_A:CONNECT_RESPONSE_BREAK_OTHERS_B,TEXT(""));
}

/** 将各分支及新增出口显示在节点右侧。 */
void UUGDesignNode::AllocateDefaultPins()
{
    CreatePin(EGPD_Input,"Story","In")->bDefaultValueIsIgnored=true;
    for (int32 Index=0;Index<=Step->Links.Num();++Index)
    {
        auto* Pin=CreatePin(EGPD_Output,"Story",FName(*FString::Printf(TEXT("Out%d"),Index)));
        Pin->bDefaultValueIsIgnored=true;
        if (Index==Step->Links.Num()) Pin->PinFriendlyName=FText::FromString(TEXT("+"));
        else
        {
            const auto& L=Step->Links[Index];
            Pin->PinFriendlyName=!L.Label.IsEmpty()?L.Label:FText::FromString(L.ValueKey.IsNone()?
                FString::Printf(TEXT("%d"),Index+1):FString::Printf(TEXT("%s = %d"),*L.ValueKey.ToString(),L.RequiredValue));
        }
    }
}

FText UUGDesignNode::GetNodeTitle(ENodeTitleType::Type) const
{
    if (!Step) return FText::GetEmpty();
    return FText::FromString(Step->Kind()+TEXT("   ")+Step->Id.ToString().Left(12)+TEXT("\n")+Step->Text.ToString().Left(30));
}

FLinearColor UUGDesignNode::GetNodeTitleColor() const
{
    auto* G=Cast<UUGFlowGraph>(GetGraph());
    if (G && Step && G->Asset)
    {
        if (Step->Id==G->Highlight) return FLinearColor(1,.4f,.04f);
        if (Step->Id==G->Asset->Entry) return FLinearColor(.035f,.42f,.25f);
    }
    return FLinearColor(.08f,.19f,.4f);
}

/** 连线仅修改对应出口的目标，保留标签与条件。断线不删除分支，方便重新连接。
 * @param Pin 引脚变化回调。
 */
void UUGDesignNode::PinConnectionListChanged(UEdGraphPin* Pin)
{
    if (!Pin || Pin->Direction!=EGPD_Output || !Step) return;
    const int32 Index=Pins.IndexOfByKey(Pin)-1;
    if (Index<0 || Index>Step->Links.Num()) return;
    auto* Target=Pin->LinkedTo.Num()?Cast<UUGDesignNode>(Pin->LinkedTo[0]->GetOwningNode()):nullptr;
    if (!Target && Index==Step->Links.Num()) return;
    Step->Modify();
    if (Index==Step->Links.Num())
    {
        Step->Links.AddDefaulted();
        CastChecked<UUGFlowGraph>(GetGraph())->bRefresh=true;
    }
    Step->Links[Index].Target=Target && Target->Step ? Target->Step->Id : NAME_None;
}

/** @param Location 节点坐标。 @param Template 从复制缓冲区克隆，分配新 ID。 */
UUGFlowNode* UUGFlowGraph::AddStep(FIntPoint Location,UUGFlowNode* Template)
{
    FScopedTransaction Tx(FText::FromString(TEXT("Add story node")));
    Asset->Modify();
    auto* NewStep=Template?DuplicateObject<UUGFlowNode>(Template,Asset,MakeUniqueObjectName(Asset,Template->GetClass())):
        NewObject<UUGFlowNode>(Asset,Asset->NodeType(),NAME_None,RF_Transactional);
    NewStep->SetFlags(RF_Transactional);
    NewStep->Id=FName(*FGuid::NewGuid().ToString(EGuidFormats::Digits));
    NewStep->Position=Location;
    Asset->Nodes.Add(NewStep);
    if (Asset->Entry.IsNone()) Asset->Entry=NewStep->Id;
    if (Asset->StoryId.IsNone()) Asset->StoryId=Asset->GetFName();
    bRefresh=true;
    return NewStep;
}

/** 从运行时 ID 重建临时引脚，避免拖放、撤销后旧指针参与游戏。 */
void UUGFlowGraph::Rebuild()
{
    bRefresh=false;
    Nodes.Reset();
    TMap<FName,UUGDesignNode*> ById;
    for (UUGFlowNode* Step:Asset->Nodes)
    {
        if (!Step) continue;
        Step->SetFlags(RF_Transactional);
        auto* N=NewObject<UUGDesignNode>(this,NAME_None,RF_Transactional|RF_Transient);
        N->Step=Step;
        N->CreateNewGuid();
        N->NodePosX=Step->Position.X;
        N->NodePosY=Step->Position.Y;
        N->AllocateDefaultPins();
        Nodes.Add(N);
        ById.Add(Step->Id,N);
    }
    for (UEdGraphNode* Base:Nodes)
    {
        auto* N=CastChecked<UUGDesignNode>(Base);
        for (int32 I=0;I<N->Step->Links.Num();++I)
            if (auto* Target=ById.FindRef(N->Step->Links[I].Target))
                N->Pins[I+1]->MakeLinkTo(Target->Pins[0]);
    }
    NotifyGraphChanged();
}
