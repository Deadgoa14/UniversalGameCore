#include "Localization/UGCText.h"
#include "Config/UGCDeveloperSettings.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"

#if WITH_EDITOR
/** 返回跨模块共享的查找通知，订阅者在编辑器模块卸载时解绑。 */
UGC::FOnTextLookup& UGC::OnTextLookup()
{
    static FOnTextLookup Event;
    return Event;
}
#endif

/** 保留 FText 的字符串表历史以支持实时语言切换。
 * @param Key 要查询的条目。
 * @param Source 仅提供给编辑器的缺失键收集器。
 */
#if WITH_EDITOR
FText UGC::Text(FName Key, const TCHAR* Source)
#else
FText UGC::Text(FName Key)
#endif
{
    const FString Name = Key.ToString();
    auto* Table = UUGCDeveloperSettings::Get()->UIStrings.LoadSynchronous();
    const bool Found = Table && Table->GetStringTable()->FindEntry(FTextKey(Name)).IsValid();
#if WITH_EDITOR
    if (!Key.IsNone() && OnTextLookup().IsBound())
        OnTextLookup().Broadcast(Name, Source ? FString(Source) : FString(), Found);
#endif
    if (Found)
        return FText::FromStringTable(Table->GetStringTableId(), Name);
    return FText::AsCultureInvariant(FString::Printf(TEXT("?%s?"), *Name));
}
