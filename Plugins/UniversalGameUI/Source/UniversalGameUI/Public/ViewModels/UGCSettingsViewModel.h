#pragma once
#include "CoreMinimal.h"
#include "ViewModels/UGCObservable.h"
#include "Input/UGCInput.h"
#include "Settings/UGCSettingsSubsystem.h"
#include "UGCSettingsViewModel.generated.h"

/** 自定义偏好页签。宿主通过配置注册子类，内置设置无需知道扩展字段。 */
UCLASS(Abstract, Blueprintable)
class UNIVERSALGAMEUI_API UUGCPreferencePage : public UUGCObservable
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UGC")
    FText Title;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UGC")
    FText Label;
    /** 返回项目扩展项的可读文本。
     * @param Draft 当前可编辑偏好子类。
     */
    UFUNCTION(BlueprintNativeEvent, Category = "UGC")
    FText Value(UUGCPreferencesSave* Draft) const;
    virtual FText Value_Implementation(UUGCPreferencesSave* Draft) const { return FText(); }
    /** 修改当前设置项并发起预览，不直接持久化。
     * @param Draft 扩展页需要修改的偏好副本。
     * @param Direction 递增为 1，递减为 -1。
     */
    UFUNCTION(BlueprintNativeEvent, Category = "UGC")
    void Adjust(UUGCPreferencesSave* Draft, int32 Direction);
    virtual void Adjust_Implementation(UUGCPreferencesSave* Draft, int32 Direction) {}
};

/** 设置编辑会话。UI 订阅 OnChanged，所有持久化、取消和试用逻辑经此对象分发。 */
UCLASS(BlueprintType)
class UNIVERSALGAMEUI_API UUGCSettingsViewModel : public UUGCObservable
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    int32 ResolutionIndex = 0;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    float MasterVolume = 1;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    float SFXVolume = 1;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    float BGMVolume = 1;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bMotionBlurEnabled = true;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bDirty = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bSaving = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FString Culture;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    int32 Mode = 0;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FText Notice;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TArray<FIntPoint> Sizes;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TArray<TObjectPtr<UUGCPreferencePage>> Extensions;
    TArray<FUGCBinding> Bindings;
    int32 CaptureIndex = INDEX_NONE;
    int32 SelectedBinding = INDEX_NONE;
    bool bPad = false;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bTesting = false;
    double Deadline = 0;
    /** 同一事务的多个属性更新完毕后，内置行模型只重建一次。 */
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    int32 Revision = 0;
    /** 从已生效设置创建独立草稿，重新取得按键和显示模式。
     * @param InPlayer 当前菜单所属的本地玩家。
     */
    void BeginEdit(ULocalPlayer* InPlayer);
    /** 设置并预览线性总增益，重复调整仍使用同一份草稿。
     * @param Value 归一化增益，0 静音，1 原音量。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void SetMasterVolume(float Value);
    /** 修改当前设置项并发起预览，不直接持久化。
     * @param ID 设置项的稳定标识。
     * @param Direction 递增为 1，递减为 -1。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Adjust(FName ID, int32 Direction);
    /** 同时重置偏好、键位与显示模式，直到应用前均可撤销。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void ResetToDefaults();
    /** 先检查所有键位，再按需启动视频模式确认；其余数据在确认后提交。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Apply();
    /** 退出按键捕获和显示试用，丢弃未应用的偏好。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void Cancel();
    /** 决定是否继续提交其他设置。
     * @param bKeep 玩家是否同意保留新显示模式。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void ConfirmVideo(bool bKeep);
    /** 项目扩展修改草稿后调用，同步预览、脏标记和界面通知。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void MarkEdited();
    /** 结束按键捕获。保留键、错误设备和冲突键均不写入映射。
     * @param Key 本次捕获的键鼠或手柄按键。
     */
    void Capture(FKey Key);
    void UpdateDraft();
    void CheckDisplay();
    /** 按默认键重新做冲突检查后重置单项。
     * @param Index 当前绑定数组中的下标。
     */
    void ResetBinding(int32 Index);

private:
    void Publish() { UGC_SET_FIELD(Revision, Revision + 1); }
    /** 重建当前显示模式允许的分辨率列表。
     * @param Preferred 优先保留的像素尺寸，失效时回退。
     */
    void RefreshSizes(FIntPoint Preferred);
    void ReadVideo();
    FIntPoint CachedDesktop = FIntPoint::ZeroValue;
    /** 键位成功写入后再提交用户偏好，各自保留重试基准。 */
    void Commit();
    UPROPERTY(Transient)
    TObjectPtr<UUGCSettingsSubsystem> Service;
    UPROPERTY(Transient)
    TObjectPtr<ULocalPlayer> Player;
};
