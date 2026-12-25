#include "StarterGame.h"
#include "Routing/UGCUISubsystem.h"
#include "ViewModels/UGCMenuViewModel.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "NativeGameplayTags.h"
#include "Internationalization/Culture.h"
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
#include "UAchievements.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_StarterAchievements, "UI.Page.Achievements");
#endif
#if STARTER_WITH_UNIVERSALHOTUPDATE
#include "UHUpdates.h"
#include "UGDRegistry.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_StarterUpdates, "UI.Page.Updates");
#endif

namespace
{
/** 宿主附加页面的双语文案，跟随当前玩家的文化设置。
 * @param English 英文原文。
 * @param Chinese 简体中文。
 */
FText Caption(const TCHAR* English, const TCHAR* Chinese)
{
    return FText::FromString(
        FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh")) ? Chinese : English);
}
#if STARTER_WITH_UNIVERSALHOTUPDATE
/** @param State 下载、校验或激活阶段的结果码。 */
FText UpdateMessage(EUHResult State)
{
    switch (State)
    {
    case EUHResult::Idle:
        return Caption(TEXT("Only balance data changes. Saves are preserved."), TEXT("仅修改数值，不覆盖存档。"));
    case EUHResult::Downloading:
        return Caption(TEXT("Downloading…"), TEXT("正在下载…"));
    case EUHResult::Ready:
        return Caption(TEXT("Verified. Apply to use the new values."), TEXT("签名和数值已验证，选择应用后生效。"));
    case EUHResult::Applied:
        return Caption(TEXT("Update applied"), TEXT("更新已生效"));
    case EUHResult::RolledBack:
        return Caption(TEXT("Restored previous values"), TEXT("已回退到上一版数值"));
    case EUHResult::NotNewer:
        return Caption(TEXT("No newer version"), TEXT("没有更高版本"));
    case EUHResult::NoEndpoint:
        return Caption(TEXT("Set a HTTPS endpoint first"), TEXT("请先配置 HTTPS 地址"));
    case EUHResult::InvalidSignature:
        return Caption(TEXT("Invalid signature"), TEXT("签名校验失败"));
    case EUHResult::InvalidValues:
        return Caption(TEXT("Invalid balance values"), TEXT("未知数值项或数值越界"));
    case EUHResult::TransferFailed:
        return Caption(TEXT("Transfer failed"), TEXT("下载失败"));
    case EUHResult::StorageError:
        return Caption(TEXT("Storage error"), TEXT("本地缓存读写失败"));
    default:
        return Caption(TEXT("Update unavailable or incompatible"), TEXT("暂时无法应用或版本不兼容"));
    }
}
#endif
} // namespace

/** 示例层负责组装可选功能。菜单核心不依赖成就、数据或更新模块。 */
void AStarterController::RegisterFeatures()
{
    auto* UI = GetLocalPlayer()->GetSubsystem<UUGCUISubsystem>();
    auto* Menu = UI->GetMenu();
    if (!Menu)
        return;
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    auto* Ach = GetGameInstance()->GetSubsystem<UUAchievements>();
    Ach->OnUnlocked.AddUniqueDynamic(this, &ThisClass::ShowUnlock);
    Menu->Saves->OnNewGame.AddWeakLambda(this, [Ach] {
        Ach->Unlock("FirstRun");
        Ach->RecordProgress("Veteran", 1, FGuid::NewGuid());
    });
    auto& Awards = Menu->Sections.AddDefaulted_GetRef();
    Awards.Route = TAG_StarterAchievements;
    Awards.bShowInPause = true;
    Awards.Title = []() { return Caption(TEXT("Achievements"), TEXT("成就")); };
    Awards.Build = [Ach](TArray<FUGCRow>& Rows, FText& Hint) {
        int32 Count = 0;
        const auto List = Ach->List();
        for (const auto& Item : List)
        {
            auto& Row = Rows.AddDefaulted_GetRef();
            Row.ID = Item.Id;
            Row.Label = Item.Title;
            Row.bEnabled = false;
            Row.bReadOnly = true;
            Row.Meter = float(Item.Value) / Item.Target;
            Row.Value = Item.bUnlocked ? (Item.bPending ? Caption(TEXT("Pending sync"), TEXT("待同步"))
                                                        : Caption(TEXT("Unlocked"), TEXT("已解锁")))
                                       : FText::FromString(FString::Printf(TEXT("%d / %d"), Item.Value, Item.Target));
            Count += Item.bUnlocked ? 1 : 0;
        }
        Hint = List.IsEmpty()
                   ? Caption(TEXT("No active profile or catalog"), TEXT("没有可用的账户或成就表"))
                   : FText::Format(Caption(TEXT("{0} / {1} unlocked"), TEXT("已解锁 {0} / {1}")), Count, List.Num());
        if (!GetDefault<UUASettings>()->PlatformService.IsNone())
        {
            auto& Row = Rows.AddDefaulted_GetRef();
            Row.ID = "Sync";
            Row.Label = Caption(TEXT("Sync"), TEXT("同步成就"));
        }
    };
    Awards.Execute = [Ach](FName Action) {
        if (Action == "Sync")
            Ach->Sync();
    };
#endif
#if STARTER_WITH_UNIVERSALHOTUPDATE
    auto* Update = GetGameInstance()->GetSubsystem<UUHUpdates>();
    auto* Data = GetGameInstance()->GetSubsystem<UUGDRegistry>();
    Update->OnStateChanged.AddUObject(this, &ThisClass::RefreshFeaturePage);
    auto& Patch = Menu->Sections.AddDefaulted_GetRef();
    Patch.Route = TAG_StarterUpdates;
    Patch.Title = []() { return Caption(TEXT("Game Data"), TEXT("游戏数据")); };
    Patch.Build = [Update, Data](TArray<FUGCRow>& Rows, FText& Hint) {
        const bool Busy = Update->LastResult == EUHResult::Downloading;
        auto Add = [&](FName Key, FText Label, bool Enabled, FText Value = FText()) {
            FUGCRow& Row = Rows.AddDefaulted_GetRef();
            Row.ID = Key;
            Row.Label = Label;
            Row.bEnabled = Enabled;
            Row.Value = Value;
            Row.bReadOnly = !Enabled && !Value.IsEmpty();
        };
        Add("Version", Caption(TEXT("Active version"), TEXT("当前数据版本")), false,
            FText::AsNumber(Update->ActiveVersion));
        Add("Speed", Caption(TEXT("Move speed (cm/s)"), TEXT("移动速度（厘米/秒）")), false,
            FText::AsNumber(Data->GetNumber("MoveSpeed", 465)));
        Add("Radius", Caption(TEXT("Pickup radius (cm)"), TEXT("拾取范围（厘米）")), false,
            FText::AsNumber(Data->GetNumber("PickupRadius", 190)));
        if (GetDefault<UUHSettings>()->Endpoint.IsEmpty())
            Add("Demo", Caption(TEXT("Verify sample update"), TEXT("校验示例更新")),
                !Busy && Data->GetTable("Balance"));
        else
            Add("Download", Caption(TEXT("Check for updates"), TEXT("检查更新")), !Busy);
        Add("Activate", Caption(TEXT("Apply update"), TEXT("应用更新")), !Busy && Update->PendingVersion > 0,
            Update->PendingVersion > 0 ? FText::AsNumber(Update->PendingVersion) : FText());
        Add("Rollback", Caption(TEXT("Roll back"), TEXT("回退上一版")), !Busy && Update->ActiveVersion > 0);
        Hint = UpdateMessage(Update->LastResult);
    };
    Patch.Execute = [Update](FName Action) {
        if (Action == "Demo")
        {
            FString Envelope;
            FFileHelper::LoadFileToString(
                Envelope, *(FPaths::ProjectContentDir() / TEXT("UniversalGameStarter/Updates/demo.json")));
            Update->Stage(Envelope);
        }
        else if (Action == "Download")
            Update->Download();
        else if (Action == "Activate")
            Update->Activate();
        else if (Action == "Rollback")
            Update->Rollback();
    };
#endif
    UI->Refresh();
}

/** 异步平台回执仅刷新当前存活的本地界面。 */
void AStarterController::RefreshFeaturePage()
{
    if (auto* LP = GetLocalPlayer())
        LP->GetSubsystem<UUGCUISubsystem>()->Refresh();
}

/** @param Id 本次首次解锁的成就行名。远端补齐不重复弹出本地奖励提示。 */
void AStarterController::ShowUnlock(FName Id)
{
#if STARTER_WITH_UNIVERSALACHIEVEMENTS
    for (const auto& Item : GetGameInstance()->GetSubsystem<UUAchievements>()->List())
    {
        if (Item.Id != Id)
            continue;
        Banner =
            FText::Format(Caption(TEXT("Achievement unlocked    /    {0}"), TEXT("成就解锁    /    {0}")), Item.Title);
        BannerUntil = FPlatformTime::Seconds() + 2.8;
    }
#endif
}

FText AStarterController::UnlockNotice() const
{
    return FPlatformTime::Seconds() < BannerUntil ? Banner : FText();
}
