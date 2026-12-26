#include "UGCTextTools.h"
#include "UGCLocalization.h"
#include "Config/UGCDeveloperSettings.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "PropertyEditorModule.h"
#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace UGCLoc
{
static TWeakPtr<SWindow> Window;

/** 创建带中英文标签的按钮。
 * @param En 英文标题。 @param Zh 中文标题。 @param Action 点击时执行的操作。
 */
static TSharedRef<SButton> Button(const TCHAR* En, const TCHAR* Zh, TFunction<void()> Action)
{
    return SNew(SButton).Text(Label(En,Zh)).HAlign(HAlign_Center)
        .OnClicked_Lambda([Action]{ Action(); return FReply::Handled(); });
}

/** 在工具中显示当前目标，避免误将一个表的编辑内容应用到另一个表。 */
static FText Summary()
{
    auto& A = Assistant();
    A.Sync();
    return FText::Format(Label(TEXT("{0}    |    {1} pending    |    {2} ignored"),
        TEXT("{0}    |    待处理 {1} 项    |    已忽略 {2} 项")),
        A.Path.IsEmpty() ? Label(TEXT("No table selected"), TEXT("未选择字符串表")) : FText::FromString(A.Path),
        A.Pending.Num(), A.Ignored.Num());
}

/** 编辑器窗口只维护筛选条件，文案草稿保存在按表隔离的候选列表。 */
class SAssistant final : public SCompoundWidget
{
    TSharedPtr<SScrollBox> List;
    FString Search, CurrentPath;
    int32 Filter = 0, Count = 0;
    EPolicy LastPolicy = EPolicy::Key;
    bool Report = false;

    /** @param Key 待处理键。 @param Row 包含源码位置及动态命中状态的候选。 */
    bool Visible(const FString& Key, const FPending& Row) const
    {
        return (Filter == 0 || (Filter == 1 && Row.Dynamic) || (Filter == 2 && Row.Location != TEXT("PIE"))) &&
            (Search.IsEmpty() || Key.Contains(Search) || Row.Value.Contains(Search) || Row.Location.Contains(Search));
    }

    /** 只操作当前筛选可见的行，隐藏项不会被批量写入。
     * @param Op 操作名。Select、None、Ignore、Add。
     */
    void Apply(FName Op)
    {
        auto& A = Assistant();
        A.Sync();
        if (CurrentPath != A.Path) { Refresh(); return; }
        TSet<FString> Keys;
        for (auto& Pair : A.Pending)
        {
            if (!Visible(Pair.Key,Pair.Value)) continue;
            if (Op == "Select" || Op == "None") Pair.Value.Selected = Op == "Select";
            else if (Pair.Value.Selected) Keys.Add(Pair.Key);
        }
        if (Op == "Ignore")
            for (const auto& Key : Keys) { A.Ignored.Add(Key); A.Pending.Remove(Key); }
        if (Op == "Add") A.Add(A.Table(),Keys);
        A.Save();
        Refresh();
    }

    /** 按键名排序，使用键查找回调对象，防止重新扫描后保留悬空引用。 */
    void Refresh()
    {
        auto& A = Assistant();
        A.Sync();
        CurrentPath = A.Path;
        Count = A.Pending.Num();
        LastPolicy = A.Policy;
        List->ClearChildren();
        if (Report)
        {
            for (const FString& Issue : A.Issues)
                if (Search.IsEmpty() || Issue.Contains(Search))
                    List->AddSlot().Padding(6)[SNew(STextBlock).Text(FText::FromString(Issue)).AutoWrapText(true)];
            if (!A.Issues.Num()) List->AddSlot()[SNew(STextBlock).Text(Label(TEXT("No findings"),TEXT("没有检查结果")))];
            return;
        }
        TArray<FString> Keys;
        A.Pending.GetKeys(Keys);
        Keys.Sort();
        for (const FString& Key : Keys)
        {
            auto& Row = A.Pending[Key];
            if (!Visible(Key,Row)) continue;
            const FString Origin = (Row.Dynamic && Row.Location != TEXT("PIE") ? TEXT("PIE + ") : TEXT("")) + Row.Location;
            List->AddSlot().Padding(2)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SCheckBox).IsChecked(Row.Selected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
                    .OnCheckStateChanged_Lambda([Key](ECheckBoxState State){
                        if (auto* Item = Assistant().Pending.Find(Key)) Item->Selected = State == ECheckBoxState::Checked;
                    }) ]
                +SHorizontalBox::Slot().FillWidth(0.27f).Padding(6).VAlign(VAlign_Center)
                [ SNew(STextBlock).Text(FText::FromString(Key)).ToolTipText(FText::FromString(Key)) ]
                +SHorizontalBox::Slot().FillWidth(0.43f)
                [ SNew(SEditableTextBox).Text(FText::FromString(Row.Value))
                    .HintText(Label(TEXT("Enter source text"),TEXT("请填写源文案")))
                    .OnTextChanged_Lambda([Key](const FText& Value){
                        if (auto* Item = Assistant().Pending.Find(Key))
                        {
                            Item->Value = Value.ToString();
                            Item->Edited = true;
                            Item->Conflict = false;
                        }
                    }) ]
                +SHorizontalBox::Slot().FillWidth(0.30f).Padding(6).VAlign(VAlign_Center)
                [ SNew(STextBlock).ToolTipText(FText::FromString(Origin))
                    .Text_Lambda([Key,Origin]{
                        auto* Item = Assistant().Pending.Find(Key);
                        if (Item && Item->Conflict) return Label(TEXT("Conflict: edit source"),TEXT("默认值冲突，请编辑"));
                        return FText::FromString(FPaths::GetCleanFilename(Origin));
                    }) ]
            ];
        }
        if (List->GetChildren()->Num() == 0)
            List->AddSlot().Padding(12)[SNew(STextBlock).Text(Label(TEXT("No matching keys. Scan source or run PIE."),
                                                                  TEXT("暂无匹配的键。可扫描源码或运行 PIE。")))];
    }

    /** @param En 英文设置名。 @param Zh 中文设置名。 @param Value 持久化的编辑器偏好。 */
    TSharedRef<SWidget> Field(const TCHAR* En, const TCHAR* Zh, FString& Value)
    {
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(STextBlock).Text(Label(En,Zh))]
            +SHorizontalBox::Slot()[SNew(SEditableTextBox).Text(FText::FromString(Value))
            .OnTextCommitted_Lambda([Ptr=&Value](const FText& Text,ETextCommit::Type){
                *Ptr = Text.ToString().TrimStartAndEnd();
                Assistant().Save();
            })];
    }

public:
    /** 切换表、策略或结束 PIE 后同步列表。
     * @param Geometry 当前窗口几何。 @param Time 当前时间。 @param Delta 帧时间。
     */
    virtual void Tick(const FGeometry& Geometry, double Time, float Delta) override
    {
        SCompoundWidget::Tick(Geometry,Time,Delta);
        auto& A = Assistant();
        A.Sync();
        if (CurrentPath != A.Path || LastPolicy != A.Policy || Count != A.Pending.Num())
        {
            Report = false;
            Refresh();
        }
    }

    SLATE_BEGIN_ARGS(SAssistant) {}
    SLATE_END_ARGS()

    /** @param Args Slate 创建参数。 */
    void Construct(const FArguments& Args)
    {
        auto& A = Assistant();
        ChildSlot.Padding(12)
        [
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(4)[SNew(STextBlock).Text_Static(&Summary)]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
            [Field(TEXT("Scan folders (; separated, blank = project + plugins)"),TEXT("扫描目录（分号分隔，留空扫描项目及插件）"),A.Roots)]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot()[Field(TEXT("Target (blank = namespace)"),TEXT("本地化目标（留空使用表命名空间）"),A.Target)]
                +SHorizontalBox::Slot()[Field(TEXT("Native culture"),TEXT("原生语言代码"),A.Native)]
                +SHorizontalBox::Slot().AutoWidth().Padding(6)
                [SNew(SCheckBox).IsChecked(A.LogMissing ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
                    .OnCheckStateChanged_Lambda([](ECheckBoxState State){
                        Assistant().LogMissing = State == ECheckBoxState::Checked;
                        Assistant().Save();
                    })[SNew(STextBlock).Text(Label(TEXT("Log missing keys"),TEXT("记录缺失日志")))]]
            ]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot()[SNew(SSearchBox).OnTextChanged_Lambda([this](const FText& T){Search=T.ToString(); Refresh();})]
                +SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                    .Text_Lambda([this]{return Filter == 0 ? Label(TEXT("All sources"),TEXT("全部来源")) :
                        Filter == 1 ? FText::FromString(TEXT("PIE")) : Label(TEXT("Code"),TEXT("源码"));})
                    .OnClicked_Lambda([this]{Filter=(Filter+1)%3; Report=false; Refresh(); return FReply::Handled();})]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Scan"),TEXT("扫描源码"),[this]{Assistant().Scan(); Report=false; Refresh();})]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Pending"),TEXT("待处理"),[this]{Report=false; Refresh();})]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Audit"),TEXT("检查翻译与引用"),[this]{
                    Assistant().Scan(); Assistant().Audit(); Report=true; Refresh();
                })]
            ]
            +SVerticalBox::Slot().AutoHeight().Padding(4)[SNew(STextBlock).Text_Lambda([]{return FText::FromString(Assistant().Status);})]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
            [SNew(SHorizontalBox).Visibility_Lambda([this]{return Report ? EVisibility::Collapsed : EVisibility::Visible;})
                +SHorizontalBox::Slot().FillWidth(.27f)[SNew(STextBlock).Text(Label(TEXT("Key"),TEXT("键名")))]
                +SHorizontalBox::Slot().FillWidth(.43f)[SNew(STextBlock).Text(Label(TEXT("Source text"),TEXT("源文案")))]
                +SHorizontalBox::Slot().FillWidth(.30f)[SNew(STextBlock).Text(Label(TEXT("Origin"),TEXT("来源")))]]
            +SVerticalBox::Slot().FillHeight(1.f)[SAssignNew(List,SScrollBox)]
            +SVerticalBox::Slot().AutoHeight().Padding(4)
            [SNew(SHorizontalBox).IsEnabled_Lambda([this]{return !Report && (!GEditor || !GEditor->PlayWorld);})
                +SHorizontalBox::Slot()[Button(TEXT("Select all"),TEXT("全选"),[this]{Apply("Select");})]
                +SHorizontalBox::Slot()[Button(TEXT("Deselect"),TEXT("取消全选"),[this]{Apply("None");})]
                +SHorizontalBox::Slot()[Button(TEXT("Ignore"),TEXT("忽略所选"),[this]{Apply("Ignore");})]
                +SHorizontalBox::Slot()[Button(TEXT("Reset ignores"),TEXT("重置忽略列表"),[this]{Assistant().Ignored.Reset(); Assistant().Save(); Refresh();})]
                +SHorizontalBox::Slot()[Button(TEXT("Clear records"),TEXT("清空记录"),[this]{Assistant().Clear(); Assistant().Save(); Refresh();})]
                +SHorizontalBox::Slot()[Button(TEXT("Add selected"),TEXT("添加所选"),[this]{Apply("Add");})]
            ]
        ];
        Refresh();
    }
};

/** 打开唯一的候选窗口，关闭时保留未提交的草稿。 */
static void OpenWindow()
{
    if (auto Existing = Window.Pin()) { Existing->BringToFront(); return; }
    auto View = SNew(SWindow).Title(Label(TEXT("Localization Assistant"),TEXT("本地化助手")))
        .ClientSize(FVector2D(940,590))[SNew(SAssistant)];
    Window = View;
    View->SetOnWindowClosed(FOnWindowClosed::CreateLambda([](const TSharedRef<SWindow>&){Assistant().Save();}));
    FSlateApplication::Get().AddWindow(View);
}

/** 将工作模式和常用入口附加到核心设置的本地化分类。 */
class FDetails final : public IDetailCustomization
{
public:
    /** @param Layout 核心项目设置的详情布局。 */
    virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override
    {
        auto& Cat = Layout.EditCategory(TEXT("UGC Localization"));
        auto Modes = SNew(SHorizontalBox);
        auto Policies = SNew(SHorizontalBox);
        for (int32 I=0; I<3; ++I)
        {
            const FText Mode = I==0 ? Label(TEXT("Release"),TEXT("发行")) :
                I==1 ? Label(TEXT("Collect"),TEXT("收集")) : Label(TEXT("Auto after PIE"),TEXT("PIE 后自动创建"));
            const FText Policy = I==0 ? Label(TEXT("Key"),TEXT("使用键名")) :
                I==1 ? Label(TEXT("Split words"),TEXT("自动拆词")) : Label(TEXT("Manual"),TEXT("手动填写"));
            Modes->AddSlot().AutoWidth().Padding(4)[SNew(SCheckBox)
                .IsChecked_Lambda([I]{return int32(Assistant().Mode)==I ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([I](ECheckBoxState){Assistant().Mode=EMode(I); Assistant().AutoBatch.Reset(); Assistant().Save();})
                [SNew(STextBlock).Text(Mode)]];
            Policies->AddSlot().AutoWidth().Padding(4)[SNew(SCheckBox)
                .IsChecked_Lambda([I]{return int32(Assistant().Policy)==I ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([I](ECheckBoxState){
                    auto& A = Assistant();
                    A.Policy=EPolicy(I);
                    for (auto& Pair : A.Pending)
                        if (!Pair.Value.Edited && Pair.Value.ExplicitSource.IsEmpty()) Pair.Value.Value=Suggest(Pair.Key,A.Policy);
                    A.Save();
                })[SNew(STextBlock).Text(Policy)]];
        }
        Cat.AddCustomRow(FText::FromString(TEXT("Mode"))).NameContent()[SNew(STextBlock).Text(Label(TEXT("PIE mode"),TEXT("PIE 工作模式")))]
            .ValueContent().MinDesiredWidth(340)[Modes];
        Cat.AddCustomRow(FText::FromString(TEXT("Source"))).NameContent()[SNew(STextBlock).Text(Label(TEXT("Default source"),TEXT("默认源文案")))]
            .ValueContent().MinDesiredWidth(340)[Policies];
        Cat.AddCustomRow(FText::FromString(TEXT("Localization"))).WholeRowContent()[SNew(STextBlock).Text_Static(&Summary)];
        Cat.AddCustomRow(FText::FromString(TEXT("Localization"))).WholeRowContent()
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot()[Button(TEXT("Assistant"),TEXT("本地化助手"),[]{OpenWindow();})]
            +SHorizontalBox::Slot()[Button(TEXT("Open table"),TEXT("打开字符串表"),[]{
                if (auto* Asset=Assistant().Table()) GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
            })]
            +SHorizontalBox::Slot()[Button(TEXT("Dashboard"),TEXT("本地化控制面板"),[]{
                FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TEXT("LocalizationDashboard")));
            })]
        ];
    }
};

void RegisterUI()
{
    FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").RegisterCustomClassLayout(
        UUGCDeveloperSettings::StaticClass()->GetFName(),
        FOnGetDetailCustomizationInstance::CreateLambda([]() -> TSharedRef<IDetailCustomization> {return MakeShared<FDetails>();}));
}

/** 卸载前移除详情布局及所有仍使用模块回调的窗口。 */
void UnregisterUI()
{
    if (auto View=Window.Pin()) View->RequestDestroyWindow();
    if (auto* Module=FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
        Module->UnregisterCustomClassLayout(TEXT("UGCDeveloperSettings"));
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "IDetailsView.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCLocPanelTest,"UGC.Localization.Panel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 构造真实设置布局和候选窗口，检查 Slate 控件能在无渲染的编辑器中初始化。 */
bool FUGCLocPanelTest::RunTest(const FString&)
{
    FDetailsViewArgs Args;
    Args.bUpdatesFromSelection = false;
    auto Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
    Details->SetObject(GetMutableDefault<UUGCDeveloperSettings>());
    auto Panel = SNew(UGCLoc::SAssistant);
    Panel->SlatePrepass(1.f);
    TestTrue(TEXT("panel layout"),Panel->GetDesiredSize().Y > 0);
    return true;
}
#endif

/** @param Key 稳定的剧情键。 @param Location 来源资产。 @param Text 仅在表内已有条目时替换。 */
bool UGCLoc::OfferText(const FString& Key,const FString& Location,FText& Text)
{
    auto& A=Assistant();
    A.Sync();
    if (Text.IsEmpty() || Text.IsFromStringTable()) return false;
    auto* Asset=A.Table();
    if (Asset && Asset->GetStringTable()->FindEntry(FTextKey(Key)))
    {
        Text=FText::FromStringTable(Asset->GetStringTableId(),Key);
        A.Seen.Add(Key);
        return true;
    }
    const auto* Source=FTextInspector::GetSourceString(Text);
    A.Record(Key,Source?*Source:Text.ToString(),Location);
    return false;
}

/** 打开项目字符串表的待处理列表，保留手动审核步骤。 */
void UGCLoc::ReviewCandidates()
{
    Assistant().Save();
    OpenWindow();
}
