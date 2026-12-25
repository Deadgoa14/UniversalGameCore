#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "ObjectEditorUtils.h"
#include "UHUpdates.h"

/** 在编辑器当前语言下核对插件名称、字段显示名、分组及提示。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUniversalHotUpdateLanguage, "UGC.Editor.UniversalHotUpdate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 从当前编辑器的反射字段读取本地化结果，同时验证分组和工具提示。 */
bool FUniversalHotUpdateLanguage::RunTest(const FString&)
{
    const FString Lang = FInternationalization::Get().GetCurrentLanguage()->GetName();
    if (!Lang.StartsWith(TEXT("zh")) && !Lang.StartsWith(TEXT("en")))
        return true;
    const bool Zh = Lang.StartsWith(TEXT("zh"));
    const auto* Settings = GetDefault<UUHSettings>();
    TestEqual(TEXT("section"), Settings->GetSectionText().ToString(),
              FString(Zh ? TEXT("通用热更新") : TEXT("Universal Hot Update")));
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
    CheckSettings(Settings->GetClass(), TEXT("Endpoint"), TEXT("Update URL"), TEXT("更新地址"));
    CheckSettings(Settings->GetClass(), TEXT("PublicKey"), TEXT("Signing Public Key"), TEXT("发布公钥"));
    CheckSettings(Settings->GetClass(), TEXT("ClientBuild"), TEXT("Client Build"), TEXT("客户端版本号"));
    CheckSettings(Settings->GetClass(), TEXT("ActivationMap"), TEXT("Activation Map"), TEXT("允许生效的地图"));
    return true;
}
#endif
