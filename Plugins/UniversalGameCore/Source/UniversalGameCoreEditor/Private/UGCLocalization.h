#pragma once
#include "CoreMinimal.h"

class UStringTable;

namespace UGCLoc
{
enum class EMode { Release, Collect, Auto };
enum class EPolicy { Key, Humanize, Empty };

/** 单表一条候选。重复访问只合并来源，保留用户编辑过的文案。 */
struct FPending
{
    FString Value, Location, ExplicitSource;
    bool Selected = true, Dynamic = false, Conflict = false, Edited = false;
};

/** 静态扫描的常量调用，记录首行以便回查源码。 */
struct FUsage
{
    FString Key, Source;
    int32 Line = 0;
};

/** 取当前编辑器语言对应的工具文案。
 * @param En 英文。
 * @param Zh 简体中文。
 */
FText Label(const TCHAR* En, const TCHAR* Zh);

/** 在源代码中识别直接调用和字面量包装，跳过注释和字符串内部的示例。
 * @param Code 文件完整内容。
 */
TArray<FUsage> Parse(const FString& Code);

/** @param Key 原始标识符。 @param Policy 未指定源文案时的生成策略。 */
FString Suggest(const FString& Key, EPolicy Policy);

/** @param Source 原文。 @param Translation 待检查的译文。 */
bool SameArguments(const FString& Source, const FString& Translation);

/** 按项目和当前表隔离候选、忽略项和访问记录。Editor 模块独占实例。 */
class FAssistant
{
public:
    EMode Mode = EMode::Collect;
    EPolicy Policy = EPolicy::Key;
    bool LogMissing = false;
    FString Roots, Target, Native = TEXT("en"), Path, Status;
    TMap<FString, FPending> Pending;
    TSet<FString> Ignored, Seen, AutoBatch, StaticKeys;
    TArray<FString> Issues;
    bool Scanned = false, Live = false;

    void Start();
    void Stop();
    void Sync();
    void Save();
    void Load();
    void Scan();
    void Audit();
    void Clear();
    void EndPIE(bool Simulating);
    /** @param Key 实际键。 @param Source 默认文案。 @param Found 表中是否已有该项。 */
    void Observe(const FString& Key, const FString& Source, bool Found);
    /** @param Key 游戏线程传入的键。 @param Source 源文案。 @param Found 表内查找结果。 */
    void Lookup(const FString& Key, const FString& Source, bool Found);
    /** @param Key 要收集的键。 @param Source 默认值。 @param Location 来源文件与行号或 PIE。 */
    void Record(const FString& Key, const FString& Source, const FString& Location);
    /** @param File 档案路径。 @param Culture 译文语言。 @param Table 当前字符串表。 */
    void CheckArchive(const FString& File, const FString& Culture, UStringTable* Table);
    /** @param Table 允许修改的资产。 @param Keys 用户或自动模式选择的键。 */
    int32 Add(UStringTable* Table, const TSet<FString>& Keys);
    UStringTable* Table() const;
    FString CacheFile() const;
};
FAssistant& Assistant();
void RegisterUI();
void UnregisterUI();
}
