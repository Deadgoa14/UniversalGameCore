#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Persistence/UGCSaveStore.h"
#include "Config/UGCDeveloperSettings.h"
#include "Localization/UGCText.h"
#include "Internationalization/StringTable.h"
#include "Settings/UGCSettingsSubsystem.h"
#include "Input/UGCInput.h"

/** 统一注册本文件的编辑器自动化用例。 */
#define CORE_TEST(ID, NAME)                                                                                            \
    IMPLEMENT_SIMPLE_AUTOMATION_TEST(ID, "UGC." NAME,                                                                  \
                                     EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)         \
    bool ID::RunTest(const FString&)

/** 拒绝错误领域的存档和未来版本。 */
CORE_TEST(FUGCTypesTest, "Persistence.TypeAndVersion")
{
    using Store = TUGCSaveStore<UUGCProgressSave>;
    auto* Data = Store::Create(UUGCProgressSave::StaticClass());
    TestNotNull(TEXT("configured type"), Data);
    TestTrue(TEXT("reject wrong domain"),
             Store::Check(NewObject<UUGCPreferencesSave>(), Data->GetClass()) == EUGCResult::Incompatible);
    TestTrue(TEXT("corrupt"), Store::Check(nullptr, Data->GetClass()) == EUGCResult::Corrupt);
    Data->Version = 100;
    TestTrue(TEXT("future data protected"), Store::Check(Data, Data->GetClass()) == EUGCResult::Incompatible);
    return true;
}

/** 检查错误提示、退出和音量的字符串表键。 */
CORE_TEST(FUGCLocalTest, "Localization.Keys")
{
    TestEqual(TEXT("missing key"), UGC::Text("UGC_Absent_Test_71D3").ToString(),
              FString(TEXT("?UGC_Absent_Test_71D3?")));
    TGuardValue<TSoftObjectPtr<UStringTable>> NoTable(GetMutableDefault<UUGCDeveloperSettings>()->UIStrings, TSoftObjectPtr<UStringTable>());
    TestEqual(TEXT("no table"), UGC::Text("Quit", "Exit").ToString(), FString(TEXT("?Quit?")));
    return true;
}

/** 校验音量上下限及草稿独立性。 */
CORE_TEST(FUGCPreferencesTest, "Settings.Draft")
{
    auto* P = NewObject<UUGCPreferencesSave>();
    auto* D = DuplicateObject(P, GetTransientPackage());
    D->MasterVolume = 2;
    D->SFXVolume = -1;
    D->Normalize();
    TestEqual(TEXT("upper"), D->MasterVolume, 1.f);
    TestEqual(TEXT("lower"), D->SFXVolume, 0.f);
    TestEqual(TEXT("draft isolated"), P->SFXVolume, 1.f);
    return true;
}

/** 冲突、保留键和跨设备映射都不能提交。 */
CORE_TEST(FUGCBindingTest, "Input.Conflict")
{
    TArray<FUGCBinding> Rows;
    Rows.SetNum(2);
    Rows[0].Key = EKeys::W;
    Rows[1].Key = EKeys::D;
    TestFalse(TEXT("conflict"), UGC::CanAssign(Rows, 0, EKeys::D).IsEmpty());
    TestFalse(TEXT("escape"), UGC::CanAssign(Rows, 0, EKeys::Escape).IsEmpty());
    TestFalse(TEXT("device"), UGC::CanAssign(Rows, 0, EKeys::Gamepad_FaceButton_Left).IsEmpty());
    TestTrue(TEXT("available"), UGC::CanAssign(Rows, 0, EKeys::Q).IsEmpty());
    return true;
}
#endif
