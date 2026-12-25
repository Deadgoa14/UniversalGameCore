#include "UGCLocalization.h"
#include "Config/UGCDeveloperSettings.h"
#include "Localization/UGCText.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/PackageName.h"

namespace UGCLoc
{
static const TCHAR* Section = TEXT("UniversalGameCore.LocalizationAssistant");

/** 工具文本跟随编辑器语言，避免调用被观察的游戏字符串表。
 * @param En 英文。 @param Zh 简体中文。
 */
FText Label(const TCHAR* En, const TCHAR* Zh)
{
    return FText::FromString(FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh")) ? Zh : En);
}

/** 模块卸载时由 Stop 负责解绑全部回调。 */
FAssistant& Assistant()
{
    static FAssistant Instance;
    return Instance;
}

/** 以最后一段标识符拆分单词，保留 BGM 等连续大写缩写。
 * @param Key 原始键。 @param Policy 默认文案策略。
 */
FString Suggest(const FString& Key, EPolicy Policy)
{
    if (Policy == EPolicy::Key) return Key;
    if (Policy == EPolicy::Empty) return {};
    FString Part = Key, Result;
    int32 Dot;
    if (Key.FindLastChar('.', Dot)) Part = Key.Mid(Dot+1);
    bool Word = true;
    for (int32 I=0; I<Part.Len(); ++I)
    {
        TCHAR C = Part[I];
        if (C == '_' || C == '-' || FChar::IsWhitespace(C)) { Word = true; continue; }
        if (!Word && FChar::IsUpper(C) && (FChar::IsLower(Part[I-1]) || FChar::IsLower(Part[I+1]))) Word = true;
        if (Word && !Result.IsEmpty()) Result.AppendChar(' ');
        Result.AppendChar(Word ? FChar::ToUpper(C) : C);
        Word = false;
    }
    return Result;
}

/** 读取个人偏好，监听 PIE 内实际发生的查询。 */
void FAssistant::Start()
{
    Live = true;
    int32 M = 1, P = 0;
    GConfig->GetInt(Section, TEXT("Mode"), M, GEditorPerProjectIni);
    GConfig->GetInt(Section, TEXT("Policy"), P, GEditorPerProjectIni);
    Mode = EMode(FMath::Clamp(M,0,2));
    Policy = EPolicy(FMath::Clamp(P,0,2));
    GConfig->GetBool(Section, TEXT("Log"), LogMissing, GEditorPerProjectIni);
    GConfig->GetString(Section, TEXT("Roots"), Roots, GEditorPerProjectIni);
    GConfig->GetString(Section, TEXT("Target"), Target, GEditorPerProjectIni);
    GConfig->GetString(Section, TEXT("Native"), Native, GEditorPerProjectIni);
    Sync();
    UGC::OnTextLookup().AddRaw(this, &FAssistant::Lookup);
    FEditorDelegates::ShutdownPIE.AddRaw(this, &FAssistant::EndPIE);
}

void FAssistant::Stop()
{
    UGC::OnTextLookup().RemoveAll(this);
    FEditorDelegates::ShutdownPIE.RemoveAll(this);
    Save();
    Live = false;
}

UStringTable* FAssistant::Table() const
{
    return UUGCDeveloperSettings::Get()->UIStrings.LoadSynchronous();
}

/** 缓存放在项目 Saved 下，路径变更时不会把上一个表的候选写入新表。 */
FString FAssistant::CacheFile() const
{
    return FPaths::ProjectSavedDir()/TEXT("UniversalGameCore/Localization")/
        FString::Printf(TEXT("%08x.json"), FCrc::StrCrc32(*Path));
}

void FAssistant::Sync()
{
    const FString Current = UUGCDeveloperSettings::Get()->UIStrings.ToSoftObjectPath().ToString();
    if (Current == Path) return;
    if (Path.IsEmpty() && !Current.IsEmpty())
    {
        // 首次选择目标时保留尚未绑定表的候选，必须由用户确认写入。
        auto Unbound = MoveTemp(Pending);
        Clear();
        Path = Current;
        Ignored.Reset();
        if (Live) Load();
        for (auto& Pair : Unbound)
            if (!Ignored.Contains(Pair.Key) && !Pending.Contains(Pair.Key)) Pending.Add(Pair.Key,MoveTemp(Pair.Value));
        return;
    }
    if (!Path.IsEmpty()) Save();
    Path = Current;
    Clear();
    Ignored.Reset();
    if (Live) Load();
}

void FAssistant::Clear()
{
    Pending.Reset();
    AutoBatch.Reset();
    StaticKeys.Reset();
    Seen.Reset();
    Issues.Reset();
    Status.Reset();
    Scanned = false;
}

/** 保存个人设置和可继续编辑的候选，不触碰 DefaultGame.ini 或翻译文件。 */
void FAssistant::Save()
{
    if (!Live) return;
    GConfig->SetInt(Section, TEXT("Mode"), int32(Mode), GEditorPerProjectIni);
    GConfig->SetInt(Section, TEXT("Policy"), int32(Policy), GEditorPerProjectIni);
    GConfig->SetBool(Section, TEXT("Log"), LogMissing, GEditorPerProjectIni);
    GConfig->SetString(Section, TEXT("Roots"), *Roots, GEditorPerProjectIni);
    GConfig->SetString(Section, TEXT("Target"), *Target, GEditorPerProjectIni);
    GConfig->SetString(Section, TEXT("Native"), *Native, GEditorPerProjectIni);
    GConfig->Flush(false, GEditorPerProjectIni);
    if (Path.IsEmpty()) return;
    const auto Root = MakeShared<FJsonObject>();
    Root->SetStringField(TEXT("table"),Path);
    auto SaveSet = [&](const TCHAR* Name, const TSet<FString>& Set) {
        TArray<TSharedPtr<FJsonValue>> Values;
        for (const auto& Value : Set) Values.Add(MakeShared<FJsonValueString>(Value));
        Root->SetArrayField(Name,Values);
    };
    SaveSet(TEXT("ignored"),Ignored);
    SaveSet(TEXT("seen"),Seen);
    const auto Items = MakeShared<FJsonObject>();
    for (const auto& Pair : Pending)
    {
        const auto Item = MakeShared<FJsonObject>();
        const auto& Row = Pair.Value;
        Item->SetStringField(TEXT("value"),Row.Value);
        Item->SetStringField(TEXT("where"),Row.Location);
        Item->SetStringField(TEXT("source"),Row.ExplicitSource);
        Item->SetBoolField(TEXT("dynamic"),Row.Dynamic);
        Item->SetBoolField(TEXT("conflict"),Row.Conflict);
        Item->SetBoolField(TEXT("edited"),Row.Edited);
        Item->SetBoolField(TEXT("selected"),Row.Selected);
        Items->SetObjectField(Pair.Key,Item);
    }
    Root->SetObjectField(TEXT("items"),Items);
    FString Json;
    FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(CacheFile()), true);
    if (!FFileHelper::SaveStringToFile(Json,*CacheFile(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        Status = Label(TEXT("Cannot save candidate cache"),TEXT("无法保存候选缓存")).ToString();
}

/** 允许缓存缺失或损坏，不影响游戏表。 */
void FAssistant::Load()
{
    FString Json, Stored;
    TSharedPtr<FJsonObject> Root;
    if (!FFileHelper::LoadFileToString(Json,*CacheFile()) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root) ||
        !Root || !Root->TryGetStringField(TEXT("table"),Stored) || Stored != Path) return;
    TArray<FString> Values;
    if (Root->TryGetStringArrayField(TEXT("ignored"),Values)) Ignored.Append(Values);
    Values.Reset();
    if (Root->TryGetStringArrayField(TEXT("seen"),Values)) Seen.Append(Values);
    const TSharedPtr<FJsonObject>* Items = nullptr;
    if (!Root->TryGetObjectField(TEXT("items"),Items)) return;
    for (const auto& Pair : (*Items)->Values)
    {
        const TSharedPtr<FJsonObject>* Item = nullptr;
        if (!Pair.Value->TryGetObject(Item)) continue;
        auto& Row = Pending.Add(FString(Pair.Key));
        (*Item)->TryGetStringField(TEXT("value"),Row.Value);
        (*Item)->TryGetStringField(TEXT("where"),Row.Location);
        (*Item)->TryGetStringField(TEXT("source"),Row.ExplicitSource);
        (*Item)->TryGetBoolField(TEXT("dynamic"),Row.Dynamic);
        (*Item)->TryGetBoolField(TEXT("conflict"),Row.Conflict);
        (*Item)->TryGetBoolField(TEXT("edited"),Row.Edited);
        (*Item)->TryGetBoolField(TEXT("selected"),Row.Selected);
    }
}

/** 收集一次候选。遇到两个不同的默认值时要求人工处理。
 * @param Key 稳定键。 @param Source 显式默认值，空时使用策略。 @param Location 文件行号或 PIE。
 */
void FAssistant::Record(const FString& Key, const FString& Source, const FString& Location)
{
    if (Key.TrimStartAndEnd().IsEmpty() || Key.Equals(TEXT("None"), ESearchCase::IgnoreCase) ||
        Key.Len() >= NAME_SIZE || Ignored.Contains(Key)) return;
    const bool New = !Pending.Contains(Key);
    auto& Row = Pending.FindOrAdd(Key);
    if (New)
    {
        Row.Value = Suggest(Key,Policy);
        Row.Location = Location;
        if (LogMissing) UE_LOG(LogTemp, Display, TEXT("[UGC] ?%s? (%s)"), *Key, *Location);
    }
    if (Location == TEXT("PIE")) Row.Dynamic = true;
    else if (Row.Location == TEXT("PIE")) Row.Location = Location;
    if (!Source.IsEmpty() && !Row.Edited)
    {
        if (!Row.ExplicitSource.IsEmpty() && Row.ExplicitSource != Source)
        {
            Row.Conflict = true;
            Row.Selected = false;
        }
        else Row.Value = Row.ExplicitSource = Source;
    }
}

/** 只响应游戏线程的 PIE 调用，避免测试与编辑器预览污染候选。
 * @param Key 实际访问键。 @param Source 代码默认值。 @param Found 是否已存在。
 */
void FAssistant::Lookup(const FString& Key, const FString& Source, bool Found)
{
    if (Mode == EMode::Release || !IsInGameThread() || !GEditor || !GEditor->PlayWorld) return;
    Sync();
    Observe(Key,Source,Found);
}

/** 发行模式不记录数据。自动模式只排队，不在查询调用栈中改动表。
 * @param Key 当前键。 @param Source 默认值。 @param Found 查找结果。
 */
void FAssistant::Observe(const FString& Key, const FString& Source, bool Found)
{
    if (Mode == EMode::Release) return;
    Seen.Add(Key);
    if (Found) { Pending.Remove(Key); return; }
    Record(Key,Source,TEXT("PIE"));
    if (Mode == EMode::Auto && Pending.Contains(Key)) AutoBatch.Add(Key);
}

/** 结束模拟后仅提交本次动态命中的键，不触碰仅由扫描找到的候选。
 * @param Simulating 是否为模拟运行。
 */
void FAssistant::EndPIE(bool Simulating)
{
    Sync();
    if (Mode == EMode::Auto && AutoBatch.Num()) Add(Table(),AutoBatch);
    AutoBatch.Reset();
    Save();
}

/** 提交一个可撤销的事务，已有条目和冲突项始终跳过，不主动保存资产。
 * @param Asset 目标字符串表。 @param Keys 本次明确请求的候选集合。
 */
int32 FAssistant::Add(UStringTable* Asset, const TSet<FString>& Keys)
{
    if (!Asset || Path != Asset->GetPathName())
    {
        Status = Label(TEXT("Select the matching string table first."), TEXT("请先选择对应的字符串表。")).ToString();
        return 0;
    }
    FString File;
    if (FPackageName::DoesPackageExist(Asset->GetOutermost()->GetName(),&File) &&
        IFileManager::Get().IsReadOnly(*File))
    {
        Status = Label(TEXT("Read-only asset. Check it out first."), TEXT("资产只读，请先签出。")).ToString();
        return 0;
    }
    auto Data = Asset->GetMutableStringTable();
    TArray<FString> Batch;
    for (const FString& Key : Keys)
    {
        const auto* Row = Pending.Find(Key);
        if (Data->FindEntry(FTextKey(Key))) { Pending.Remove(Key); continue; }
        if (!Row || !Row->Selected || Row->Conflict || Ignored.Contains(Key) ||
            Row->Value.TrimStartAndEnd().IsEmpty()) continue;
        Batch.Add(Key);
    }
    if (Batch.Num())
    {
        const FScopedTransaction Transaction(Label(TEXT("Add string table keys"),TEXT("添加字符串表键")));
        Asset->SetFlags(RF_Transactional);
        Asset->Modify();
        for (const auto& Key : Batch)
        {
            Data->SetSourceString(FTextKey(Key),Pending[Key].Value,FString());
            Pending.Remove(Key);
        }
        Asset->PostEditChange();
        Asset->MarkPackageDirty();
        Issues.Reset();
    }
    Status = FText::Format(Label(TEXT("Added {0}. Save the asset to persist changes."),TEXT("已添加 {0} 项。请保存资产以保留修改。")),Batch.Num()).ToString();
    return Batch.Num();
}
}
