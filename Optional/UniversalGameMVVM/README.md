# 可选 UMG Viewmodel 适配器

只在需要引擎 MVVM 绑定编辑器时安装。普通 UMG 控件可以直接订阅 Model.OnChanged。

1. 把 UniversalGameMVVM 文件夹放到项目 Plugins 下，确保项目已安装新版 UniversalGameCore 和 UniversalGameUI。
2. 在插件面板启用 Universal Game MVVM Adapter 和引擎的 UMG Viewmodel，重启并编译。
3. 在自己的 Widget 中创建 UGCMVVMAdapter，调用 Bind Menu，传入 UGC UI Subsystem 的 Get Menu。将该对象设置为页面的手动 MVVM 数据源。Title、Message、HUD、Rows、Tab、音量、显示模式及其他已声明属性通过 FieldNotify 更新。
4. 界面通过适配器的 Menu 和 Settings 转发用户操作，避免回写显示副本。页面销毁时 Bind Menu 传空，切图后重新取新菜单。

本适配器是单向的显示层桥接。旧蓝图直接绑定 UMVVMViewModelBase 版菜单模型的，需要重新指定数据源。可用 Tools/Verify.ps1 -WithMVVM 验证已启用的项目。
