#pragma once
#include "Persistence/UGCGameSave.h"
#include "Kismet/GameplayStatics.h"

/**
 * 无状态存储器。在游戏线程调用。调用方用 UPROPERTY 持有对象，并在回调中验证请求仍有效。
 * 仅 Empty 表示可以新建。类型和版本校验失败绝不触发写盘。
 */
template <class TBase> struct TUGCSaveStore
{
    static_assert(TIsDerivedFrom<TBase, UUGCGameSave>::IsDerived);
    /** 按配置创建项目的派生对象。空类或抽象类返回空。
     * @param Class 具体进度类或偏好类。
     */
    static TBase* Create(TSubclassOf<TBase> Class)
    {
        return Class && !Class->HasAnyClassFlags(CLASS_Abstract)
                   ? Cast<TBase>(UGameplayStatics::CreateSaveGameObject(Class))
                   : nullptr;
    }
    /** 读取后校验类型、版本和业务字段，仅允许向前迁移。
     * @param Raw 引擎反序列化出的候选对象。
     * @param Class 当前宿主配置的数据类。
     */
    static EUGCResult Check(USaveGame* Raw, TSubclassOf<TBase> Class)
    {
        if (!Raw)
            return EUGCResult::Corrupt;
        if (!Class || Raw->GetClass() != Class.Get())
            return EUGCResult::Incompatible;
        auto* Object = CastChecked<TBase>(Raw);
        const int32 Target = Class.GetDefaultObject()->Version;
        if (Object->Version > Target || (Object->Version < Target && !Object->Upgrade(Target)))
            return EUGCResult::Incompatible;
        Object->Version = Target;
        return Object->IsPayloadValid() ? EUGCResult::Ok : EUGCResult::Corrupt;
    }
    using Callback = TFunction<void(EUGCResult, TBase*)>;
    /** 空槽可能同步返回，其他读取在完成回调交付。
     * @param Slot 包含用途前缀的物理槽名。
     * @param User 平台本地用户索引。
     * @param Class 期望的实际派生类。
     * @param Done 接收结果码及通过校验的对象。
     */
    static void LoadAsync(const FString& Slot, int32 User, TSubclassOf<TBase> Class, Callback Done)
    {
        if (!UGameplayStatics::DoesSaveGameExist(Slot, User))
        {
            Done(EUGCResult::Empty, nullptr);
            return;
        }
        UGameplayStatics::AsyncLoadGameFromSlot(
            Slot, User,
            FAsyncLoadGameFromSlotDelegate::CreateLambda([Class, Done](const FString&, int32, USaveGame* Raw) {
                auto Result = Check(Raw, Class);
                Done(Result, Result == EUGCResult::Ok ? Cast<TBase>(Raw) : nullptr);
            }));
    }
    /** 写入前检查载荷，完成前由调用者保持强引用。
     * @param Slot 写入的物理槽名。
     * @param User 平台本地用户索引。
     * @param Object 已采集完成的存档快照。
     * @param Done true 表示写盘完成。
     */
    static void SaveAsync(const FString& Slot, int32 User, TBase* Object, TFunction<void(bool)> Done)
    {
        if (!Object || !Object->IsPayloadValid())
        {
            Done(false);
            return;
        }
        UGameplayStatics::AsyncSaveGameToSlot(
            Object, Slot, User,
            FAsyncSaveGameToSlotDelegate::CreateLambda([Done](const FString&, int32, bool bOK) { Done(bOK); }));
    }
};
