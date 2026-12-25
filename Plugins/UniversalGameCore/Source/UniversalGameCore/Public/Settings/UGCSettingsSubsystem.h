#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Persistence/UGCGameSave.h"
#include "UGCSettingsSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUGCPreferencesEvent, UUGCPreferencesSave*, Preferences);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUGCCommitEvent, bool, bSuccess);

/** 用户偏好事务。草稿保留子类字段，预览不写盘，提交成功后才替换当前实例。 */
UCLASS()
class UNIVERSALGAMECORE_API UUGCSettingsSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UPROPERTY(BlueprintAssignable, Category = "UGC")
    FUGCPreferencesEvent OnApplied;
    UPROPERTY(BlueprintAssignable, Category = "UGC")
    FUGCPreferencesEvent OnPreview;
    UPROPERTY(BlueprintAssignable, Category = "UGC")
    FUGCCommitEvent OnPreferencesSaved;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bReady = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bReadOnly = false;
    template <class T = UUGCPreferencesSave> const T* GetPreferences() const { return Cast<T>(Applied); }
    template <class T = UUGCPreferencesSave> T* GetPreferencesDraft() const { return Cast<T>(Draft); }
    /** 按蓝图请求的类型返回偏好，类型不匹配返回空。
     * @param Type 所需的项目偏好子类。
     * @param bDraft true 读取编辑副本，false 读取当前已应用的数据。
     */
    UFUNCTION(BlueprintPure, Category = "UGC", meta = (DeterminesOutputType = "Type"))
    UUGCPreferencesSave* ReadPreferences(TSubclassOf<UUGCPreferencesSave> Type, bool bDraft = false) const;
    /** 复制已应用子类实例。再次 BeginEdit 会放弃之前的草稿。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void BeginEdit();
    /** 仅保存偏好草稿，蓝图通过 OnPreferencesSaved 取得结果。整页设置应使用 ViewModel.Apply。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void RequestCommit();
    /** 按实际派生类的默认值生成新草稿，仍可取消。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Defaults();
    /** 使用当前草稿试听和预览语言，不写入持久化记录。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Preview();
    /** 通过项目配置的音效分类试听，重复调整时停止上一次播放。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void PreviewSFX();
    /** 放弃当前草稿，恢复声音、语言和显示模式。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Cancel();
    /** 临时应用新模式。即使页面被移除，15 秒未确认也会自动恢复。
     * @param Size 目标像素宽高。
     * @param Mode 窗口、全屏或无边框全屏。
     */
    bool BeginVideoPreview(FIntPoint Size, EWindowMode::Type Mode);
    /** 确认前再次检查显示器和超时状态，实际保留成功才返回 true。
     * @param bKeep 玩家是否接受试用结果。
     */
    bool FinishVideoPreview(bool bKeep);
    bool IsTestingVideo() const { return bVideo; }
    /** 复制草稿并异步写入，成功后才替换应用中的偏好。
     * @param Done 接收本次写入是否成功，忙碌或只读时立即失败。
     */
    void Commit(TFunction<void(bool)> Done);
    /** 音频设备或新地图准备好后，重新应用当前用户配置。 */
    void WorldReady();

private:
    /** 将语言、混音和动态模糊应用到当前世界，不负责写盘。
     * @param Data 经过校验的偏好或草稿。
     * @param bPreview 是否只广播预览事件。
     */
    void ApplyRuntime(UUGCPreferencesSave* Data, bool bPreview);
    UPROPERTY(Transient)
    TObjectPtr<UUGCPreferencesSave> Applied;
    UPROPERTY(Transient)
    TObjectPtr<UUGCPreferencesSave> Draft;
    UPROPERTY(Transient)
    TObjectPtr<UUGCPreferencesSave> Pending;
    TWeakObjectPtr<UWorld> MixWorld;
    TWeakObjectPtr<class UAudioComponent> PreviewComponent;
    bool bVideo = false;
    FIntPoint TrialDesktop = FIntPoint::ZeroValue;
    double TrialEnd = 0;
    FTSTicker::FDelegateHandle VideoTimer;
    bool bShutdown = false;
};
