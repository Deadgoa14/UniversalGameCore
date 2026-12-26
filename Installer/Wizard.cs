using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using Microsoft.Win32;

/** WPF 入口。界面选择与后台安装计划分离。 */
internal sealed class Wizard
{
    public readonly Window Window;
    readonly Dictionary<string,CheckBox> tiles=new Dictionary<string,CheckBox>();
    readonly List<string> report=new List<string>();
    string lastProject="";
    bool busy,updating;
    T Get<T>(string name) where T:FrameworkElement=>(T)Window.FindName(name);
    TextBox Field(string id)=>Get<TextBox>(id);
    Button Button(string id)=>Get<Button>(id);
    CheckBox Menu=>Get<CheckBox>("Menu");
    string Project=>Field("Project").Text.Trim().Trim('"');

    /** @param args 可选的工程文件路径，支持拖到 EXE 上启动。 */
    public Wizard(string[] args)
    {
        using(var input=Setup.Resource("view"))Window=(Window)XamlReader.Load(input);
        Window.MaxHeight=SystemParameters.WorkArea.Height;
        Window.MaxWidth=SystemParameters.WorkArea.Width;
        Add(Setup.Core,"核心组件   ·   必需","存档、设置、音量、本地化和按键重绑定",true);
        Add(Setup.UI,"菜单与界面","CommonUI 导航、设置页面和确认弹窗",true);
        Add(Setup.Pool,"对象池","异步加载、分帧预热和 Actor 复用",false);
        Add(Setup.Data,"静态数据","DataTable 注册、缓存和类型化查询",false);
        Add(Setup.Achievements,"成就系统","本地成就、进度记录和平台接口",false);
        Add(Setup.Hot,"数值热更新","签名校验、回滚，自动包含静态数据",false);
        Add(Setup.Events,"游戏事件","剧情条件、行为、事件总线和共用节点编辑器",false);
        Add(Setup.Interaction,"场景交互","NPC、道具的交互距离、优先级和条件",false);
        Add(Setup.Dialogue,"人物对话","角色资料、分支选择、配音与历史记录",false);
        Add(Setup.Quest,"任务系统","多阶段目标、任务追踪、奖励与存档",false);
        tiles[Setup.Core].IsEnabled=false;
        foreach(var box in tiles.Values){box.Checked+=(s,e)=>Update();box.Unchecked+=(s,e)=>Update();}
        Button("All").Click+=(s,e)=>Select(true);
        Button("Minimal").Click+=(s,e)=>Select(false);
        Button("Browse").Click+=(s,e)=>{
            var d=new OpenFileDialog {Title="选择 UE 5.9 项目",Filter="虚幻项目 (*.uproject)|*.uproject"};
            if(d.ShowDialog(Window)==true)Field("Project").Text=d.FileName;
        };
        Button("FindIMC").Click+=(s,e)=>{
            var d=new OpenFileDialog {Title="选择项目中的游戏 Input Mapping Context",Filter="输入映射 (*.uasset)|*.uasset"};
            if(File.Exists(Project))d.InitialDirectory=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(Project)),"Content");
            if(d.ShowDialog(Window)==true)Field("IMC").Text=d.FileName;
        };
        Button("FindEngine").Click+=(s,e)=>Folder("Engine");
        Button("FindSDK").Click+=(s,e)=>Folder("SDK");
        Button("Check").Click+=async(s,e)=>await Run(false);
        Button("Install").Click+=async(s,e)=>await Run(true);
        Button("Export").Click+=(s,e)=>Export();
        Window.Closing+=(s,e)=>{if(busy){e.Cancel=true;State("请等本次检查或编译完成再关闭。",true);}};
        Window.PreviewDragOver+=(s,e)=>{
            e.Effects=!busy && e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;e.Handled=true;
        };
        Window.PreviewDrop+=(s,e)=>{
            if(busy)return;
            var paths=e.Data.GetData(DataFormats.FileDrop) as string[];
            if(paths!=null && paths.Length==1)Field("Project").Text=paths[0];
            e.Handled=true;
        };
        Field("Project").TextChanged+=(s,e)=>{if(!busy)State("请确认项目路径和组件选择");};
        var exe=AppDomain.CurrentDomain.BaseDirectory;
        var sdk=Path.GetFullPath(Path.Combine(exe,"../Saved/UE59SDK"));
        if(Directory.Exists(Path.Combine(sdk,"HostWin64/Win64/VS2026")) && File.Exists(Path.Combine(exe,"../OpenExample.cmd")))
            Field("SDK").Text=sdk;
        if(args.Length>0)Field("Project").Text=args[0];
        else foreach(var dir in new[]{Environment.CurrentDirectory,exe})
        {
            try{
                var files=Directory.GetFiles(dir,"*.uproject");
                if(files.Length==1){Field("Project").Text=files[0];break;}
            }catch(UnauthorizedAccessException){}
        }
        Update();
        Log("安装器 "+Setup.Version+"   ·   请关闭目标工程。原版 1.0 文件会备份并升级，遇到自定义同名文件则停止。");
        Log("勾选需要的功能后可直接安装。未选中的已安装组件将保留。");
    }

    void Folder(string name)
    {
        using(var d=new System.Windows.Forms.FolderBrowserDialog{ShowNewFolderButton=false,
            Description=name=="Engine"?"选择 UE_5.9 安装目录":"选择含 HostWin64 的 AutoSDK 根目录"})
            if(d.ShowDialog()==System.Windows.Forms.DialogResult.OK)Field(name).Text=d.SelectedPath;
    }
    /** @param id 插件名。 @param title 显示名。 @param desc 用途。 @param on 初始选择。 */
    void Add(string id,string title,string desc,bool on)
    {
        var content=new StackPanel();
        content.Children.Add(new TextBlock{Text=title,FontWeight=FontWeights.SemiBold,Foreground=Brushes.DarkSlateGray});
        content.Children.Add(new TextBlock{Text=desc,Margin=new Thickness(0,4,0,0),FontSize=12,Foreground=Brushes.SlateGray,TextWrapping=TextWrapping.Wrap});
        var tile=new CheckBox{IsChecked=on,Content=content,ToolTip=id,Style=(Style)Window.FindResource("tile")};
        tiles[id]=tile;
        Get<Panel>("Tiles").Children.Add(tile);
    }
    void Select(bool all)
    {
        updating=true;
        foreach(var p in tiles)p.Value.IsChecked=all||p.Key==Setup.Core;
        updating=false;Update();
    }
    /** 热更新依赖数据表，禁用 UI 时取消主菜单接管。 */
    void Update()
    {
        if(updating)return;
        updating=true;
        bool needed=tiles[Setup.Hot].IsChecked==true;
        if(needed)tiles[Setup.Data].IsChecked=true;
        tiles[Setup.Data].IsEnabled=!needed;
        bool story=tiles[Setup.Dialogue].IsChecked==true || tiles[Setup.Quest].IsChecked==true || tiles[Setup.Interaction].IsChecked==true;
        if(story)tiles[Setup.Events].IsChecked=true;
        tiles[Setup.Events].IsEnabled=!story;
        Menu.IsEnabled=tiles[Setup.UI].IsChecked==true;
        if(!Menu.IsEnabled)Menu.IsChecked=false;
        Get<TextBlock>("Count").Text="已选 "+tiles.Values.Count(x=>x.IsChecked==true)+" / "+tiles.Count;
        updating=false;
    }
    void State(string text,bool error=false)
    {
        var label=Get<TextBlock>("Status");
        label.Text=text;
        label.Foreground=error?Brushes.Firebrick:Brushes.Teal;
    }
    void Log(string s)
    {
        report.Add(s);
        Field("Log").AppendText(s+Environment.NewLine);
        Field("Log").ScrollToEnd();
    }
    /** 在后台执行检查与编译，防止关闭窗口中断事务。
     * @param install 为 false 时只检查，不写入工程。
     */
    async Task Run(bool install)
    {
        if(busy)return;
        string path=Project,engine=Field("Engine").Text,sdk=Field("SDK").Text,imc=Field("IMC").Text;
        bool menu=Menu.IsChecked==true;
        var names=tiles.Where(p=>p.Value.IsChecked==true).Select(p=>p.Key).ToArray();
        if(install && path!="" && MessageBox.Show(Window,
            "仅对可信工程继续。安装器将备份原文件，写入所选组件并运行项目的构建脚本。"+
            (menu?"\n游戏入口将改为主菜单，原默认地图作为开始关卡。":"\n保留当前游戏入口。")+
            "\n\n"+path,"确认安装并编译",MessageBoxButton.OKCancel,MessageBoxImage.Information)!=MessageBoxResult.OK)return;
        lastProject=path;
        busy=true;
        Get<StackPanel>("Options").IsEnabled=Button("Check").IsEnabled=Button("Install").IsEnabled=Button("Export").IsEnabled=false;
        var progress=Get<ProgressBar>("Progress");
        progress.IsIndeterminate=true;
        report.Clear();Field("Log").Clear();
        Log("Universal Game Installer "+Setup.Version+"   ·   "+DateTime.Now.ToString("s"));
        Log((install?"安装":"预检")+"   ·   "+string.Join(", ",names)+(menu?"   ·   自动菜单":""));
        State("正在检查项目、组件与引擎…");
        try
        {
            await Task.Run(()=>{
                var setup=new Setup(s=>Window.Dispatcher.Invoke(()=>{
                    Log(s);
                    if(s.StartsWith("正在编译"))State(s);
                }));
                setup.Sdk=sdk;
                setup.Mapping=imc;
                setup.Prepare(path,engine,names,menu);
                if(install)setup.Commit();
            });
            progress.Value=100;
            State(install?"已完成安装与编译，可打开 UE 工程":"检查通过，未写入工程。安装时将实际编译验证。");
        }
        catch(Exception ex)
        {
            progress.Value=0;
            State("未完成  ·  查看下方错误或导出诊断报告",true);
            Log(Program.Error(ex));
        }
        finally
        {
            busy=false;progress.IsIndeterminate=false;
            Get<StackPanel>("Options").IsEnabled=Button("Check").IsEnabled=Button("Install").IsEnabled=Button("Export").IsEnabled=true;
        }
    }

    /** 仅在用户选择路径后保存检查摘要，不上传任何内容。 */
    void Export()
    {
        var d=new SaveFileDialog{FileName="UGC-diagnostics-"+DateTime.Now.ToString("yyyyMMdd-HHmmss")+".txt",Filter="文本文件|*.txt"};
        if(d.ShowDialog(Window)!=true)return;
        try
        {
            File.WriteAllText(d.FileName,Program.Redact(string.Join(Environment.NewLine,report),lastProject),Encoding.UTF8);
            State("已导出报告。反馈前请检查是否包含不便公开的内容。");
        }
        catch(Exception e){State(Program.Error(e),true);}
    }
}
