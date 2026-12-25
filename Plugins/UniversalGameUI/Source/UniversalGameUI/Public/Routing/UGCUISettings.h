#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "CommonInputBaseTypes.h"
#include "UGCUISettings.generated.h"

class UUGCPreferencePage;
class UUGCPage;

/** 将状态标签和项目的 Widget Blueprint 关联。软引用目标应加入 Cook。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Game UI"))
class UNIVERSALGAMEUI_API UUGCUISettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    /** 仅在宿主主动启用时自动挂载菜单和游戏 HUD。 */
    UPROPERTY(Config, EditAnywhere, Category = "Navigation")
    bool bAutoStartUI = false;
    /** 菜单导航期间启用。 */
    UPROPERTY(Config, EditAnywhere, Category = "Navigation")
    TSoftObjectPtr<class UInputMappingContext> MenuContext;
    /** 用于 CommonUI 确认操作。 */
    UPROPERTY(Config, EditAnywhere, Category = "Navigation")
    TSoftObjectPtr<class UInputAction> AcceptAction;
    /** 用于 CommonUI 返回操作。 */
    UPROPERTY(Config, EditAnywhere, Category = "Navigation")
    TSoftObjectPtr<class UInputAction> CancelAction;
    UPROPERTY(Config, EditAnywhere, Category = "UGC")
    TMap<FGameplayTag, TSoftClassPtr<UUGCPage>> Pages;
    UPROPERTY(Config, EditAnywhere, Category = "UGC")
    TArray<TSoftClassPtr<UUGCPreferencePage>> ExtraTabs;
    UPROPERTY(Config, EditAnywhere, Category = "UGC")
    FLinearColor Accent = FLinearColor(0.35f, 0.94f, 0.74f);
    UPROPERTY(Config, EditAnywhere, Category = "UGC")
    FString Brand = TEXT("UNIVERSAL");
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};

/** CommonUI 默认确认与返回动作。 */
UCLASS()
class UNIVERSALGAMEUI_API UUGCInputData : public UCommonUIInputData
{
    GENERATED_BODY()
public:
    UUGCInputData();
};
