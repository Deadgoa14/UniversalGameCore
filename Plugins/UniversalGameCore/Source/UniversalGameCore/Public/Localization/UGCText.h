#pragma once
#include "CoreMinimal.h"

namespace UGC
{
#if WITH_EDITOR
/** 仅编辑器可以订阅查找结果。运行时模块无需引用任何编辑器类型。 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnTextLookup, const FString&, const FString&, bool);
UNIVERSALGAMECORE_API FOnTextLookup& OnTextLookup();
#endif

/** 查询项目的字符串表。未配置或找不到键时返回 ?Key?。
 * @param Key 稳定键名，需与表内大小写一致。
 * @param Source 编辑器创建新键时建议的源文案，已有条目始终优先。
 */
#if WITH_EDITOR
UNIVERSALGAMECORE_API FText Text(FName Key, const TCHAR* Source = nullptr);
#else
UNIVERSALGAMECORE_API FText Text(FName Key);
inline FText Text(FName Key, const TCHAR*) { return Text(Key); }
#endif

/** 允许直接使用窄字符串字面量。
 * @param Key 字符串表键。
 * @param Source UTF-8 编码的源文案。
 */
inline FText Text(FName Key, const ANSICHAR* Source)
{
#if WITH_EDITOR
    return Text(Key, Source ? UTF8_TO_TCHAR(Source) : TEXT(""));
#else
    return Text(Key);
#endif
}
}

// 使用此宏时，非编辑器构建会在预处理阶段移除源文案。
#if WITH_EDITOR
#define UGC_TEXT(Key, Source) UGC::Text(Key, Source)
#else
#define UGC_TEXT(Key, Source) UGC::Text(Key)
#endif
