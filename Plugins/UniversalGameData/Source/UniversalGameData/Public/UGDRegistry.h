#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UGDRegistry.generated.h"

/** 可热更新的数值行。上下界由随包发布的基础表定义，补丁不能修改边界。 */
USTRUCT(BlueprintType)
struct UNIVERSALGAMEDATA_API FUGDBalanceRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
    float Value = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
    float Minimum = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
    float Maximum = 100;
};

/** 使用稳定 ID 注册表。Balance 为默认数值表，其他表可使用项目自定义行结构。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Universal Game Data"))
class UNIVERSALGAMEDATA_API UUGDSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category = "UGD Tables")
    TMap<FName, TSoftObjectPtr<UDataTable>> Tables;
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FUGDReady, FName, TableId, bool, bReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUGDBalanceChanged);

/** 在 GameInstance 内缓存只读定义。蓝图使用 Get Table + Get Data Table Row，C++ 用 Read 复制行。 */
UCLASS()
class UNIVERSALGAMEDATA_API UUGDRegistry : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable, Category = "Game Data")
    FUGDReady OnReady;
    UPROPERTY(BlueprintAssignable, Category = "Game Data")
    FUGDBalanceChanged OnBalanceChanged;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    /** 异步预取并合并相同请求，已缓存时立即通知。
     * @param TableId 项目设置中的表 ID。
     * @return 是否命中缓存或受理了加载请求。未注册的表直接返回 false。
     */
    UFUNCTION(BlueprintCallable, Category = "Game Data")
    bool Preload(FName TableId);
    /** 不触发同步 I/O。
     * @param TableId 已注册并加载的表 ID。
     * @return 由本子系统持有的表，未就绪时为空。
     */
    UFUNCTION(BlueprintPure, Category = "Game Data")
    UDataTable* GetTable(FName TableId) const;
    /** 读取强类型行。找不到行或结构不匹配时保留原输出。
     * @param TableId 缓存表的 ID。
     * @param RowId 稳定行名，不能用本地化文案代替。
     * @param Out 接收值副本，不依赖原表的存活时间。
     */
    template <class T> bool Read(FName TableId, FName RowId, T& Out) const
    {
        auto* Table = GetTable(TableId);
        if (!Table || Table->GetRowStruct() != T::StaticStruct())
            return false;
        if (const T* Row = Table->FindRow<T>(RowId, TEXT("UGD"), false))
        {
            Out = *Row;
            return true;
        }
        return false;
    }

    /** 查询生效值，优先使用整批校验通过的更新。
     * @param RowId Balance 表的行名。
     * @param Fallback 未加载、缺行或基础定义不合法时的默认值。
     */
    UFUNCTION(BlueprintPure, Category = "Game Data")
    float GetNumber(FName RowId, float Fallback = 0) const;
    /** 检查整组覆盖值。@param Values 只允许 Balance 已存在且在界内的数值。 */
    bool ValidateOverrides(const TMap<FName, float>& Values) const;
    /** 原子替换内存覆盖层，不改动 uasset。@param Values 完整覆盖集，空集合表示恢复基础表。 */
    bool ReplaceOverrides(const TMap<FName, float>& Values);
    /** 校验基础表并返回首个错误行。
     * @param Table 待检查的数值表。
     * @param InvalidRow 非法行名，表类型不匹配时为空。
     */
    static bool ValidateTable(const UDataTable* Table, FName& InvalidRow);

private:
    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<UDataTable>> Cache;
    TMap<FName, TSharedPtr<struct FStreamableHandle>> Pending;
    TMap<FName, float> Overrides;
};
