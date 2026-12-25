#include "UGCLocalization.h"
#include "Config/UGCDeveloperSettings.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Serialization/JsonInternationalizationArchiveSerializer.h"

namespace UGCLoc
{
/** 使用 UE 格式解析器，允许译文调换参数顺序。
 * @param Source 原文。 @param Translation 本地化译文。
 */
bool SameArguments(const FString& Source, const FString& Translation)
{
    const auto A = FTextFormat::FromString(Source);
    const auto B = FTextFormat::FromString(Translation);
    if (!A.IsValid() || !B.IsValid()) return false;
    TArray<FString> Left, Right;
    A.GetFormatArgumentNames(Left);
    B.GetFormatArgumentNames(Right);
    Left.Sort();
    Right.Sort();
    return Left == Right;
}

/** 根据表命名空间和键查询 Dashboard 生成的翻译档案，不切换编辑器语言。
 * @param File 归档路径。 @param Culture 本地化文化。 @param Asset 当前字符串表。
 */
void FAssistant::CheckArchive(const FString& File, const FString& Culture, UStringTable* Asset)
{
    const auto Archive = MakeShared<FInternationalizationArchive>();
    if (!FPaths::FileExists(File) ||
        !FJsonInternationalizationArchiveSerializer::DeserializeArchiveFromFile(File,Archive,nullptr,nullptr))
    {
        Issues.Add(Culture + Label(TEXT("  Missing or invalid archive  "),TEXT("  缺失或无法读取翻译档案  ")).ToString() + File);
        return;
    }
    const auto TableData = Asset->GetStringTable();
    const FLocKey Namespace(TableData->GetNamespace());
    TableData->EnumerateSourceStrings([&](const FString& Key, const FString& Source, const FString&)
    {
        const auto Entry = Archive->FindEntryByKey(Namespace,FLocKey(Key),nullptr);
        const FString Prefix = Culture + TEXT("  ") + Key + TEXT("  ");
        if (!Entry || Entry->Translation.Text.TrimStartAndEnd().IsEmpty())
            Issues.Add(Prefix + Label(TEXT("Untranslated"),TEXT("未翻译")).ToString());
        else
        {
            if (Entry->Source.Text != Source)
                Issues.Add(Prefix + Label(TEXT("Source changed"),TEXT("原文已变更")).ToString());
            if (!SameArguments(Source,Entry->Translation.Text))
                Issues.Add(Prefix + Label(TEXT("Format mismatch"),TEXT("格式参数不匹配")).ToString()
                    + TEXT("   ") + Source + TEXT(" → ") + Entry->Translation.Text);
        }
        return true;
    });
}

/** 检查所有非原生语言；只有成功扫描后才能报告可能未使用的条目。 */
void FAssistant::Audit()
{
    Sync();
    Issues.Reset();
    auto* Asset = Table();
    if (!Asset)
    {
        Status = Label(TEXT("Select a string table first"), TEXT("请先指定字符串表")).ToString();
        return;
    }
    const auto TableData = Asset->GetStringTable();
    TableData->EnumerateSourceStrings([&](const FString& Key, const FString& Source, const FString&)
    {
        if (Source.TrimStartAndEnd().IsEmpty())
            Issues.Add(Key + Label(TEXT("  Empty source"),TEXT("  源文案为空")).ToString());
        if (Scanned && !StaticKeys.Contains(Key) && !Seen.Contains(Key))
            Issues.Add(Key + Label(TEXT("  Possibly unused"),TEXT("  可能未使用")).ToString());
        return true;
    });
    const FString Name = Target.IsEmpty() ? TableData->GetNamespace() : Target;
    for (const FString& Code : UUGCDeveloperSettings::Get()->CultureCodes())
        if (Code != Native)
            CheckArchive(FPaths::ProjectContentDir()/TEXT("Localization")/Name/Code/(Name+TEXT(".archive")),Code,Asset);
    if (!Scanned) Issues.Add(Label(TEXT("No complete source scan. Unused-key check skipped."),
        TEXT("未完成源码扫描，已跳过未使用键检查。")).ToString());
    Issues.Sort();
    Status = FText::Format(Label(TEXT("{0} findings. Unused keys are suggestions only."),TEXT("共 {0} 条检查结果。未使用键仅供参考。")),Issues.Num()).ToString();
}
}
