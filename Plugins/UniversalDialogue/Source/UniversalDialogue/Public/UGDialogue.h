#pragma once
#include "CoreMinimal.h"
#include "UGStory.h"
#include "UGDialogue.generated.h"

UENUM(BlueprintType)
enum class EUGBeat : uint8 { Line, Choice, Branch, Action, Random, Delay, SubDialogue, End };

/** 共享角色资料。表情名映射到不同的立绘，音频可被单句覆盖。 */
UCLASS(BlueprintType)
class UNIVERSALDIALOGUE_API UUGSpeaker : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    FName CharacterId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    FLinearColor NameColor=FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    TMap<FName,TSoftObjectPtr<class UTexture2D>> Portraits;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    TSoftObjectPtr<class USoundBase> Voice;
};

/** Link 直接指向目标节点。Choice 显示所有可用出口，Branch 选择第一个满足条件的出口。 */
UCLASS()
class UNIVERSALDIALOGUE_API UUGDialogueBeat : public UUGFlowNode
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    EUGBeat Type=EUGBeat::Line;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    TObjectPtr<UUGSpeaker> Speaker;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    FName Expression;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    TSoftObjectPtr<USoundBase> Voice;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue",meta=(ClampMin=0))
    float Seconds=1.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
    TSoftObjectPtr<class UUGDialogue> Child;
    virtual FString Kind() const override {return StaticEnum<EUGBeat>()->GetNameStringByValue((int64)Type);}
    virtual FString Problem() const override;
};

UCLASS(BlueprintType)
class UNIVERSALDIALOGUE_API UUGDialogue : public UUGFlowAsset
{
    GENERATED_BODY()
public:
    virtual UClass* NodeType() const override {return UUGDialogueBeat::StaticClass();}
};

USTRUCT(BlueprintType)
struct FUGTranscript
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Dialogue")
    TArray<FString> Lines;
    UPROPERTY(BlueprintReadOnly, Category="Dialogue")
    TMap<FString,FName> Choices;
    UPROPERTY(BlueprintReadOnly, Category="Dialogue")
    TSet<FName> Completed;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUGDialogueChanged);

/** 单本地玩家会话。历史记录和分支跟随当前槽，界面只消费状态。 */
UCLASS()
class UNIVERSALDIALOGUE_API UUGDialogueService : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    /** @param Asset 对话定义。 @param Participant 交互对象，供条件与动作使用。 */
    UFUNCTION(BlueprintCallable, Category="Dialogue")
    bool BeginDialogue(UUGDialogue* Asset, UObject* Participant);
    /** @param Index 选项在可见列表中的索引，普通对白忽略该值。 */
    UFUNCTION(BlueprintCallable, Category="Dialogue")
    bool Advance(int32 Index=0);
    /** 取消不会执行余下动作或发出完成事件。 */
    UFUNCTION(BlueprintCallable, Category="Dialogue")
    void Cancel();
    /** 快进到下一个选择或结束。 */
    UFUNCTION(BlueprintCallable, Category="Dialogue")
    void Skip();
    UFUNCTION(BlueprintPure, Category="Dialogue")
    FText VisibleText() const;
    UFUNCTION(BlueprintCallable, Category="Dialogue")
    FUGTranscript History();
    UPROPERTY(BlueprintAssignable, Category="Dialogue")
    FUGDialogueChanged OnChanged;
    UPROPERTY(BlueprintReadOnly, Transient, Category="Dialogue")
    TObjectPtr<UUGDialogueBeat> Current;
    UPROPERTY(BlueprintReadOnly, Transient, Category="Dialogue")
    TArray<FText> Options;
    UPROPERTY(BlueprintReadWrite, Category="Dialogue")
    float CharactersPerSecond=0;
    UPROPERTY(BlueprintReadWrite, Category="Dialogue")
    bool bAutoPlay=false;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UUGStoryBus> Bus;
    UPROPERTY(Transient)
    TObjectPtr<UUGDialogue> Flow;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UUGDialogue>> Parents;
    UPROPERTY(Transient)
    FUGStoryEvent Context;
    UPROPERTY(Transient)
    TObjectPtr<class UAudioComponent> Playing;
    TWeakObjectPtr<UUGCProgressSave> Slot;
    TWeakObjectPtr<UWorld> Scene;
    TArray<FName> Returns;
    TArray<int32> Visible;
    FTSTicker::FDelegateHandle Timer;
    float Age=0;
    bool bRunning=false;
    bool Tick(float Delta);
    bool Seek(FName Id);
    void Remember(FName Selection=NAME_None);
};
