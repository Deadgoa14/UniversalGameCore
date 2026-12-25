#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "ObjectEditorUtils.h"
#include "Config/UGCDeveloperSettings.h"

/** 在编辑器当前语言下核对插件名称、字段显示名、分组及提示。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUniversalGameCoreLanguage, "UGC.Editor.UniversalGameCore",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 从当前编辑器的反射字段读取本地化结果，同时验证分组和工具提示。 */
bool FUniversalGameCoreLanguage::RunTest(const FString&)
{
    const FString Lang = FInternationalization::Get().GetCurrentLanguage()->GetName();
    if (!Lang.StartsWith(TEXT("zh")) && !Lang.StartsWith(TEXT("en")))
        return true;
    const bool Zh = Lang.StartsWith(TEXT("zh"));
    const auto* Settings = GetDefault<UUGCDeveloperSettings>();
    TestEqual(TEXT("section"), Settings->GetSectionText().ToString(),
              FString(Zh ? TEXT("通用游戏核心") : TEXT("Universal Game Core")));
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
    CheckSettings(Settings->GetClass(), TEXT("Languages"), TEXT("Additional Languages"), TEXT("新增语言"));
    CheckSettings(Settings->GetClass(), TEXT("ProgressSaveClass"), TEXT("Progress Save Class"), TEXT("游戏存档类"));
    CheckSettings(Settings->GetClass(), TEXT("PreferencesSaveClass"), TEXT("Preferences Save Class"),
                  TEXT("用户偏好类"));
    CheckSettings(Settings->GetClass(), TEXT("SlotCount"), TEXT("Save Slot Count"), TEXT("存档槽数量"));
    CheckSettings(Settings->GetClass(), TEXT("bRequirePawnCapture"), TEXT("Require Pawn Capture"),
                  TEXT("要求角色参与存档"));
    CheckSettings(Settings->GetClass(), TEXT("MainMenu"), TEXT("Main Menu Map"), TEXT("主菜单地图"));
    CheckSettings(Settings->GetClass(), TEXT("StartMap"), TEXT("Starting Map"), TEXT("初始地图"));
    CheckSettings(Settings->GetClass(), TEXT("AdditionalMaps"), TEXT("Additional Save Maps"), TEXT("其他可存档地图"));
    CheckSettings(Settings->GetClass(), TEXT("GameplayContext"), TEXT("Gameplay Mapping Context"),
                  TEXT("游戏输入映射上下文"));
    CheckSettings(Settings->GetClass(), TEXT("SFXPreview"), TEXT("Sound Effect Preview"), TEXT("试听音效"));
    return true;
}
#endif
