#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Persistence/UGCGameSave.h"
#include "UGCSaveSubsystem.generated.h"

//抽象接口
UINTERFACE(BlueprintType)
class UNIVERSALGAMECORE_API UUGCSaveParticipant : public UInterface
{
    GENERATED_BODY()
};

/** 在玩家角色上实现。只采集自己的数据，恢复时请使用稳定 ID，不保留跨关卡的 Actor 指针。 */
class UNIVERSALGAMECORE_API IUGCSaveParticipant
{
    GENERATED_BODY()
public:
    /** 在世界切换前采集角色数据，失败时返回 false 阻止覆盖。
     * @param Target 此次写入的独立副本。
     */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "UGC")
    bool CaptureProgress(UUGCProgressSave* Target);
    /** 角色可用后还原进度，避免依赖上一关的对象指针。
     * @param Source 已通过类型和版本校验的存档。
     */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "UGC")
    bool RestoreProgress(UUGCProgressSave* Source);
};

USTRUCT(BlueprintType)
struct FUGCSlot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    EUGCResult Status = EUGCResult::Empty;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FDateTime SavedAt;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    double Seconds = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FUGCSlotEvent, int32, Index, EUGCResult, Result);

/** 单本地用户进度管理。列表预览与正在玩的进度分离，校验通过后才允许跨地图恢复。 */
UCLASS()
class UNIVERSALGAMECORE_API UUGCSaveSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UPROPERTY(BlueprintAssignable, Category = "UGC")
    FUGCSlotEvent OnFinished;
    /** 仅当新游戏的初始地图与进度已验证时触发，读档不会触发。 */
    FSimpleMulticastDelegate OnNewGame;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TArray<FUGCSlot> Slots;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    bool bBusy = false;
    template <class T = UUGCProgressSave> T* GetProgress() const { return Cast<T>(Current); }
    /** 为蓝图返回当前进度，类型不符或尚未进入游戏时为空。
     * @param Type 调用方需要的进度子类，决定输出引脚类型。
     */
    UFUNCTION(BlueprintPure, Category = "UGC", meta = (DeterminesOutputType = "Type"))
    UUGCProgressSave* ReadProgress(TSubclassOf<UUGCProgressSave> Type) const;
    /** 串行读取所有槽位元数据，完成时以索引 -1 广播结果。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void RefreshSlots();
    /** 受理一次保存请求。返回 true 仅代表已受理，写盘结果见 OnFinished。
     * @param Index 从 0 开始的槽号，覆盖提示由调用方负责。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    bool RequestSave(int32 Index);
    /** 校验进度、地图和数据版本后切图，等待角色就绪再恢复。
     * @param Index 从 0 开始的槽号，越界或忙碌时拒绝。
     */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    bool RequestLoad(int32 Index);
    /** 创建空进度并打开开始地图，不覆盖已有槽位。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void NewGame();
    /** 在允许的游戏地图中恢复待加载记录。没有角色时可在生成完成后重试。 */
    UFUNCTION(BlueprintCallable, Category = "UGC")
    void PlayerReady();
    bool IsPlaying() const;

    /** 可持久化的进度发生变化时调用。编辑偏好、打开菜单和时间流逝不计入进度。 */
    UFUNCTION(BlueprintCallable, Category = "UGC|Save")
    void MarkProgressDirty() { ++ProgressRevision; }
    /** 按最后一次成功保存或恢复的版本判断，写入期间的新变化仍需保存。 */
    UFUNCTION(BlueprintPure, Category = "UGC|Save")
    bool HasUnsavedProgress() const { return Current && ProgressRevision != SavedRevision; }

private:
    uint64 ProgressRevision = 0;
    uint64 SavedRevision = 0;
    /** 当前槽读取完成后再处理下一槽，避免多个回调竞争。
     * @param Index 本次读取的槽号。
     */
    void Scan(int32 Index);
    /** 解除忙碌状态并清理临时引用，允许监听者发起下一次请求。
     * @param Index 完成的槽号，-1 表示列表或无指定槽。
     * @param Result 本次操作的最终状态。
     */
    void Finish(int32 Index, EUGCResult Result);
    /** 核对配置白名单和打包资源是否存在。
     * @param Map 候选地图的软引用。
     */
    bool Allowed(const TSoftObjectPtr<UWorld>& Map) const;
    UPROPERTY(Transient)
    TObjectPtr<UUGCProgressSave> Current;
    UPROPERTY(Transient)
    TObjectPtr<UUGCProgressSave> Candidate;
    int32 Loading = INDEX_NONE;
    bool bClosed = false;
    double StartSeconds = 0;
    FTSTicker::FDelegateHandle Timeout;
};
