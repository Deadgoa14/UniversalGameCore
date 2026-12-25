#pragma once

#include "CoreMinimal.h"
#include "UGCObservable.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FUGCNativeChange, UObject*, FName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FUGCModelChange, UObject*, Source, FName, Field);

/** 页面与外部绑定适配器共用的通知接口。订阅方按字段过滤，无需轮询。 */
class UNIVERSALGAMEUI_API IUGCChangeSource
{
public:
    virtual ~IUGCChangeSource() = default;
    virtual FUGCNativeChange& Changes() = 0;
};

/** 原生 UMG 数据源。蓝图绑定 OnChanged，C++ 使用 Changes() 和弱绑定。 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class UNIVERSALGAMEUI_API UUGCObservable : public UObject, public IUGCChangeSource
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable, Category = "UGC|Binding")
    FUGCModelChange OnChanged;

    virtual FUGCNativeChange& Changes() override { return NativeChanged; }

protected:
    /** 通知原生和蓝图订阅者。批量修改数组后仅发送一次。
     * @param Field 变更字段的反射名称。
     */
    void Notify(FName Field)
    {
        NativeChanged.Broadcast(this, Field);
        if (OnChanged.IsBound())
            OnChanged.Broadcast(this, Field);
    }

    /** 保留 FText 的本地化历史。仅在值发生变化时通知。 */
    template <typename T>
    /** 比较新旧值，只有实际变化才触发通知。
     * @param Current 待更新的属性引用。
     * @param Next 新值。
     * @param Field 用于过滤通知的属性名。
     */
    bool SetField(T& Current, const T& Next, FName Field)
    {
        if (SameValue(Current, Next))
            return false;
        Current = Next;
        Notify(Field);
        return true;
    }

private:
    static bool SameValue(const FText& A, const FText& B) { return A.IdenticalTo(B); }
    template <typename T> static bool SameValue(const T& A, const T& B) { return A == B; }
    FUGCNativeChange NativeChanged;
};

#define UGC_SET_FIELD(Member, Value) SetField(Member, (Value), GET_MEMBER_NAME_CHECKED(ThisClass, Member))
