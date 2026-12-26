#pragma once
#include "CoreMinimal.h"

namespace UGCLoc
{
/** 编辑器扩展提交候选；只在目标表已包含键时返回可绑定的本地化文本。
 * @param Key 稳定键。 @param Location 来源资产。 @param Text 待转换原文。
 */
UNIVERSALGAMECOREEDITOR_API bool OfferText(const FString& Key,const FString& Location,FText& Text);
UNIVERSALGAMECOREEDITOR_API void ReviewCandidates();
}
