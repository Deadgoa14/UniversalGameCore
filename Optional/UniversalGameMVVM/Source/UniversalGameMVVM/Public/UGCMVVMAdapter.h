#pragma once
#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "UGCMVVMAdapter.generated.h"

/** 可选的单向 FieldNotify 适配器。所有写操作仍委托 Menu 和 Settings，避免两套数据相互覆盖。 */
UCLASS(BlueprintType, Blueprintable)
class UNIVERSALGAMEMVVM_API UUGCMVVMAdapter : public UMVVMViewModelBase
{
    GENERATED_BODY()
public:
    /** 重新连接模型并同步初始数据。
     * @param InMenu 当前玩家的菜单模型，传空即解除绑定。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC|MVVM")
    void BindMenu(UUGCMenuViewModel* InMenu);
    virtual void BeginDestroy() override;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    TObjectPtr<UUGCMenuViewModel> Menu;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    TObjectPtr<UUGCSettingsViewModel> Settings;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    TArray<FUGCRow> Rows;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    TArray<FUGCRow> FooterActions;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    FText Title;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    FText Message;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    FText HUD;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    int32 Tab = 0;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    float MasterVolume = 1;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    float SFXVolume = 1;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    float BGMVolume = 1;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    bool bMotionBlurEnabled = true;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    bool bDirty = false;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    bool bSaving = false;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    int32 Mode = 0;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    int32 ResolutionIndex = 0;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    FString Culture;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    FText Notice;
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "UGC")
    int32 Revision = 0;

private:
    /** 解除当前菜单和设置的弱订阅，防止旧页面影响新模型。 */
    void Unsubscribe();
    /** 将变化值同步到适配器，首次绑定全量刷新。
     * @param Sender 触发通知的模型，空表示初始化。
     * @param Field 发生变化的字段，None 表示全部。
     */
    void Sync(UObject* Sender, FName Field);
    FDelegateHandle MenuHandle;
    FDelegateHandle SettingsHandle;
};
