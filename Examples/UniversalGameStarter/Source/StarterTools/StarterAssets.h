#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StarterAssets.generated.h"

/** 一次性生成示例的输入与本地化资产。只在编辑器显式运行时使用。 */
UCLASS()
class UStarterAssets : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** 仅用于首次创建空白示例的资产。已存在的字符串表会阻止重复生成。 */
    UFUNCTION(BlueprintCallable, Category = "Starter")
    static void Seed();
    /** 首次创建示例对话、角色资料、任务和独立字符串表。 */
    UFUNCTION(BlueprintCallable, Category = "Starter")
    static void SeedStory();

    /** 生成示例时提交新材质的节点修改，着色器留给编辑器或 Cook 编译。
     * @param Material 刚创建且尚未保存的示例材质。
     */
    UFUNCTION(BlueprintCallable, Category = "Starter")
    static void FinalizeNewMaterial(class UMaterial* Material);
};
