#include "UHUpdates.h"
#include "UGDRegistry.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Base64.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

THIRD_PARTY_INCLUDES_START
#define UI OPENSSL_UI
#include <openssl/evp.h>
#include <openssl/x509.h>
#undef UI
THIRD_PARTY_INCLUDES_END

namespace
{
constexpr int32 MaxEnvelope = 256 * 1024;
FString CachePath()
{
    return FPaths::ProjectSavedDir() / TEXT("UniversalHotUpdate/active.json");
}

/** 通过引擎链接的 OpenSSL 校验原始消息，校验通过前不解析业务内容。
 * @param Payload UTF-8 文档字节。
 * @param Signature 发布者 RSA/SHA-256 签名。
 * @param PublicKey 项目内置的可信公钥，不能由下载包自行指定。
 */
bool SignedByPublisher(const TArray<uint8>& Payload, const TArray<uint8>& Signature, const FString& PublicKey)
{
    TArray<uint8> Der;
    if (!FBase64::Decode(PublicKey, Der) || Der.IsEmpty())
        return false;
    const unsigned char* Cursor = Der.GetData();
    EVP_PKEY* Key = d2i_PUBKEY(nullptr, &Cursor, Der.Num());
    if (!Key)
        return false;
    EVP_MD_CTX* Context = EVP_MD_CTX_new();
    const bool Valid =
        Context && EVP_PKEY_base_id(Key) == EVP_PKEY_RSA && EVP_PKEY_bits(Key) >= 2048 &&
        EVP_DigestVerifyInit(Context, nullptr, EVP_sha256(), nullptr, Key) == 1 &&
        EVP_DigestVerify(Context, Signature.GetData(), Signature.Num(), Payload.GetData(), Payload.Num()) == 1;
    EVP_MD_CTX_free(Context);
    EVP_PKEY_free(Key);
    return Valid;
}

/** @param Text JSON 对象文本。解析失败返回空指针。 */
TSharedPtr<FJsonObject> ParseObject(const FString& Text)
{
    TSharedPtr<FJsonObject> Out;
    return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) ? Out : nullptr;
}
FString DecodeText(const TArray<uint8>& Bytes)
{
    FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
    return FString(Text.Length(), Text.Get());
}
} // namespace

/** @param Collection 先初始化表注册表，异步预取完成前不恢复磁盘覆盖。 */
void UUHUpdates::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Data = Collection.InitializeDependency<UUGDRegistry>();
    Data->OnReady.AddDynamic(this, &ThisClass::TableReady);
    if (Data->GetTable("Balance"))
        Restore();
}

void UUHUpdates::Deinitialize()
{
    if (Data)
        Data->OnReady.RemoveDynamic(this, &ThisClass::TableReady);
    OnResult.Clear();
    OnStateChanged.Clear();
    Cancel();
    Super::Deinitialize();
}

/** 数值表可用后恢复上次更新。
 * @param Id 刚结束加载的表名。
 * @param bReady 引用加载和结构校验是否成功。
 */
void UUHUpdates::TableReady(FName Id, bool bReady)
{
    if (bReady && Id == "Balance" && !bRestored)
        Restore();
}

/** 同步更新结果并通知界面。
 * @param Result 下载、校验或持久化的结果。
 */
EUHResult UUHUpdates::Report(EUHResult Result)
{
    LastResult = Result;
    OnResult.Broadcast(Result);
    OnStateChanged.Broadcast();
    return Result;
}

/** 只校验，不切换生效版本。
 * @param Envelope 待验签的完整 JSON。
 * @param Version 成功时返回内容版本号。
 * @param Values 通过白名单和范围检查的行值。
 */
EUHResult UUHUpdates::Inspect(const FString& Envelope, int32& Version, TMap<FName, float>& Values) const
{
    if (!Data || !Data->GetTable("Balance"))
        return EUHResult::NotReady;
    if (Envelope.Len() > MaxEnvelope)
        return EUHResult::InvalidSignature;
    auto Doc = ParseObject(Envelope);
    FString Encoded, Stamp;
    TArray<uint8> Bytes, Signature;
    const auto* Settings = GetDefault<UUHSettings>();
    if (!Doc || !Doc->TryGetStringField(TEXT("payload"), Encoded) ||
        !Doc->TryGetStringField(TEXT("signature"), Stamp) || !FBase64::Decode(Encoded, Bytes) || Bytes.IsEmpty() ||
        !FBase64::Decode(Stamp, Signature) || Signature.IsEmpty() ||
        !SignedByPublisher(Bytes, Signature, Settings->PublicKey))
        return EUHResult::InvalidSignature;
    auto Body = ParseObject(DecodeText(Bytes));
    FString Project, Platform;
    int32 Schema, Low, High, Revision;
    if (!Body || !Body->TryGetStringField(TEXT("project"), Project) || Project != FApp::GetProjectName() ||
        !Body->TryGetStringField(TEXT("platform"), Platform) || Platform != FPlatformProperties::IniPlatformName() ||
        !Body->TryGetNumberField(TEXT("schema"), Schema) || Schema != 1 ||
        !Body->TryGetNumberField(TEXT("minBuild"), Low) || !Body->TryGetNumberField(TEXT("maxBuild"), High) ||
        Low > Settings->ClientBuild || High < Settings->ClientBuild ||
        !Body->TryGetNumberField(TEXT("version"), Revision) || Revision <= 0)
        return EUHResult::Incompatible;
    const TSharedPtr<FJsonObject>* Fields = nullptr;
    if (!Body->TryGetObjectField(TEXT("values"), Fields) || !Fields || !Fields->IsValid() ||
        (*Fields)->Values.IsEmpty() || (*Fields)->Values.Num() > 512)
        return EUHResult::InvalidValues;
    TMap<FName, float> Validated;
    for (const auto& Pair : (*Fields)->Values)
    {
        if (Pair.Key.IsEmpty() || Pair.Key.Len() >= NAME_SIZE || Pair.Value->Type != EJson::Number)
            return EUHResult::InvalidValues;
        const FName Name(*Pair.Key, FNAME_Find);
        if (Name.IsNone() || Validated.Contains(Name))
            return EUHResult::InvalidValues;
        Validated.Add(Name, static_cast<float>(Pair.Value->AsNumber()));
    }
    if (!Data->ValidateOverrides(Validated))
        return EUHResult::InvalidValues;
    Values = MoveTemp(Validated);
    Version = Revision;
    return EUHResult::Ready;
}

/** 重新验签缓存，当前版本不可用时尝试上一版，最终回退到基础表。 */
void UUHUpdates::Restore()
{
    bRestored = true;
    const auto File = CachePath();
    FString Text;
    const int64 Size = IFileManager::Get().FileSize(*File);
    if (Size < 0)
        return;
    if (Size > 3 * MaxEnvelope || !FFileHelper::LoadFileToString(Text, *File))
    {
        Report(EUHResult::StorageError);
        return;
    }
    auto Json = ParseObject(Text);
    if (!Json || !Json->TryGetStringField(TEXT("current"), Current) ||
        !Json->TryGetStringField(TEXT("previous"), Previous) || !Json->TryGetNumberField(TEXT("highest"), Highest))
    {
        Report(EUHResult::StorageError);
        return;
    }
    if (Current.IsEmpty())
        return;
    TMap<FName, float> Values;
    if (Inspect(Current, ActiveVersion, Values) != EUHResult::Ready)
    {
        Current = MoveTemp(Previous);
        Previous.Reset();
        if (Inspect(Current, ActiveVersion, Values) != EUHResult::Ready)
        {
            Current.Reset();
            Report(EUHResult::Incompatible);
            return;
        }
    }
    Highest = FMath::Max(Highest, ActiveVersion);
    Data->ReplaceOverrides(Values);
    Report(EUHResult::Applied);
}

/** 拒绝重复或更低的版本，暂存期间玩法继续沿用当前数值。
 * @param Envelope 由发布者签名的 JSON 字符串。
 */
EUHResult UUHUpdates::Stage(const FString& Envelope)
{
    if (Request)
        return EUHResult::Busy;
    int32 Version = 0;
    TMap<FName, float> Candidate;
    const auto Result = Inspect(Envelope, Version, Candidate);
    if (Result != EUHResult::Ready)
        return Report(Result);
    if (Version <= FMath::Max(Highest, PendingVersion))
        return Report(EUHResult::NotNewer);
    Pending = Envelope.TrimStartAndEnd();
    PendingVersion = Version;
    return Report(EUHResult::Ready);
}

/** 磁盘文件仅保存原始签名包，先写临时文件，再替换当前版本。
 * @param bRevert true 时选择上一版，false 时选择暂存的新版。
 */
EUHResult UUHUpdates::Commit(bool bRevert)
{
    if (Request)
        return EUHResult::Busy;
    if (!bRestored || (bRevert ? Current.IsEmpty() : Pending.IsEmpty()))
        return Report(EUHResult::NotReady);
    const auto Map = GetDefault<UUHSettings>()->ActivationMap.GetLongPackageName();
    if (Map.IsEmpty() || !GetWorld() || UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) != Map)
        return Report(EUHResult::WrongMap);
    const FString Candidate = bRevert ? Previous : Pending;
    TMap<FName, float> Values;
    int32 Version = 0;
    if (!Candidate.IsEmpty())
    {
        auto Result = Inspect(Candidate, Version, Values);
        if (Result != EUHResult::Ready)
            return Report(Result);
    }
    const FString Backup = bRevert ? FString() : Current;
    auto State = MakeShared<FJsonObject>();
    State->SetStringField(TEXT("current"), Candidate);
    State->SetStringField(TEXT("previous"), Backup);
    State->SetNumberField(TEXT("highest"), FMath::Max(Highest, Version));
    FString Json;
    if (!FJsonSerializer::Serialize(State, TJsonWriterFactory<>::Create(&Json)))
        return Report(EUHResult::StorageError);
    auto& Files = IFileManager::Get();
    const FString Path = CachePath(), Temp = Path + TEXT(".tmp");
    Files.MakeDirectory(*FPaths::GetPath(Path), true);
    if (!FFileHelper::SaveStringToFile(Json, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !Files.Move(*Path, *Temp, true))
        return Report(EUHResult::StorageError);
    Previous = Backup;
    Current = Candidate;
    ActiveVersion = Version;
    Highest = FMath::Max(Highest, Version);
    Pending.Reset();
    PendingVersion = 0;
    Data->ReplaceOverrides(Values);
    return Report(bRevert ? EUHResult::RolledBack : EUHResult::Applied);
}

EUHResult UUHUpdates::Activate()
{
    return Commit(false);
}
EUHResult UUHUpdates::Rollback()
{
    return Commit(true);
}

void UUHUpdates::Cancel()
{
    if (Request)
    {
        Request->OnProcessRequestComplete().Unbind();
        Request->CancelRequest();
        Request.Reset();
    }
    Pending.Reset();
    PendingVersion = 0;
    Report(EUHResult::Idle);
}

/** 下载单个有界签名封包。网络线程只收字节，回到游戏线程后才访问 UObject。 */
EUHResult UUHUpdates::Download()
{
    if (Request)
        return EUHResult::Busy;
    const auto URL = GetDefault<UUHSettings>()->Endpoint;
    if (!URL.StartsWith(TEXT("https://")))
        return Report(EUHResult::NoEndpoint);
    auto Http = FHttpModule::Get().CreateRequest();
    Http->SetURL(URL);
    Http->SetVerb(TEXT("GET"));
    Http->SetTimeout(20.f);
    struct FDownloadBuffer
    {
        TArray<uint8> Bytes;
        bool bOverflow = false;
    };
    auto Buffer = MakeShared<FDownloadBuffer, ESPMode::ThreadSafe>();
    if (!Http->SetResponseBodyReceiveStreamDelegateV2(
            FHttpRequestStreamDelegateV2::CreateLambda([Buffer](void* Ptr, int64& Length) {
                if (!Ptr || Length < 0 || Length > MaxEnvelope - Buffer->Bytes.Num())
                {
                    Buffer->bOverflow = true;
                    Length = 0;
                    return;
                }
                Buffer->Bytes.Append(static_cast<const uint8*>(Ptr), int32(Length));
            })))
        return Report(EUHResult::TransferFailed);
    Http->OnProcessRequestComplete().BindWeakLambda(
        this, [this, Buffer](FHttpRequestPtr Req, FHttpResponsePtr Response, bool OK) {
            if (Request != Req)
                return;
            Request.Reset();
            if (!OK || !Response || Response->GetResponseCode() != 200 || Buffer->bOverflow ||
                Buffer->Bytes.IsEmpty() || !Response->GetURL().StartsWith(TEXT("https://")))
            {
                Report(EUHResult::TransferFailed);
                return;
            }
            Stage(DecodeText(Buffer->Bytes));
        });
    Request = Http;
    if (!Http->ProcessRequest())
    {
        Request.Reset();
        return Report(EUHResult::TransferFailed);
    }
    return Report(EUHResult::Downloading);
}
