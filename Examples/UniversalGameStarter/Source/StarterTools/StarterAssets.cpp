#include "StarterAssets.h"
#include "Materials/Material.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "PlayerMappableKeySettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
IMPLEMENT_MODULE(FDefaultModuleImpl, StarterTools)

namespace
{
/** 兼容只接收源文案和带开发者备注的两种字符串表接口。 */
template <typename T> void WriteString(T& Table, const FTextKey& Key, const FString& Source)
{
    if constexpr (requires { Table.SetSourceString(Key, Source, FString()); })
        Table.SetSourceString(Key, Source, FString());
    else
        Table.SetSourceString(Key, Source);
}

template <class T> T* MakeAsset(FString Path)
{
    UPackage* P = CreatePackage(*Path);
    return NewObject<T>(P, *FPackageName::GetLongPackageAssetName(Path), RF_Public | RF_Standalone);
}

/** 登记到资源注册表并保存为项目或插件资产。
 * @param Obj 带有独立包名的顶层对象。
 */
void WriteAsset(UObject* Obj)
{
    auto* P = Obj->GetOutermost();
    FAssetRegistryModule::AssetCreated(Obj);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    FString File = FPackageName::LongPackageNameToFilename(P->GetName(), FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(P, Obj, *File, Args))
        UE_LOG(LogTemp, Error, TEXT("Cannot write %s"), *File);
}
} // namespace

/** 仅用于首次创建空白示例的资产。已存在的字符串表会阻止重复生成。 */
void UStarterAssets::Seed()
{
    const FString Root = TEXT("/Game/UniversalGameStarter/Framework/");
    const FString TablePath = Root + TEXT("Text/ST_UGC_UI");
    if (FPackageName::DoesPackageExist(TablePath))
        return;
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectDir() / TEXT("Tools/UI.tsv"))))
        return;
    UStringTable* Table = MakeAsset<UStringTable>(TablePath);
    auto Data = Table->GetMutableStringTable();
    Data->SetNamespace(TEXT("UGCore"));
    for (const FString& Line : Lines)
    {
        TArray<FString> Parts;
        if (Line.ParseIntoArray(Parts, TEXT("\t")) == 3)
            WriteString(*Data, FTextKey(*Parts[0]), Parts[1]);
    }
    WriteAsset(Table);
    auto* Master = MakeAsset<USoundClass>(Root + TEXT("Audio/SC_UGC_Master"));
    for (FString Name : {TEXT("SFX"), TEXT("BGM")})
    {
        auto* Child = MakeAsset<USoundClass>(Root + TEXT("Audio/SC_UGC_") + Name);
        Child->ParentClass = Master;
        Master->ChildClasses.Add(Child);
        WriteAsset(Child);
    }
    WriteAsset(Master);
    WriteAsset(MakeAsset<USoundMix>(Root + TEXT("Audio/SM_UGC_User")));
    const FString Game = TEXT("/Game/UniversalGameStarter/Input/");
    auto* IMC = MakeAsset<UInputMappingContext>(Game + TEXT("IMC_Gameplay"));
    auto Bind = [&](FString ID, FKey Key) {
        UInputAction* Action = MakeAsset<UInputAction>(Game + TEXT("IA_") + ID);
        auto* Settings = NewObject<UPlayerMappableKeySettings>(Action);
        Settings->Name = FName(*ID);
        Settings->DisplayName = FText::FromStringTable(Table->GetStringTableId(), ID.Replace(TEXT("Pad"), TEXT("")));
        FObjectPropertyBase* Prop =
            FindFProperty<FObjectPropertyBase>(UInputAction::StaticClass(), TEXT("PlayerMappableKeySettings"));
        Prop->SetObjectPropertyValue_InContainer(Action, Settings);
        WriteAsset(Action);
        IMC->MapKey(Action, Key);
    };
    Bind(TEXT("Forward"), EKeys::W);
    Bind(TEXT("Backwards"), EKeys::S);
    Bind(TEXT("Left"), EKeys::A);
    Bind(TEXT("Right"), EKeys::D);
    Bind(TEXT("Interact"), EKeys::E);
    Bind(TEXT("Pause"), EKeys::P);
    Bind(TEXT("ForwardPad"), EKeys::Gamepad_DPad_Up);
    Bind(TEXT("BackwardsPad"), EKeys::Gamepad_DPad_Down);
    Bind(TEXT("LeftPad"), EKeys::Gamepad_DPad_Left);
    Bind(TEXT("RightPad"), EKeys::Gamepad_DPad_Right);
    Bind(TEXT("InteractPad"), EKeys::Gamepad_FaceButton_Left);
    Bind(TEXT("PausePad"), EKeys::Gamepad_Special_Right);
    WriteAsset(IMC);
    auto* Menu = MakeAsset<UInputMappingContext>(Root + TEXT("Input/IMC_UI"));
    auto UIAction = [&](FString Name, FKey KB, FKey Pad) {
        auto* IA = MakeAsset<UInputAction>(Root + TEXT("Input/IA_") + Name);
        IA->bTriggerWhenPaused = true;
        WriteAsset(IA);
        Menu->MapKey(IA, KB);
        Menu->MapKey(IA, Pad);
    };
    UIAction(TEXT("Accept"), EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom);
    UIAction(TEXT("Cancel"), EKeys::Escape, EKeys::Gamepad_FaceButton_Right);
    UIAction(TEXT("Next"), EKeys::Tab, EKeys::Gamepad_RightShoulder);
    UIAction(TEXT("Previous"), EKeys::PageUp, EKeys::Gamepad_LeftShoulder);
    WriteAsset(Menu);
}

/** 在无渲染器的命令行环境更新材质图，不请求预览着色器。
 * @param Material 新建的独立材质，不处理类默认对象。
 */
void UStarterAssets::FinalizeNewMaterial(UMaterial* Material)
{
    if (!IsValid(Material) || Material->HasAnyFlags(RF_ClassDefaultObject))
        return;
    Material->PreEditChange(nullptr);
    Material->PostEditChange();
    Material->MarkPackageDirty();
}
