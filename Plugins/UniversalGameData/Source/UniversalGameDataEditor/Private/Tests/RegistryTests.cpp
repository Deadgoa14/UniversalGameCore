#if WITH_DEV_AUTOMATION_TESTS
#include "UGDRegistry.h"
#include "Misc/AutomationTest.h"

/** 禁止空表和越界行混入基础数据。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUGDBoundsTest, "UGC.Data.Bounds",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** 增加非法行后再次校验，确认整表被拒绝并能定位错误行。 */
bool FUGDBoundsTest::RunTest(const FString&)
{
    FName Invalid;
    auto* Table = NewObject<UDataTable>();
    Table->RowStruct = FUGDBalanceRow::StaticStruct();
    TestFalse(TEXT("empty"), UUGDRegistry::ValidateTable(Table, Invalid));
    FUGDBalanceRow Item;
    Item.Value = 12;
    Table->AddRow("Speed", Item);
    TestTrue(TEXT("valid"), UUGDRegistry::ValidateTable(Table, Invalid));
    Item.Minimum = 15;
    Table->AddRow("Bad", Item);
    TestFalse(TEXT("reject whole table"), UUGDRegistry::ValidateTable(Table, Invalid));
    TestEqual(TEXT("bad key"), Invalid, FName("Bad"));
    return true;
}
#endif
