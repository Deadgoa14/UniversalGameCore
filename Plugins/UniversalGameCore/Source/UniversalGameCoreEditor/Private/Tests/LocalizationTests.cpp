#if WITH_DEV_AUTOMATION_TESTS
#include "UGCLocalization.h"
#include "Config/UGCDeveloperSettings.h"
#include "Localization/UGCText.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Editor.h"
#include "Editor/Transactor.h"
#include "Misc/AutomationTest.h"

using namespace UGCLoc;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCCollectTest,"UGC.Localization.Collection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 验证三种模式、去重、默认文案、冲突保护以及编辑器专用通知。 */
bool FUGCCollectTest::RunTest(const FString&)
{
    FAssistant A;
    A.Mode = EMode::Release;
    A.Observe(TEXT("Silent"),TEXT(""),false);
    TestTrue(TEXT("release has no history"),A.Seen.IsEmpty());
    A.Mode = EMode::Collect;
    A.Policy = EPolicy::Humanize;
    A.Observe(TEXT("BGMVolume"),TEXT(""),false);
    A.Observe(TEXT("BGMVolume"),TEXT(""),false);
    TestEqual(TEXT("unique"),A.Pending.Num(),1);
    TestEqual(TEXT("split"),A.Pending[TEXT("BGMVolume")].Value,FString(TEXT("BGM Volume")));
    TestEqual(TEXT("namespace"),Suggest(TEXT("UI.Audio.open_inventory"),A.Policy),FString(TEXT("Open Inventory")));
    TestTrue(TEXT("collect never writes"),A.AutoBatch.IsEmpty());
    A.Mode = EMode::Auto;
    A.Ignored.Add(TEXT("Skip"));
    A.Observe(TEXT("Skip"),TEXT(""),false);
    A.Observe(TEXT("Existing"),TEXT(""),true);
    auto Handle = UGC::OnTextLookup().AddLambda([&](const FString& Key,const FString& Source,bool Found){
        A.Observe(Key,Source,Found);
    });
    UGC_TEXT("UGC_Test_28D0","Test source");
    UGC::OnTextLookup().Remove(Handle);
    TestEqual(TEXT("auto queue"),A.AutoBatch.Num(),1);
    if (!TestTrue(TEXT("lookup"),A.Pending.Contains(TEXT("UGC_Test_28D0")))) return false;
    TestEqual(TEXT("explicit source"),A.Pending[TEXT("UGC_Test_28D0")].Value,FString(TEXT("Test source")));
    A.Record(TEXT("UGC_Test_28D0"),TEXT("Different"),TEXT("unit.cpp:1"));
    TestTrue(TEXT("conflict"),A.Pending[TEXT("UGC_Test_28D0")].Conflict);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCScannerTest,"UGC.Localization.Scanner",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 验证注释过滤、包装常量、源码行号，以及动态键不会被当成常量。 */
bool FUGCScannerTest::RunTest(const FString&)
{
    const auto Hits = Parse(TEXT("// UGC::Text(\"Skip\")\nUGC::Text(FName(TEXT(\"Alpha\")));\n")
        TEXT("/* UGC::Text(\"Oops\") */ UGC_TEXT(\"Beta\", \"Enter \\\"home\\\"\");\n")
        TEXT("const char* x = \"UGC::Text(\\\"Fake\\\")\"; UGC::Text(Dynamic);\n")
        TEXT("using UGC::Text; Text(\"Gamma\"); UGC::Text(\"Prefix\" + Suffix);"));
    if (!TestEqual(TEXT("three calls"),Hits.Num(),3)) return false;
    TestEqual(TEXT("wrapped"),Hits[0].Key,FString(TEXT("Alpha")));
    TestEqual(TEXT("line"),Hits[0].Line,2);
    TestEqual(TEXT("literal"),Hits[1].Source,FString(TEXT("Enter \"home\"")));
    TestEqual(TEXT("using"),Hits[2].Key,FString(TEXT("Gamma")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCWriteTest,"UGC.Localization.TableTransaction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 只修改测试专用内存包；确认当前撤销事务属于本测试后再执行撤销和重做。 */
bool FUGCWriteTest::RunTest(const FString&)
{
    const FString PackageName = TEXT("/Temp/UGCLoc_") + FGuid::NewGuid().ToString();
    auto* Package = CreatePackage(*PackageName);
    auto* Asset = NewObject<UStringTable>(Package,TEXT("TempTable"),RF_Public | RF_Transactional);
    auto Data = Asset->GetMutableStringTable();
    Data->SetSourceString(FTextKey(TEXT("Existing")),TEXT("Original"),FString());
    FAssistant A;
    A.Path = Asset->GetPathName();
    for (auto Key : {TEXT("Existing"),TEXT("Alpha"),TEXT("Beta")})
        A.Record(Key,TEXT(""),TEXT("PIE"));
    const TSet<FString> Keys{TEXT("Existing"),TEXT("Alpha"),TEXT("Beta")};
    TestEqual(TEXT("null target"),A.Add(nullptr,Keys),0);
    const auto Previous = GEditor->Trans->GetUndoContext().TransactionId;
    TestEqual(TEXT("insert"),A.Add(Asset,Keys),2);
    FString Value;
    Data->GetSourceString(FTextKey(TEXT("Existing")),Value);
    TestEqual(TEXT("preserve"),Value,FString(TEXT("Original")));
    Data->GetSourceString(FTextKey(TEXT("Alpha")),Value);
    TestEqual(TEXT("default"),Value,FString(TEXT("Alpha")));
    TestEqual(TEXT("repeat"),A.Add(Asset,Keys),0);
    const auto Now = GEditor->Trans->GetUndoContext();
    if (TestTrue(TEXT("own transaction"),Now.TransactionId != Previous &&
        Now.Title.EqualTo(Label(TEXT("Add string table keys"),TEXT("添加字符串表键")))))
    {
        TestTrue(TEXT("undo"),GEditor->UndoTransaction());
        TestFalse(TEXT("both removed"),Data->FindEntry(FTextKey(TEXT("Alpha"))).IsValid() ||
                                      Data->FindEntry(FTextKey(TEXT("Beta"))).IsValid());
        TestTrue(TEXT("redo"),GEditor->RedoTransaction());
        TestTrue(TEXT("returned"),Data->FindEntry(FTextKey(TEXT("Alpha"))).IsValid());
    }
    Package->SetDirtyFlag(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCAuditTest,"UGC.Localization.Audit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 检查格式顺序、丢失参数及真实 UE 翻译档案的缺失和过期条目。 */
bool FUGCAuditTest::RunTest(const FString&)
{
    TestTrue(TEXT("reordered"),SameArguments(TEXT("{0} {Name}"),TEXT("{Name} {0}")));
    TestFalse(TEXT("missing"),SameArguments(TEXT("{0} {1}"),TEXT("{0}")));
    TestFalse(TEXT("changed"),SameArguments(TEXT("{Count}"),TEXT("{Name}")));
    auto* Asset = NewObject<UStringTable>();
    auto Data = Asset->GetMutableStringTable();
    Data->SetNamespace(TEXT("TestNS"));
    for (auto Key : {TEXT("Missing"),TEXT("Format"),TEXT("Stale"),TEXT("Ok")})
        Data->SetSourceString(FTextKey(Key),TEXT("Hello {0}"),FString());
    const FString File = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(),TEXT("UGCLoc"),TEXT(".archive"));
    const FString Fixture = TEXT(R"json({"FormatVersion":2,"Namespace":"TestNS","Children":[
        {"Key":"Format","Source":{"Text":"Hello {0}"},"Translation":{"Text":"Hi"}},
        {"Key":"Stale","Source":{"Text":"Old {0}"},"Translation":{"Text":"Hi {0}"}},
        {"Key":"Ok","Source":{"Text":"Hello {0}"},"Translation":{"Text":"Hi {0}"}}
    ]})json");
    if (!FFileHelper::SaveStringToFile(Fixture,*File)) return false;
    FAssistant A;
    A.CheckArchive(File,TEXT("test"),Asset);
    IFileManager::Get().Delete(*File);
    TestEqual(TEXT("three findings"),A.Issues.Num(),3);
    for (auto Key : {TEXT("Missing"),TEXT("Format"),TEXT("Stale")})
        TestTrue(Key,A.Issues.ContainsByPredicate([Key](const FString& S){return S.Contains(Key);}));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGCLocFilesTest,"UGC.Localization.SourceFiles",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 在独立目录中检查重复扫描、排除目录和过期候选清理，不改项目表。 */
bool FUGCLocFilesTest::RunTest(const FString&)
{
    FAssistant A;
    A.Roots = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("UGCLocTest")/FGuid::NewGuid().ToString());
    const FString File = A.Roots/TEXT("Input.cpp");
    const FString Excluded = A.Roots/TEXT("Tests/Editor.cpp");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Excluded),true);
    FFileHelper::SaveStringToFile(TEXT("UGC::Text(\"UGC_Test_51F8\");"),*File);
    FFileHelper::SaveStringToFile(TEXT("UGC::Text(\"IgnoreMe\");"),*Excluded);
    A.Scan();
    A.Scan();
    TestTrue(TEXT("scanned"),A.Scanned);
    TestEqual(TEXT("exclude tests"),A.StaticKeys.Num(),1);
    TestTrue(TEXT("pending"),A.Pending.Contains(TEXT("UGC_Test_51F8")));
    FFileHelper::SaveStringToFile(TEXT("// removed"),*File);
    A.Scan();
    TestTrue(TEXT("prune stale"),A.Pending.IsEmpty());
    IFileManager::Get().Delete(*File);
    IFileManager::Get().Delete(*Excluded);
    IFileManager::Get().DeleteDirectory(*FPaths::GetPath(Excluded));
    IFileManager::Get().DeleteDirectory(*A.Roots);
    return true;
}
#endif
