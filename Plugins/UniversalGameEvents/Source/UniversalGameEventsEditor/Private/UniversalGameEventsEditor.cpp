#include "UGFlowGraph.h"
#include "Editor.h"
#include "UGCTextTools.h"
#include "EditorUndoClient.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GraphEditor.h"
#include "PropertyEditorModule.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "ScopedTransaction.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
/** @param English 英文标题。 @param Chinese 简体中文标题。 */
FText Caption(const TCHAR* English,const TCHAR* Chinese)
{
    return FText::FromString(FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh"))?Chinese:English);
}

UUGStoryBus* PlayingBus()
{
    auto* W=GEditor?GEditor->PlayWorld.Get():nullptr;
    return W && W->GetGameInstance()?W->GetGameInstance()->GetSubsystem<UUGStoryBus>():nullptr;
}

/** 共享的临时节点画布。真正的修改写入资产，撤销后从资产重新映射引脚。 */
class SFlowWindow final : public SCompoundWidget, public FEditorUndoClient
{
    TStrongObjectPtr<UUGFlowGraph> Graph;
    TStrongObjectPtr<UUGFlowNode> Clipboard;
    TSharedPtr<SGraphEditor> Canvas;
    TSharedPtr<IDetailsView> Details;
    FString Message;
    FName Preview;
    TWeakObjectPtr<UUGFlowNode> Selection;
    bool bEvents=false;
    TSharedPtr<SHorizontalBox> PreviewLinks;

    /** 静态预览不运行条件、不执行奖励，允许策划依次检查每个分支。
     * @param Id 要预览的节点，空值退出预览。
     */
    void ShowPreview(FName Id)
    {
        Preview=Id;
        Message.Reset();
        bEvents=false;
        PreviewLinks->ClearChildren();
        auto* N=Graph->Asset->Find(Id);
        if (!N) return;
        for (const auto& L:N->Links)
        {
            const auto Target=L.Target;
            const auto Label=L.Label.IsEmpty()?FText::FromName(Target):L.Label;
            PreviewLinks->AddSlot().AutoWidth().Padding(3)
                [SNew(SButton).Text(Label).OnClicked_Lambda([this,Target]{ShowPreview(Target);return FReply::Handled();})];
        }
        PreviewLinks->AddSlot().AutoWidth().Padding(3)
            [SNew(SButton).Text(Caption(TEXT("End preview"),TEXT("退出预览"))).OnClicked_Lambda([this]{
                ShowPreview(NAME_None);
                return FReply::Handled();
            })];
    }

    /** @param Location 图坐标。 @param Copy 复制当前画布内的缓存节点。 */
    void Add(FIntPoint Location,bool Copy=false)
    {
        if (Copy && !Clipboard.IsValid()) return;
        Selection=Graph->AddStep(Location,Copy?Clipboard.Get():nullptr);
    }

    /** @param Id 操作名称，工具栏、快捷键与右键菜单复用该命令。 */
    void Command(FName Id)
    {
        auto* Asset=Graph->Asset.Get();
        auto* Node=Selection.Get();
        if (Id=="Add" || Id=="Paste")
        {
            Add(Node?Node->Position+FIntPoint(350,80):FIntPoint(0,Asset->Nodes.Num()*160),Id=="Paste");
            return;
        }
        if (Id=="Undo") { GEditor->UndoTransaction(); return; }
        if (Id=="Redo") { GEditor->RedoTransaction(); return; }
        if (Id=="Fit") { Canvas->ZoomToFit(false);return; }
        if (Id=="Events") {bEvents=!bEvents;return;}
        if (Id=="Asset") {Canvas->ClearSelectionSet();Selection.Reset();Details->SetObject(Asset);return;}
        if (Id=="Text")
        {
            if (Asset->StoryId.IsNone()) {Message=TEXT("Missing StoryId");return;}
            FScopedTransaction Tx(Caption(TEXT("Link story text"),TEXT("关联剧情文本")));
            const FString Location=TEXT("Asset ")+Asset->GetPathName();
            for (UUGFlowNode* Step:Asset->Nodes)
            {
                if (!Step || Step->Id.IsNone()) continue;
                Step->Modify();
                const FString Key=TEXT("Story.")+Asset->StoryId.ToString()+TEXT(".")+Step->Id.ToString();
                UGCLoc::OfferText(Key,Location,Step->Text);
                TSet<FGuid> Used;
                for (auto& Link:Step->Links)
                {
                    if (Link.Label.IsEmpty() || Link.Label.IsFromStringTable()) continue;
                    if (!Link.TextId.IsValid() || Used.Contains(Link.TextId)) Link.TextId=FGuid::NewGuid();
                    Used.Add(Link.TextId);
                    UGCLoc::OfferText(Key+TEXT(".")+Link.TextId.ToString(EGuidFormats::Digits),Location,Link.Label);
                }
            }
            UGCLoc::ReviewCandidates();
            Graph->bRefresh=true;
            Message=Caption(TEXT("Review missing keys, then click Link text again."),TEXT("在助手确认添加后，再点一次关联文本并保存。")).ToString();
            return;
        }
        if (Id=="Check" || Id=="Save" || Id=="Preview")
        {
            Message=Asset->ValidateFlow();
            if (!Message.IsEmpty()) return;
            if (Id=="Preview")
            {
                ShowPreview(Node?Node->Id:Asset->Entry);
                return;
            }
            if (Id=="Save")
            {
                TArray<UPackage*> Packages{Asset->GetOutermost()};
                if (!UEditorLoadingAndSavingUtils::SavePackages(Packages,false))
                {
                    Message=Caption(TEXT("Save failed"),TEXT("保存失败")).ToString();
                    return;
                }
            }
            Message=Caption(TEXT("Valid"),TEXT("校验通过")).ToString();
            return;
        }
        if (!Node) return;
        if (Id=="Copy") {Clipboard.Reset(DuplicateObject<UUGFlowNode>(Node,GetTransientPackage()));return;}
        const FScopedTransaction Tx(Caption(TEXT("Edit story"),TEXT("修改剧情")));
        Asset->Modify();
        if (Id=="Entry") Asset->Entry=Node->Id;
        if (Id=="Delete")
        {
            Asset->Nodes.Remove(Node);
            for (UUGFlowNode* Other:Asset->Nodes)
                if (Other)
                {
                    Other->Modify();
                    Other->Links.RemoveAll([Node](const FUGStoryLink& L){return L.Target==Node->Id;});
                }
            if (Asset->Entry==Node->Id) Asset->Entry=NAME_None;
            Selection.Reset();
        }
        Graph->bRefresh=true;
    }

    /** @param Selected 编辑器中当前选中的图元素。 */
    void Select(const FGraphPanelSelectionSet& Selected)
    {
        Selection.Reset();
        for (UObject* Object:Selected)
            if (auto* N=Cast<UUGDesignNode>(Object)) { Selection=N->Step;break; }
        if (Selection.IsValid()) Details->SetObject(Selection.Get());
        else Details->SetObject(Graph->Asset.Get());
    }

    /** @param G 临时图。 @param At 鼠标位置。 @param Pins 拖出的端口。
     * @param AutoExpand 自动展开设置。 @param Closed 菜单关闭通知。
     */
    FActionMenuContent Context(UEdGraph* G,const FVector2f& At,const TArray<UEdGraphPin*>& Pins,bool AutoExpand,
                              SGraphEditor::FActionMenuClosed Closed)
    {
        FMenuBuilder Menu(true,nullptr);
        const FIntPoint Position(FMath::RoundToInt(At.X),FMath::RoundToInt(At.Y));
        Menu.AddMenuEntry(Caption(TEXT("New node"),TEXT("新建节点")),FText(),FSlateIcon(),
            FUIAction(FExecuteAction::CreateSP(this,&SFlowWindow::Add,Position,false)));
        if (Clipboard.IsValid())
            Menu.AddMenuEntry(Caption(TEXT("Paste"),TEXT("粘贴节点")),FText(),FSlateIcon(),
                FUIAction(FExecuteAction::CreateSP(this,&SFlowWindow::Add,Position,true)));
        return FActionMenuContent(Menu.MakeWidget());
    }

    /** @param Geometry 控件尺寸。 @param Time 当前时间。 @param Delta 帧间隔。 */
    virtual void Tick(const FGeometry& Geometry,double Time,float Delta) override
    {
        SCompoundWidget::Tick(Geometry,Time,Delta);
        if (!Graph.IsValid()) return;
        auto* Bus=PlayingBus();
        const FName Active=Bus?Bus->ActiveNodes.FindRef(Graph->Asset->StoryId):Preview;
        if (Graph->Highlight!=Active)
        {
            Graph->Highlight=Active;
            Canvas->NotifyGraphChanged();
        }
        if (Graph->bRefresh)
        {
            auto Keep=Selection;
            Canvas->ClearSelectionSet();
            Graph->Rebuild();
            for (UEdGraphNode* Base:Graph->Nodes)
                if (CastChecked<UUGDesignNode>(Base)->Step==Keep.Get()) Canvas->SetNodeSelection(Base,true);
            return;
        }
        for (UEdGraphNode* Base:Graph->Nodes)
        {
            auto* Node=CastChecked<UUGDesignNode>(Base);
            const FIntPoint Pos(Node->NodePosX,Node->NodePosY);
            if (Node->Step && Node->Step->Position!=Pos)
            {
                Node->Step->Modify();
                Node->Step->Position=Pos;
            }
        }
    }

    virtual void PostUndo(bool Success) override {if (Graph.IsValid()) Graph->bRefresh=true;}
    virtual void PostRedo(bool Success) override {PostUndo(Success);}

    /** @param Geometry 画布几何。 @param Key 键盘命令，文本输入框优先消费文字。 */
    virtual FReply OnKeyDown(const FGeometry& Geometry,const FKeyEvent& Key) override
    {
        if (Key.GetKey()==EKeys::Delete) Command("Delete");
        else if (Key.IsControlDown() && Key.GetKey()==EKeys::C) Command("Copy");
        else if (Key.IsControlDown() && Key.GetKey()==EKeys::V) Command("Paste");
        else if (Key.IsControlDown() && Key.GetKey()==EKeys::Z) Command("Undo");
        else if (Key.IsControlDown() && Key.GetKey()==EKeys::Y) Command("Redo");
        else if (Key.IsControlDown() && Key.GetKey()==EKeys::S) Command("Save");
        else return FReply::Unhandled();
        return FReply::Handled();
    }

    /** 只读预览允许逐条查看出口，不执行蓝图动作和任务奖励。 */
    FText Monitor() const
    {
        if (bEvents)
        {
            if (auto* Bus=PlayingBus())
            {
                FString Lines;
                for (int32 I=FMath::Max(0,Bus->Trace.Num()-5);I<Bus->Trace.Num();++I) Lines+=Bus->Trace[I]+TEXT("\n");
                return FText::FromString(Lines);
            }
            return Caption(TEXT("Start PIE to watch events"),TEXT("运行 PIE 后显示事件"));
        }
        if (!Message.IsEmpty()) return FText::FromString(Message);
        if (auto* Node=Graph->Asset->Find(Preview))
            return FText::FromString(Node->Kind()+TEXT("   ")+Node->Text.ToString());
        return Caption(TEXT("Drag + to In. Select a node to edit."),TEXT("从 + 拖到 In 连接。选中节点后在右侧编辑属性。"));
    }
public:
    SLATE_BEGIN_ARGS(SFlowWindow) {}
    SLATE_END_ARGS()
    ~SFlowWindow(){ if (GEditor) GEditor->UnregisterForUndo(this); }

    /** @param Args Slate 参数。 @param Asset 对话或任务资产。 */
    void Construct(const FArguments& Args,UUGFlowAsset* Asset)
    {
        Graph.Reset(NewObject<UUGFlowGraph>(GetTransientPackage(),NAME_None,RF_Transient));
        Graph->Schema=UUGFlowSchema::StaticClass();
        Graph->Asset=Asset;
        Graph->Rebuild();
        Asset->SetFlags(RF_Transactional);
        GEditor->RegisterForUndo(this);
        SGraphEditor::FGraphEditorEvents Events;
        Events.OnSelectionChanged=SGraphEditor::FOnSelectionChanged::CreateSP(this,&SFlowWindow::Select);
        Events.OnCreateActionMenuAtLocation=SGraphEditor::FOnCreateActionMenuAtLocation::CreateSP(this,&SFlowWindow::Context);
        Canvas=SNew(SGraphEditor).GraphToEdit(Graph.Get()).GraphEvents(Events);
        FDetailsViewArgs DA;
        DA.bUpdatesFromSelection=false;
        Details=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(DA);
        Details->SetObject(Asset);
        Details->OnFinishedChangingProperties().AddWeakLambda(Graph.Get(),[G=Graph.Get()](const FPropertyChangedEvent&){G->bRefresh=true;});
        auto Bar=SNew(SHorizontalBox);
        auto Tool=[this,Bar](FName Id,const TCHAR* English,const TCHAR* Chinese)
        {
            Bar->AddSlot().AutoWidth().Padding(2)[SNew(SButton).Text(Caption(English,Chinese))
                .OnClicked_Lambda([this,Id]{Message.Reset();Command(Id);return FReply::Handled();})];
        };
        Tool("Asset",TEXT("Asset"),TEXT("资产"));
        Tool("Add",TEXT("+ Node"),TEXT("+ 节点"));
        Tool("Entry",TEXT("Set entry"),TEXT("设为入口"));
        Tool("Copy",TEXT("Copy"),TEXT("复制"));
        Tool("Paste",TEXT("Paste"),TEXT("粘贴"));
        Tool("Delete",TEXT("Delete"),TEXT("删除"));
        Tool("Undo",TEXT("Undo"),TEXT("撤销"));
        Tool("Redo",TEXT("Redo"),TEXT("重做"));
        Tool("Fit",TEXT("Fit"),TEXT("适应"));
        Tool("Text",TEXT("Link text"),TEXT("关联文本"));
        Tool("Check",TEXT("Validate"),TEXT("校验"));
        Tool("Preview",TEXT("Preview"),TEXT("预览"));
        Tool("Events",TEXT("PIE events"),TEXT("事件监视"));
        Tool("Save",TEXT("Save"),TEXT("保存"));
        ChildSlot[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Bar]
            +SVerticalBox::Slot().FillHeight(1)[SNew(SSplitter)
                +SSplitter::Slot().Value(.69f)[Canvas.ToSharedRef()]
                +SSplitter::Slot().Value(.31f)[Details.ToSharedRef()]]
            +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(this,&SFlowWindow::Monitor)]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
                [SNew(SScrollBox).Orientation(Orient_Horizontal)
                    +SScrollBox::Slot()[SAssignNew(PreviewLinks,SHorizontalBox)]]];
        Canvas->ZoomToFit(false);
    }
};

/** 用 UE 数据资产详情面板打开共享节点图。 */
class FStoryDetails final : public IDetailCustomization
{
public:
    /** @param Layout 当前数据资产的详情面板。 */
    virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override
    {
        TArray<TWeakObjectPtr<UObject>> Objects;
        Layout.GetObjectsBeingCustomized(Objects);
        if (Objects.Num()!=1) return;
        TWeakObjectPtr<UUGFlowAsset> Asset=Cast<UUGFlowAsset>(Objects[0].Get());
        if (!Asset.IsValid()) return;
        Layout.EditCategory(TEXT("Story graph"),FText(),ECategoryPriority::Important)
            .AddCustomRow(FText::FromString(TEXT("Graph"))).WholeRowContent()
            [SNew(SButton).Text(Caption(TEXT("Open story graph"),TEXT("打开剧情节点图"))).OnClicked_Lambda([Asset]{
                if (Asset.IsValid())
                    FSlateApplication::Get().AddWindow(SNew(SWindow).Title(FText::FromString(Asset->GetName()))
                        .ClientSize(FVector2D(1240,730))[SNew(SFlowWindow,Asset.Get())]);
                return FReply::Handled();
            })];
    }
};
}

/** 共用编辑器仅依赖基类，由 UE 属性编辑器按资产类名分派。 */
class FUGStoryEditorModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        if (IsRunningCommandlet()) return;
        auto& M=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
        for (auto Id:{"UGQuest","UGDialogue"})
            M.RegisterCustomClassLayout(Id,FOnGetDetailCustomizationInstance::CreateLambda(
                []()->TSharedRef<IDetailCustomization>{return MakeShared<FStoryDetails>();}));
    }
    virtual void ShutdownModule() override
    {
        if (auto* M=FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
            for (auto Id:{"UGQuest","UGDialogue"}) M->UnregisterCustomClassLayout(Id);
    }
};
IMPLEMENT_MODULE(FUGStoryEditorModule,UniversalGameEventsEditor)

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/UObjectIterator.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGStoryGraphTest,"UGC.Story.Graph",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
/** 在当前已加载的具体插件类型上验证连线、断线、重建与实际 Slate 画布。 */
bool FUGStoryGraphTest::RunTest(const FString&)
{
    for (TObjectIterator<UClass> It;It;++It)
    {
        if (It->GetName()!=TEXT("UGDialogue") && It->GetName()!=TEXT("UGQuest")) continue;
        if (!It->IsChildOf(UUGFlowAsset::StaticClass())) continue;
        auto* Asset=NewObject<UUGFlowAsset>(GetTransientPackage(),*It);
        auto* G=NewObject<UUGFlowGraph>();
        G->Schema=UUGFlowSchema::StaticClass();
        G->Asset=Asset;
        auto* A=G->AddStep(FIntPoint(0,0));
        auto* B=G->AddStep(FIntPoint(300,0),A);
        TestTrue(TEXT("stable unique ID"),A->Id!=B->Id);
        G->Rebuild();
        auto* Out=G->Nodes[0]->Pins[1];
        auto* In=G->Nodes[1]->Pins[0];
        TestTrue(TEXT("connect"),G->GetSchema()->TryCreateConnection(Out,In));
        if (!TestTrue(TEXT("runtime edge"),A->Links.Num()==1 && A->Links[0].Target==B->Id)) return false;
        G->Rebuild();
        TestEqual(TEXT("restore edge"),G->Nodes[0]->Pins[1]->LinkedTo.Num(),1);
        G->GetSchema()->BreakPinLinks(*G->Nodes[0]->Pins[1],true);
        TestTrue(TEXT("broken edge"),A->Links[0].Target.IsNone());
        auto View=SNew(SFlowWindow,Asset);
        View->SlatePrepass(1.f);
    }
    return true;
}
#endif
