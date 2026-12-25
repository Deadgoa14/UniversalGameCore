#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "ObjectEditorUtils.h"
#include "UAchievements.h"

/** 在编辑器当前语言下核对插件名称、字段显示名、分组及提示。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUniversalAchievementsLanguage, "UGC.Editor.UniversalAchievements",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 从当前编辑器的反射字段读取本地化结果，同时验证分组和工具提示。 */
bool FUniversalAchievementsLanguage::RunTest(const FString&)
{
    const FString Lang = FInternationalization::Get().GetCurrentLanguage()->GetName();
    if (!Lang.StartsWith(TEXT("zh")) && !Lang.StartsWith(TEXT("en")))
        return true;
    const bool Zh = Lang.StartsWith(TEXT("zh"));
    const auto* Settings = GetDefault<UUASettings>();
    TestEqual(TEXT("section"), Settings->GetSectionText().ToString(),
              FString(Zh ? TEXT("通用成就") : TEXT("Universal Achievements")));
    auto CheckSettings = [this, Zh](UStruct* Owner, const TCHAR* Name, const TCHAR* English, const TCHAR* Chinese) {
        const auto* Field = FindFProperty<FProperty>(Owner, Name);
        if (!TestNotNull(Name, Field))
            return;
        TestEqual(Name, Field->GetDisplayNameText().ToString(), FString(Zh ? Chinese : English));
        const auto Localized = [Zh](const FText& Value) {
            const FString String = Value.ToString();
            for (TCHAR C : String)
                if (C >= 0x4E00 && C <= 0x9FFF)
                    return Zh;
            return !String.IsEmpty() && !Zh;
        };
        TestTrue(FString(Name) + TEXT(" tooltip"), Localized(Field->GetToolTipText()));
        TestTrue(FString(Name) + TEXT(" category"), Localized(FObjectEditorUtils::GetCategoryText(Field)));
    };
    CheckSettings(Settings->GetClass(), TEXT("Catalog"), TEXT("Achievement Catalog"), TEXT("成就定义表"));
    CheckSettings(Settings->GetClass(), TEXT("PlatformService"), TEXT("Online Service"), TEXT("平台服务"));
    return true;
}
#endif
