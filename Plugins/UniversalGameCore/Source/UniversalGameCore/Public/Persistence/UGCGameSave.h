#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "UGCGameSave.generated.h"

UENUM(BlueprintType)
enum class EUGCResult : uint8
{
    Ok,
    Empty,
    Busy,
    Corrupt,
    Incompatible,
    Failed,
    RestoreError
};

/** 通用存档基类。升级 Version 的类默认值并实现 Upgrade，禁止直接覆盖新版本。 */
UCLASS(Abstract, Blueprintable)
class UNIVERSALGAMECORE_API UUGCGameSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UGC")
    int32 Version = 1;
    /** 迁移旧版字段。成功返回 true 后存储器更新版本号。
     * @param TargetVersion 目标类默认值中声明的版本。
     */
    UFUNCTION(BlueprintNativeEvent, Category = "UGC")
    bool Upgrade(int32 TargetVersion);
    virtual bool Upgrade_Implementation(int32 TargetVersion) { return false; }
    /** 校验自定义字段的范围和引用，失败会阻止读写。 */
    UFUNCTION(BlueprintNativeEvent, Category = "UGC")
    bool IsPayloadValid() const;
    virtual bool IsPayloadValid_Implementation() const { return true; }
};

/** 游戏进度元数据。项目子类只需增加可序列化的反射字段。 */
UCLASS(Blueprintable)
class UNIVERSALGAMECORE_API UUGCProgressSave : public UUGCGameSave
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TSoftObjectPtr<UWorld> Map;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    FDateTime SavedAt;
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    double Seconds = 0;
    /** 可选插件按稳定名称保存独立数据。旧槽无此字段时使用空表。 */
    UPROPERTY()
    TMap<FName, FString> ModuleData;
    /** 可供条件判断及任务奖励读取的槽内整数，例如声望和金币。 */
    UPROPERTY(BlueprintReadOnly, Category = "UGC")
    TMap<FName, int32> StoryValues;
};

/** 项目用户偏好的扩展点。不要在这里复制键位或显示器的原生配置。 */
UCLASS(Blueprintable)
class UNIVERSALGAMECORE_API UUGCPreferencesSave : public UUGCGameSave
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UGC")
    FString Culture;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UGC")
    float MasterVolume = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UGC")
    float SFXVolume = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UGC")
    float BGMVolume = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UGC")
    bool bMotionBlurEnabled = true;
    /** 限制三路增益在 0 到 1 之间，并将缺失文化回退到可用语言。 */
    void Normalize();
};
