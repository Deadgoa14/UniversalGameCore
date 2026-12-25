#include "UGCMVVMAdapter.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, UniversalGameMVVM)

/** 解除当前菜单和设置的弱订阅，防止旧页面影响新模型。 */
void UUGCMVVMAdapter::Unsubscribe()
{
    if (IsValid(Menu)) Menu->Changes().Remove(MenuHandle);
    if (IsValid(Settings)) Settings->Changes().Remove(SettingsHandle);
    MenuHandle.Reset();
    SettingsHandle.Reset();
}

void UUGCMVVMAdapter::BeginDestroy()
{
    Unsubscribe();
    Super::BeginDestroy();
}

/** 重新连接模型并同步初始数据。
 * @param InMenu 当前玩家的菜单模型，传空即解除绑定。
 */
void UUGCMVVMAdapter::BindMenu(UUGCMenuViewModel* InMenu)
{
    if (Menu == InMenu && Settings == (InMenu ? InMenu->Settings.Get() : nullptr)) return;
    Unsubscribe();
    Menu = InMenu;
    Settings = InMenu ? InMenu->Settings.Get() : nullptr;
    if (Menu) MenuHandle = Menu->Changes().AddUObject(this, &ThisClass::Sync);
    if (Settings) SettingsHandle = Settings->Changes().AddUObject(this, &ThisClass::Sync);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Menu);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Settings);
    Sync(nullptr, NAME_None);
}

/** 将变化值同步到适配器，首次绑定全量刷新。
 * @param Sender 触发通知的模型，空表示初始化。
 * @param Field 发生变化的字段，None 表示全部。
 */
void UUGCMVVMAdapter::Sync(UObject* Sender, FName Field)
{
    if (!Sender || Sender == Menu)
    {
        if (Field.IsNone() || Field == TEXT("FooterActions"))
        {
            FooterActions = Menu ? Menu->FooterActions : TArray<FUGCRow>();
            UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(FooterActions);
        }
        if (Field.IsNone() || Field == TEXT("Rows"))
        {
            Rows = Menu ? Menu->Rows : TArray<FUGCRow>();
            UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Rows);
        }
        if (Field.IsNone() || Field == TEXT("Title")) UE_MVVM_SET_PROPERTY_VALUE(Title, Menu ? Menu->Title : FText());
        if (Field.IsNone() || Field == TEXT("Message")) UE_MVVM_SET_PROPERTY_VALUE(Message, Menu ? Menu->Message : FText());
        if (Field.IsNone() || Field == TEXT("HUD")) UE_MVVM_SET_PROPERTY_VALUE(HUD, Menu ? Menu->HUD : FText());
        if (Field.IsNone() || Field == TEXT("Tab")) UE_MVVM_SET_PROPERTY_VALUE(Tab, Menu ? Menu->Tab : 0);
    }
    if (!Sender || Sender == Settings)
    {
        if (Field.IsNone() || Field == TEXT("MasterVolume"))
            UE_MVVM_SET_PROPERTY_VALUE(MasterVolume, Settings ? Settings->MasterVolume : 1);
        if (Field.IsNone() || Field == TEXT("SFXVolume"))
            UE_MVVM_SET_PROPERTY_VALUE(SFXVolume, Settings ? Settings->SFXVolume : 1);
        if (Field.IsNone() || Field == TEXT("BGMVolume"))
            UE_MVVM_SET_PROPERTY_VALUE(BGMVolume, Settings ? Settings->BGMVolume : 1);
        if (Field.IsNone() || Field == TEXT("bMotionBlurEnabled"))
            UE_MVVM_SET_PROPERTY_VALUE(bMotionBlurEnabled, Settings ? Settings->bMotionBlurEnabled : true);
        if (Field.IsNone() || Field == TEXT("bDirty"))
            UE_MVVM_SET_PROPERTY_VALUE(bDirty, Settings ? Settings->bDirty : false);
        if (Field.IsNone() || Field == TEXT("bSaving"))
            UE_MVVM_SET_PROPERTY_VALUE(bSaving, Settings ? Settings->bSaving : false);
        if (Field.IsNone() || Field == TEXT("Mode"))
            UE_MVVM_SET_PROPERTY_VALUE(Mode, Settings ? Settings->Mode : 0);
        if (Field.IsNone() || Field == TEXT("ResolutionIndex"))
            UE_MVVM_SET_PROPERTY_VALUE(ResolutionIndex, Settings ? Settings->ResolutionIndex : 0);
        if (Field.IsNone() || Field == TEXT("Culture"))
            UE_MVVM_SET_PROPERTY_VALUE(Culture, Settings ? Settings->Culture : FString());
        if (Field.IsNone() || Field == TEXT("Notice"))
            UE_MVVM_SET_PROPERTY_VALUE(Notice, Settings ? Settings->Notice : FText());
        if (Field.IsNone() || Field == TEXT("Revision"))
            UE_MVVM_SET_PROPERTY_VALUE(Revision, Settings ? Settings->Revision : 0);
    }
}

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCAdapterTest, "UGC.Optional.Adapter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUGCAdapterTest::RunTest(const FString&)
{
    auto* Adapter = NewObject<UUGCMVVMAdapter>();
    auto* First = NewObject<UUGCMenuViewModel>();
    auto* Second = NewObject<UUGCMenuViewModel>();
    First->Settings = NewObject<UUGCSettingsViewModel>();
    First->Settings->MasterVolume = 0.3f;
    Adapter->BindMenu(First);
    TestEqual(TEXT("initial"), Adapter->MasterVolume, 0.3f);
    First->UpdateHUD(FText::FromString(TEXT("Active")));
    TestEqual(TEXT("live event"), Adapter->HUD.ToString(), FString(TEXT("Active")));
    Adapter->BindMenu(Second);
    First->UpdateHUD(FText::FromString(TEXT("Stale")));
    TestTrue(TEXT("old binding removed"), Adapter->HUD.IsEmpty());
    TestEqual(TEXT("settings cleared"), Adapter->MasterVolume, 1.f);
    Adapter->BindMenu(nullptr);
    return true;
}
#endif
