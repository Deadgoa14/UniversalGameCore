#pragma once
class UWorld;
class UUGCMenuViewModel;
/** 仅在隔离的测试存档目录调用；不登录真实平台。 */
namespace StarterChecks
{
/** 等待静态表预加载。
 * @param World 当前测试场景。
 */
bool Ready(UWorld* World);
/** 在主菜单验证更新和模拟平台。
 * @param World 当前测试场景。
 * @param Menu 正在接受命令的菜单。
 */
bool BeforePlay(UWorld* World, UUGCMenuViewModel* Menu);
/** 检查关卡中禁止回滚。
 * @param World 当前测试场景。
 */
bool DuringPlay(UWorld* World);
/** 检查拾取后的成就状态。
 * @param World 当前测试场景。
 * @param Menu 正在接受命令的菜单。
 */
bool AfterPickup(UWorld* World, UUGCMenuViewModel* Menu);
/** 检查重启后缓存恢复。
 * @param World 当前测试场景。
 */
bool Restart(UWorld* World);
} // namespace StarterChecks
