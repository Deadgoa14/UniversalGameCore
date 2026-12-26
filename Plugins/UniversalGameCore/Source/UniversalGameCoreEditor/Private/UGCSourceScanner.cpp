#include "UGCLocalization.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ScopedSlowTask.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"

namespace UGCLoc
{
/** 只解析独立的常量表达式。保留引号区分字面量和变量。 */
struct FToken
{
    FString Value;
    int32 Line;
};

/** 按 C++ 注释、引号及原始字符串边界分词，避免注释内产生伪调用。
 * @param Code UTF 文本，行号从 1 开始。
 */
static TArray<FToken> Lex(const FString& Code)
{
    TArray<FToken> Tokens;
    int32 Line = 1;
    for (int32 I = 0; I < Code.Len();)
    {
        const int32 Start = I, At = Line;
        const TCHAR C = Code[I++];
        if (C == '\n') ++Line;
        if (FChar::IsWhitespace(C)) continue;
        if (C == '/' && Code[I] == '/')
        {
            while (I < Code.Len() && Code[I] != '\n') ++I;
            continue;
        }
        if (C == '/' && Code[I] == '*')
        {
            ++I;
            while (I < Code.Len())
            {
                if (Code[I] == '*' && Code[I+1] == '/') { I += 2; break; }
                if (Code[I++] == '\n') ++Line;
            }
            continue;
        }
        if (C == 'R' && Code[I] == '"')
        {
            const int32 Open = Code.Find(TEXT("("), ESearchCase::CaseSensitive, ESearchDir::FromStart, I+1);
            if (Open >= 0 && Open - I <= 17)
            {
                const FString End = TEXT(")") + Code.Mid(I+1, Open-I-1) + TEXT("\"");
                const int32 Close = Code.Find(*End, ESearchCase::CaseSensitive, ESearchDir::FromStart, Open+1);
                const int32 Stop = Close < 0 ? Code.Len() : Close + End.Len();
                while (I < Stop) if (Code[I++] == '\n') ++Line;
                continue;
            }
        }
        if (C == '"' || C == '\'')
        {
            while (I < Code.Len())
            {
                const TCHAR Ch = Code[I++];
                if (Ch == '\n') ++Line;
                if (Ch == C) break;
                if (Ch == '\\' && I < Code.Len()) ++I;
            }
        }
        else if (FChar::IsAlnum(C) || C == '_')
            while (I < Code.Len() && (FChar::IsAlnum(Code[I]) || Code[I] == '_')) ++I;
        Tokens.Add({Code.Mid(Start, I-Start), At});
    }
    return Tokens;
}

/** 仅接受完整的字符串常量，动态表达式交给 PIE 收集。
 * @param Code 源文件全文。
 */
TArray<FUsage> Parse(const FString& Code)
{
    TArray<FUsage> Result;
    if (!Code.Contains(TEXT("UGC"), ESearchCase::CaseSensitive)) return Result;
    const auto Tokens = Lex(Code);
    auto At = [&](int32 I) -> FString { return Tokens.IsValidIndex(I) ? Tokens[I].Value : FString(); };
    auto Literal = [&](int32& I, FString& Out)
    {
        int32 Depth = 0;
        while ((At(I) == TEXT("TEXT") || At(I) == TEXT("FName")) && At(I+1) == TEXT("("))
        {
            I += 2;
            ++Depth;
        }
        FString Token = At(I++);
        if (Token.Len() < 2 || !Token.StartsWith(TEXT("\"")) || !Token.EndsWith(TEXT("\""))) return false;
        Out = Token.Mid(1, Token.Len()-2).ReplaceEscapedCharWithChar();
        while (Depth-- > 0) if (At(I++) != TEXT(")")) return false;
        return true;
    };
    bool Using = false;
    for (int32 I = 0; I < Tokens.Num(); ++I)
    {
        if (At(I) == TEXT("using") && At(I+1) == TEXT("UGC") && At(I+2) == TEXT(":")
            && At(I+3) == TEXT(":") && At(I+4) == TEXT("Text")) Using = true;
        if (At(I) != TEXT("UGC_TEXT") && !(At(I) == TEXT("Text") &&
            ((At(I-3) == TEXT("UGC") && At(I-2) == TEXT(":") && At(I-1) == TEXT(":"))
            || (Using && At(I-1) != TEXT(".") && At(I-1) != TEXT(">") && At(I-1) != TEXT(":"))))) continue;
        if (At(I+1) != TEXT("(")) continue;
        int32 J = I+2;
        FUsage Hit;
        Hit.Line = Tokens[I].Line;
        if (!Literal(J, Hit.Key)) continue;
        if (At(J) == TEXT(",")) { ++J; if (!Literal(J, Hit.Source)) continue; }
        if (At(J) == TEXT(")")) Result.Add(MoveTemp(Hit));
    }
    return Result;
}

/** 默认扫描项目代码及项目插件的 Source。自定义目录以分号分隔，支持项目相对路径。 */
void FAssistant::Scan()
{
    Sync();
    TSet<FString> Dirs, Files;
    if (Roots.TrimStartAndEnd().IsEmpty())
    {
        Dirs.Add(FPaths::ProjectDir()/TEXT("Source"));
        Dirs.Add(FPaths::ProjectPluginsDir());
        for (const auto& Plugin : IPluginManager::Get().GetEnabledPlugins())
            if (Plugin->GetLoadedFrom() == EPluginLoadedFrom::Project)
                Dirs.Add(Plugin->GetBaseDir() / TEXT("Source"));
    }
    else
    {
        TArray<FString> Parts;
        Roots.ParseIntoArray(Parts, TEXT(";"), true);
        for (FString Dir : Parts)
        {
            Dir.TrimStartAndEndInline();
            if (!Dir.IsEmpty()) Dirs.Add(FPaths::IsRelative(Dir) ? FPaths::ProjectDir()/Dir : Dir);
        }
    }
    TSet<FString> Visited;
    TFunction<void(const FString&)> Walk = [&](const FString& Dir)
    {
        FString Full = FPaths::ConvertRelativePathToFull(Dir);
        FPaths::NormalizeDirectoryName(Full);
        if (Visited.Contains(Full)) return;
        Visited.Add(Full);
        IFileManager::Get().IterateDirectory(*Full, [&](const TCHAR* File, bool Folder)
        {
            const FString Name = FPaths::GetCleanFilename(File);
            if (Folder)
            {
                if (Name != TEXT("Intermediate") && Name != TEXT("Saved") && Name != TEXT("Binaries")
                    && Name != TEXT("ThirdParty") && Name != TEXT("Tests") && !Name.EndsWith(TEXT("Editor"))
                    && !Name.StartsWith(TEXT(".")) && Name != TEXT("Content")) Walk(File);
            }
            else if (Name.EndsWith(TEXT(".h")) || Name.EndsWith(TEXT(".cpp"))) Files.Add(File);
            return true;
        });
    };
    for (const FString& Dir : Dirs) Walk(Dir);
    TArray<FString> Sorted = Files.Array();
    Sorted.Sort();
    FScopedSlowTask Task(Sorted.Num(), Label(TEXT("Scanning C++"), TEXT("扫描 C++ 源码")));
    Task.MakeDialogDelayed(0.5f, true);
    TArray<TPair<FString,FUsage>> Hits;
    int32 Failed = 0;
    for (const FString& File : Sorted)
    {
        if (Task.ShouldCancel()) return;
        Task.EnterProgressFrame();
        FString Code;
        if (!FFileHelper::LoadFileToString(Code, *File)) { ++Failed; continue; }
        for (const auto& Hit : Parse(Code))
            Hits.Emplace(File + TEXT(":") + FString::FromInt(Hit.Line), Hit);
    }
    StaticKeys.Reset();
    Scanned = Sorted.Num() > 0 && Failed == 0;
    if (Scanned)
        for (auto It = Pending.CreateIterator(); It; ++It)
            if (!It.Value().Dynamic && !It.Value().Edited && !It.Value().Location.StartsWith(TEXT("Asset "))) It.RemoveCurrent();
    auto* Asset = Table();
    if (Asset)
        for (auto It=Pending.CreateIterator(); It; ++It)
            if (Asset->GetStringTable()->FindEntry(FTextKey(It.Key()))) It.RemoveCurrent();
    for (const auto& Pair : Hits)
    {
        const FUsage& Hit = Pair.Value;
        StaticKeys.Add(Hit.Key);
        if (!Asset || !Asset->GetStringTable()->FindEntry(FTextKey(Hit.Key)))
            Record(Hit.Key, Hit.Source, Pair.Key);
    }
    Status = FText::Format(Label(TEXT("{0} files, {1} keys, {2} read errors"), TEXT("{0} 个文件，{1} 个键，{2} 个读取错误")),
                             Sorted.Num(), StaticKeys.Num(), Failed).ToString();
    Issues.Reset();
    Save();
}
}
