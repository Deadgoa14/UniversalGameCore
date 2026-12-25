#include "UAchievements.h"
#include "UAOnline.h"
#include "Kismet/GameplayStatics.h"
#include "Internationalization/Culture.h"
#include "Misc/SecureHash.h"

/** @param Collection 游戏实例的子系统集合。目录只在启动时载入一次。 */
void UUAchievements::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const auto* Settings = GetDefault<UUASettings>();
    Definitions = Settings->Catalog.LoadSynchronous();
    if (!Definitions || Definitions->GetRowStruct() != FUAchievementRow::StaticStruct())
    {
        Definitions = nullptr;
        return;
    }
    const bool Local = Settings->PlatformService.IsNone() || FParse::Param(FCommandLine::Get(), TEXT("UGCAutomation"));
    SetProvider(Local ? nullptr : MakeUAOnline(GetGameInstance(), Settings->PlatformService));
    Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickSync), 1.f);
}

/** 使仍在平台队列里的回调失效。 */
void UUAchievements::Deinitialize()
{
    ++Generation;
    FTSTicker::GetCoreTicker().RemoveTicker(Timer);
    Backend.Reset();
    Profile = nullptr;
    Super::Deinitialize();
}

/** 切换提供方时不把本地匿名用户的成就自动发到真实账户。
 * @param Provider 新的登录及同步实现。
 */
void UUAchievements::SetProvider(TSharedPtr<IUAProvider> Provider)
{
    Backend = MoveTemp(Provider);
    Open(Backend ? Backend->Account() : TEXT("Local:Default"));
    if (Backend && Profile)
        Sync();
}

/** 显式切换离线用户，平台登录时拒绝切换。
 * @param User 持久稳定的离线用户标识。
 */
bool UUAchievements::SelectLocalUser(const FString& User)
{
    return !Backend && !User.IsEmpty() && User.Len() <= 64 && Open(TEXT("Local:") + User);
}

/** 读取独立账户文件。遇到损坏、跨账户或未知版本时不覆盖原文件。
 * @param Account 平台与用户拼接后的唯一标识。
 */
bool UUAchievements::Open(const FString& Account)
{
    ++Generation;
    bInFlight = bWaiting = false;
    Profile = nullptr;
    Failures = 0;
    if (Account.IsEmpty())
        return false;
    const FTCHARToUTF8 Utf8(*Account);
    Slot = TEXT("UA_") + FMD5::HashBytes(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        auto* Loaded = Cast<UUAProfile>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
        if (!Loaded || Loaded->Owner != Account || Loaded->Version != 1)
            return false;
        Profile = Loaded;
    }
    else
    {
        Profile = NewObject<UUAProfile>(this);
        Profile->Owner = Account;
    }
    return true;
}

/** 先写再交换可见记录，失败时保持上一个快照。
 * @param Candidate 当前账户的待提交副本。
 */
bool UUAchievements::Save(UUAProfile* Candidate)
{
    if (!Profile || Candidate->Owner != Profile->Owner || !UGameplayStatics::SaveGameToSlot(Candidate, Slot, 0))
        return false;
    Profile = Candidate;
    return true;
}

/** 按行定义处理事件。
 * @param Id 目标成就行名。
 * @param Amount 本次增量或绝对最高值。
 * @param EventId 累计事件去重使用的 GUID。
 */
bool UUAchievements::RecordProgress(FName Id, int32 Amount, FGuid EventId)
{
    return Update(Id, Amount, EventId, false);
}

/** 直接完成指定成就，重复调用不重复发奖。
 * @param Id 成就定义表的行名。
 */
bool UUAchievements::Unlock(FName Id)
{
    return Update(Id, 1, FGuid(), true);
}

/** 进度单调递增，解锁不可逆。累计成就用事件 ID 去重。
 * @param Id 行名。
 * @param Amount 本次业务值。
 * @param EventId 由调用方持久化的幂等标识。
 * @param bForce 直接达到阈值。
 */
bool UUAchievements::Update(FName Id, int32 Amount, FGuid EventId, bool bForce)
{
    if (!Definitions || Amount <= 0)
        return false;
    if (Backend)
    {
        const FString User = Backend->Account();
        if (!User.IsEmpty() && (!Profile || User != Profile->Owner) && !Open(User))
            return false;
    }
    if (!Profile)
        return false;
    const auto* Row = Definitions->FindRow<FUAchievementRow>(Id, TEXT("UA"), false);
    if (!Row || Row->Target <= 0)
        return false;
    // 高频统计无需为未刷新最高值或已完成的记录复制整份账户。
    if (const auto* Existing = Profile->Records.Find(Id))
        if (Existing->bUnlocked || (!bForce && Row->Mode == EUACountMode::Highest && Amount <= Existing->Value))
            return false;
    auto* Copy = DuplicateObject(Profile.Get(), this);
    auto& Record = Copy->Records.FindOrAdd(Id);
    if (Record.bUnlocked)
        return false;
    if (bForce || Row->Mode == EUACountMode::Unlock)
        Record.Value = Row->Target;
    else if (Row->Mode == EUACountMode::Highest)
    {
        if (Amount <= Record.Value)
            return false;
        Record.Value = FMath::Min(Amount, Row->Target);
    }
    else
    {
        if (!EventId.IsValid() || Record.Events.Contains(EventId))
            return false;
        Record.Events.Add(EventId);
        Record.Value = int32(FMath::Min<int64>(int64(Record.Value) + Amount, Row->Target));
    }
    const bool Unlocked = Record.Value >= Row->Target;
    Record.bUnlocked = Unlocked;
    Record.bPending = Unlocked && Backend.IsValid() && !Row->PlatformId.IsEmpty();
    if (Unlocked)
        Record.Events.Reset();
    if (!Save(Copy))
        return false;
    OnChanged.Broadcast(Id);
    if (Unlocked)
        OnUnlocked.Broadcast(Id);
    if (Unlocked && Backend)
        Sync();
    return true;
}

TArray<FUAStatus> UUAchievements::List() const
{
    TArray<FUAStatus> Out;
    if (!Profile || !Definitions)
        return Out;
    if (Backend)
    {
        const auto Owner = Backend->Account();
        if (!Owner.IsEmpty() && Owner != Profile->Owner)
            return Out;
    }
    const bool Zh = FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh"));
    auto Names = Definitions->GetRowNames();
    Names.Sort(FNameLexicalLess());
    for (auto Id : Names)
    {
        auto* Row = Definitions->FindRow<FUAchievementRow>(Id, TEXT("UA"), false);
        if (!Row || Row->Target <= 0)
            continue;
        const auto* R = Profile->Records.Find(Id);
        auto& Status = Out.AddDefaulted_GetRef();
        Status.Id = Id;
        Status.Target = Row->Target;
        Status.bUnlocked = R && R->bUnlocked;
        Status.Value = Status.bUnlocked ? Row->Target : (R ? R->Value : 0);
        Status.bPending = R && R->bPending;
        Status.Title = FText::FromString(Row->bHidden && !Status.bUnlocked
                                             ? TEXT("???")
                                             : (Zh && !Row->Chinese.IsEmpty() ? Row->Chinese : Row->English));
    }
    return Out;
}

/** @param Token 发起请求时的代次。切换用户或超时后丢弃旧结果。 */
bool UUAchievements::Matches(uint64 Token) const
{
    return Profile && Backend && bInFlight && Generation == Token && Backend->Account() == Profile->Owner;
}

/** @param bOK 失败时指数退避，成功后仅在仍存在待提交记录时重试。 */
void UUAchievements::Complete(bool bOK)
{
    bInFlight = false;
    bWaiting = !bOK;
    Failures = bOK ? 0 : FMath::Min(Failures + 1, 8);
    if (Profile)
        for (const auto& Pair : Profile->Records)
            bWaiting |= Pair.Value.bPending;
    Next = FPlatformTime::Seconds() + double(1 << Failures);
}

/** @param Delta 轮询间隔。使用真实时间，暂停游戏时仍可完成平台同步。 */
bool UUAchievements::TickSync(float Delta)
{
    if (!Backend)
        return true;
    const auto User = Backend->Account();
    if (!User.IsEmpty() && (!Profile || User != Profile->Owner))
    {
        if (Open(User))
            Sync();
        return true;
    }
    if (FPlatformTime::Seconds() >= Next)
    {
        if (bInFlight)
        {
            ++Generation;
            Complete(false);
        }
        else if (bWaiting && !User.IsEmpty())
            Sync();
    }
    return true;
}

/** 查询远端解锁集合并取并集。提交中途新增的成就留给下一次同步。 */
void UUAchievements::Sync()
{
    if (!Backend || !Definitions || bInFlight || !Profile)
        return;
    if (Backend->Account() != Profile->Owner)
    {
        Complete(false);
        return;
    }
    bInFlight = true;
    Next = FPlatformTime::Seconds() + 30;
    const uint64 Token = ++Generation;
    Backend->Query([Weak = TWeakObjectPtr(this), Token](bool Success, TSet<FString> Remote) {
        auto* Self = Weak.Get();
        if (!Self || !Self->Matches(Token))
            return;
        if (!Success)
        {
            Self->Complete(false);
            return;
        }
        auto* Copy = DuplicateObject(Self->Profile.Get(), Self);
        TMap<FName, FString> Pending;
        TSet<FString> Send;
        TArray<FName> Changed;
        for (const auto Id : Self->Definitions->GetRowNames())
        {
            auto* Row = Self->Definitions->FindRow<FUAchievementRow>(Id, TEXT("UA"), false);
            if (!Row || Row->PlatformId.IsEmpty() || Row->Target <= 0)
                continue;
            auto& R = Copy->Records.FindOrAdd(Id);
            if (Remote.Contains(Row->PlatformId))
            {
                if (!R.bUnlocked || R.bPending)
                    Changed.Add(Id);
                R.Value = Row->Target;
                R.bUnlocked = true;
                R.bPending = false;
                R.Events.Reset();
            }
            else if (R.bUnlocked)
            {
                R.bPending = true;
                Pending.Add(Id, Row->PlatformId);
                Send.Add(Row->PlatformId);
            }
        }
        if ((!Changed.IsEmpty() || !Send.IsEmpty()) && !Self->Save(Copy))
        {
            Self->Complete(false);
            return;
        }
        for (auto Id : Changed)
            Self->OnChanged.Broadcast(Id);
        if (!Self->Matches(Token))
            return;
        if (Send.IsEmpty())
        {
            Self->Complete(true);
            return;
        }
        Self->Backend->Publish(Send, [Weak, Token, Pending](bool OK) {
            auto* Active = Weak.Get();
            if (!Active || !Active->Matches(Token))
                return;
            if (!OK)
            {
                Active->Complete(false);
                return;
            }
            auto* Updated = DuplicateObject(Active->Profile.Get(), Active);
            for (auto& Pair : Pending)
                Updated->Records.FindOrAdd(Pair.Key).bPending = false;
            const bool Saved = Active->Save(Updated);
            Active->Complete(Saved);
            if (Saved)
                for (auto& Pair : Pending)
                    Active->OnChanged.Broadcast(Pair.Key);
        });
    });
}
