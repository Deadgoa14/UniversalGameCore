#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "StarterGame.h"
#include "Config/UGCDeveloperSettings.h"
#include "Routing/UGCUISettings.h"
#include "Widgets/UGCPage.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "Persistence/UGCSaveStore.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundClass.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"

/** 确认地图、页面与音频分类都能从宿主配置解析。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStarterAssetsTest, "UGC.Boot.Config",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 检查可加载的宿主配置，包含 BGM 与 SFX 对主音量分类的归属。 */
bool FStarterAssetsTest::RunTest(const FString&)
{
    auto* Core = UUGCDeveloperSettings::Get();
    TestTrue(TEXT("main"), FPackageName::DoesPackageExist(Core->MainMenu.GetLongPackageName()));
    TestTrue(TEXT("game"), FPackageName::DoesPackageExist(Core->StartMap.GetLongPackageName()));
    TestNotNull(TEXT("context"), Core->GameplayContext.LoadSynchronous());
    const auto* UI = GetDefault<UUGCUISettings>();
    TestEqual(TEXT("routes"), UI->Pages.Num(), 6);
    for (const auto& Pair : UI->Pages)
        TestNotNull(*Pair.Key.ToString(), Pair.Value.LoadSynchronous());
    for (auto Name : {TEXT("Pickup"), TEXT("Ambience")})
    {
        FString Path = FString(TEXT("/Game/UniversalGameStarter/Audio/")) + Name + TEXT(".") + Name;
        auto* Wave = LoadObject<USoundWave>(nullptr, *Path);
        auto* Group = Wave ? Wave->GetSoundClass() : nullptr;
        TestNotNull(Name, Group);
        if (Group)
        {
            TestEqual(TEXT("group"), Group->GetName(),
                      FString(FString(Name) == TEXT("Pickup") ? TEXT("SC_UGC_SFX") : TEXT("SC_UGC_BGM")));
            TestTrue(TEXT("master"), Group->ParentClass && Group->ParentClass->GetName() == TEXT("SC_UGC_Master"));
        }
    }
    return true;
}

/** 通过引擎序列化往返检查项目子类字段。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStarterSaveTest, "UGC.Save.SubclassRoundTrip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 在内存中往返进度对象，避免污染本地存档槽。 */
bool FStarterSaveTest::RunTest(const FString&)
{
    using Store = TUGCSaveStore<UUGCProgressSave>;
    auto* Data = Store::Create(UUGCDeveloperSettings::Get()->ProgressSaveClass);
    auto* Actual = Cast<UStarterSaveGame>(Data);
    if (!TestNotNull(TEXT("configured subclass"), Actual))
        return false;
    Actual->Collected.Add("Crystal_01");
    TArray<uint8> Bytes;
    TestTrue(TEXT("write"), UGameplayStatics::SaveGameToMemory(Actual, Bytes));
    auto* Restored = Cast<UStarterSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
    TestTrue(TEXT("roundtrip"), Restored && Restored->Collected.Contains("Crystal_01"));
    return true;
}

/** 重复设置同一提示不应产生第二次通知，解绑后不再收到事件。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStarterBindingTest, "UGC.Binding.Notify",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 验证派生草稿的隔离，检查解绑前后的 HUD 事件次数。 */
bool FStarterBindingTest::RunTest(const FString&)
{
    auto* VM = NewObject<UStarterCameraTab>();
    auto* Draft = NewObject<UStarterPreferences>();
    auto* Baseline = DuplicateObject(Draft, GetTransientPackage());
    VM->Adjust(Draft, 1);
    TestTrue(TEXT("extension adjusted"), FMath::IsNearlyEqual(Draft->Sensitivity, 1.1f));
    TestEqual(TEXT("original not mutated"), Baseline->Sensitivity, 1.f);
    auto* Menu = NewObject<UUGCMenuViewModel>();
    int32 Count = 0;
    IUGCChangeSource& Source = *Menu;
    const FDelegateHandle Handle = Source.Changes().AddLambda([Menu, &Count](UObject* Sender, FName Field) {
        if (Sender == Menu && Field == GET_MEMBER_NAME_CHECKED(UUGCMenuViewModel, HUD))
            ++Count;
    });
    const auto Text = FText::FromString(TEXT("pickup"));
    Menu->UpdateHUD(Text);
    Menu->UpdateHUD(Text);
    TestEqual(TEXT("only changes notify"), Count, 1);
    Source.Changes().Remove(Handle);
    Menu->UpdateHUD(FText::FromString(TEXT("other")));
    TestEqual(TEXT("unsubscribed"), Count, 1);
    return true;
}
#endif
