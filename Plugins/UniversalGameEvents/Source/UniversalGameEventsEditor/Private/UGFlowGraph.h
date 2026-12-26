#pragma once
#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphSchema.h"
#include "UGStory.h"
#include "UGFlowGraph.generated.h"

/** 临时编辑图仅映射运行时节点，资产不会序列化编辑器类。 */
UCLASS()
class UUGFlowGraph : public UEdGraph
{
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UUGFlowAsset> Asset;
    bool bRefresh=false;
    FName Highlight;
    void Rebuild();
    /** @param Location 画布坐标。 @param Template 可选的复制来源。 */
    UUGFlowNode* AddStep(FIntPoint Location,UUGFlowNode* Template=nullptr);
};

UCLASS()
class UUGDesignNode : public UEdGraphNode
{
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UUGFlowNode> Step;
    virtual void AllocateDefaultPins() override;
    virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
    virtual FLinearColor GetNodeTitleColor() const override;
    virtual void PinConnectionListChanged(UEdGraphPin* Pin) override;
    virtual bool CanUserDeleteNode() const override {return false;}
};

/** 输入可复用，一个输出只指向一个节点。 */
UCLASS()
class UUGFlowSchema : public UEdGraphSchema
{
    GENERATED_BODY()
public:
    virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A,const UEdGraphPin* B) const override;
    virtual FLinearColor GetPinTypeColor(const FEdGraphPinType&) const override {return FLinearColor(.12f,.88f,.72f);}
};
