#include "Modules/ModuleManager.h"

#include "UHUpdates.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalHotUpdateEditorModule final : public FDefaultModuleImpl
{
public:
    /** 在编辑器启动后注册该插件的项目设置翻译。 */
    virtual void StartupModule() override
    {
        if (!GIsEditor)
            return;
        TArray<FPolyglotTextData> Entries;
        auto Add = [&Entries](const TCHAR* Namespace, const FString& Key, const TCHAR* Native, const TCHAR* Chinese) {
            auto& Item =
                Entries.Emplace_GetRef(ELocalizedTextSourceCategory::Editor, Namespace, Key, Native, TEXT("en"));
            Item.AddLocalizedString(TEXT("zh-Hans"), Chinese);
            Item.AddLocalizedString(TEXT("zh"), Chinese);
        };
        auto Property = [&Add](UStruct* Owner, FName Name, const TCHAR* Category, const TCHAR* Label,
                               const TCHAR* LocalLabel, const TCHAR* Hint, const TCHAR* LocalHint) {
            FProperty* Field = FindFProperty<FProperty>(Owner, Name);
            check(Field);
            Field->SetMetaData(TEXT("Category"), Category);
            Field->SetMetaData(TEXT("DisplayName"), Label);
            Field->SetMetaData(TEXT("ToolTip"), Hint);
            const FString Key = Field->GetFullGroupName(false);
            Add(TEXT("UObjectDisplayNames"), Key, Label, LocalLabel);
            Add(TEXT("UObjectToolTips"), Key, Hint, LocalHint);
        };

        UClass* Type = UUHSettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Universal Hot Update settings"));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Hot Update"), TEXT("通用热更新"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Universal Hot Update settings"), TEXT("通用热更新设置"));
        Add(TEXT("UObjectCategory"), TEXT("UH Release"), TEXT("UH Release"), TEXT("数据更新"));
        Property(Type, TEXT("Endpoint"), TEXT("UH Release"), TEXT("Update URL"), TEXT("更新地址"),
                 TEXT("The HTTPS address of a signed package. Leave blank for offline mode."),
                 TEXT("签名包的 HTTPS 地址，留空时使用离线模式。"));
        Property(Type, TEXT("PublicKey"), TEXT("UH Release"), TEXT("Signing Public Key"), TEXT("发布公钥"),
                 TEXT("Base64 DER public key. Never use a private key here."),
                 TEXT("填写 Base64 编码的 DER 公钥，切勿填写私钥。"));
        Property(Type, TEXT("ClientBuild"), TEXT("UH Release"), TEXT("Client Build"), TEXT("客户端版本号"),
                 TEXT("Integer used to check the supported client range."), TEXT("检查更新包适用版本区间的整数。"));
        Property(Type, TEXT("ActivationMap"), TEXT("UH Release"), TEXT("Activation Map"), TEXT("允许生效的地图"),
                 TEXT("Use the main menu map to prevent changes during gameplay."),
                 TEXT("建议选择主菜单地图，防止游戏中途切换数值。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
    }
};
IMPLEMENT_MODULE(FUniversalHotUpdateEditorModule, UniversalHotUpdateEditor)
