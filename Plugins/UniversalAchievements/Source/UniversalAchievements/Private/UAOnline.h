#pragma once
#include "UAchievements.h"

/** 创建当前世界的 Online Subsystem 适配器，复用宿主登录，不负责登录账号。
 * @param Instance 持有世界的游戏实例。
 * @param Service 要求匹配的服务名，例如 Steam。
 */
TSharedPtr<IUAProvider> MakeUAOnline(UGameInstance* Instance, FName Service);
