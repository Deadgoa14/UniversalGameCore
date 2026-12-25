#pragma once
#include "CoreMinimal.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "UGCInput.generated.h"

/** 用户设置存盘回执。现有项目可以保留自己的原生用户设置类。 */
UCLASS()
class UNIVERSALGAMECORE_API UUGCInputUserSettings : public UEnhancedInputUserSettings
{
    GENERATED_BODY()
public:
    TFunction<void(bool)> Pending;
    /** 将引擎回执转交给当前提交请求，避免重复执行回调。
     * @param SlotName 引擎键位存档名。
     * @param UserIndex 本地用户索引。
     * @param bSuccess 写盘是否成功。
     */
    virtual void OnAsyncSaveComplete(const FString& SlotName, int32 UserIndex, bool bSuccess) override;
};

/** 显示文本可以翻译，绑定身份只依赖映射名、槽位和设备。 */
struct UNIVERSALGAMECORE_API FUGCBinding
{
    FName Name, Hardware;
    FText Label;
    FKey Key, Original, Default;
    EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First;
    bool bPad = false;
};

namespace UGC
{
/** 读取当前玩家的可重绑定动作，保留设备、槽位和原键。
 * @param Player 持有 Enhanced Input 配置的本地玩家。
 */
UNIVERSALGAMECORE_API TArray<FUGCBinding> Bindings(ULocalPlayer* Player);
/** 校验设备、保留键和重复键，空文本表示允许绑定。
 * @param Rows 编辑会话的全部候选映射。
 * @param Index 正在编辑的行号。
 * @param Key 新按键。
 */
UNIVERSALGAMECORE_API FText CanAssign(const TArray<FUGCBinding>& Rows, int32 Index, FKey Key);
/** 先校验整批变更，再重建映射和保存。映射失败时撤销已写入的行。
 * @param Player 对应本地玩家。
 * @param Rows 待应用的键位草稿。
 * @param Done 请求完成时接收成功或失败。
 */
UNIVERSALGAMECORE_API void CommitBindings(ULocalPlayer* Player, const TArray<FUGCBinding>& Rows,
                                          TFunction<void(bool)> Done);
} // namespace UGC
