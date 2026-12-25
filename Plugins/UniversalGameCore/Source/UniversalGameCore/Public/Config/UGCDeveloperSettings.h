#pragma once
#include "Engine/DeveloperSettings.h"
#include "Persistence/UGCGameSave.h"
#include "InputMappingContext.h"
#include "UGCDeveloperSettings.generated.h"

/** 项目接入点。只引用宿主在 DefaultGame.ini 中选定的类型、地图和输入资产。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Game Core"))
class UNIVERSALGAMECORE_API UUGCDeveloperSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    /** 未配置字符串表或缺少键时显示 ?Key?。 */
    UPROPERTY(Config, EditAnywhere, Category = "Localization")
    TSoftObjectPtr<class UStringTable> UIStrings;
    /** 通过此混音应用各分类音量。 */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    TSoftObjectPtr<class USoundMix> UserMix;
    /** 音乐和音效分类的父类。 */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    TSoftObjectPtr<class USoundClass> MasterClass;
    /** 请将背景音乐分配到此分类。 */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    TSoftObjectPtr<class USoundClass> MusicClass;
    /** 请将音效及试听声音分配到此分类。 */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    TSoftObjectPtr<class USoundClass> EffectsClass;
    /** 文化代码与本地原名。新增语言还需在 Dashboard 收集并勾选打包文化。 */
    UPROPERTY(Config, EditAnywhere, Category = "Localization")
    TMap<FString, FString> Languages;
    /** 内置两种基础语言，追加项目注册的非空文化代码并去重。 */
    TArray<FString> CultureCodes() const
    {
        TArray<FString> Codes = {TEXT("en"), TEXT("zh-Hans")};
        for (const auto& Item : Languages)
            if (!Item.Key.IsEmpty())
                Codes.AddUnique(Item.Key);
        return Codes;
    }
    UPROPERTY(Config, EditAnywhere, Category = "Save")
    TSubclassOf<UUGCProgressSave> ProgressSaveClass = UUGCProgressSave::StaticClass();
    UPROPERTY(Config, EditAnywhere, Category = "Save")
    TSubclassOf<UUGCPreferencesSave> PreferencesSaveClass = UUGCPreferencesSave::StaticClass();
    UPROPERTY(Config, EditAnywhere, Category = "Save", meta = (ClampMin = "1", ClampMax = "12"))
    int32 SlotCount = 3;
    /** 需要角色数据的项目在重生空窗期拒绝保存。纯数据项目可关闭。 */
    UPROPERTY(Config, EditAnywhere, Category = "Save")
    bool bRequirePawnCapture = false;
    UPROPERTY(Config, EditAnywhere, Category = "Maps")
    TSoftObjectPtr<UWorld> MainMenu;
    UPROPERTY(Config, EditAnywhere, Category = "Maps")
    TSoftObjectPtr<UWorld> StartMap;
    UPROPERTY(Config, EditAnywhere, Category = "Maps")
    TArray<TSoftObjectPtr<UWorld>> AdditionalMaps;
    UPROPERTY(Config, EditAnywhere, Category = "Input")
    TSoftObjectPtr<UInputMappingContext> GameplayContext;
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    TSoftObjectPtr<class USoundBase> SFXPreview;
    static const UUGCDeveloperSettings* Get() { return GetDefault<UUGCDeveloperSettings>(); }
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
