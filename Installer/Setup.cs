using System;
using System.Linq;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using System.Diagnostics;
using System.Reflection;
using System.Security.Cryptography;
using Microsoft.Win32;
using System.Management;
using Obj=System.Collections.Generic.Dictionary<string,object>;

/** 安装计划只在内存中构建，所有磁盘修改集中到 Commit。 */
internal sealed partial class Setup
{
    public const string Core="UniversalGameCore", UI="UniversalGameUI", Data="UniversalGameData",
        Hot="UniversalHotUpdate", Pool="UniversalActorPool", Achievements="UniversalAchievements";
    public const string Events="UniversalGameEvents",Interaction="UniversalInteraction",Dialogue="UniversalDialogue",Quest="UniversalQuest";
    public static readonly string[] Names={Core,UI,Pool,Data,Achievements,Hot,Events,Interaction,Dialogue,Quest};
    public const string Version="1.1.0";
    static readonly Encoding Utf=new UTF8Encoding(false,true);
    static readonly JavaScriptSerializer Json=new JavaScriptSerializer {MaxJsonLength=16777216};
    readonly Dictionary<string,byte[]> Resources=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
    readonly Dictionary<string,byte[]> Changes=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
    readonly Dictionary<string,byte[]> Before=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
    readonly HashSet<string> Selected=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    readonly Dictionary<string,string> UpgradeHashes;
    readonly Action<string> Log;
    string Root, Project, Engine, Target, Name, Module, VersionUE;
    bool Auto;
    public string Sdk, Mapping;
    public string Backup {get;private set;}
    public int Count=>Changes.Count;
    public static Stream Resource(string id)=>Assembly.GetExecutingAssembly().GetManifestResourceStream(id);
    public static void Require(bool ok,string code,string message)
    {
        if (!ok) throw new InvalidOperationException("["+code+"] "+message);
    }
    static string Str(Obj v,string key)=>v.ContainsKey(key)? Convert.ToString(v[key]):"";
    static List<Obj> Entries(Obj obj,string key)
    {
        if (!obj.ContainsKey(key)) return new List<Obj>();
        Require(obj[key] is System.Collections.IList,"P03",key+" 必须是数组。");
        return ((System.Collections.IList)obj[key]).Cast<Obj>().ToList();
    }

    /** 校验所有内嵌文件及名称，阻止错误包进入用户项目。
     * @param log 写入界面的状态回调。
     */
    public Setup(Action<string> log)
    {
        Log=log;
        using (var text=new StreamReader(Resource("hashes")))
        using (var zip=new ZipArchive(Resource("payload"),ZipArchiveMode.Read))
        using (var sha=SHA256.Create())
        {
            var hashes=Json.Deserialize<Dictionary<string,string>>(text.ReadToEnd());
            foreach (var item in zip.Entries)
            {
                var key=item.FullName;
                Require(hashes.ContainsKey(key) && !Resources.ContainsKey(key),"F01","无效或重复资源 "+key);
                using(var input=item.Open())
                using(var buffer=new MemoryStream())
                {
                    input.CopyTo(buffer);
                    var bytes=buffer.ToArray();
                    Require(BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").Equals(hashes[key],StringComparison.OrdinalIgnoreCase),
                        "F02","文件校验失败，请重新下载安装器。"+key);
                    Resources.Add(key,bytes);
                }
            }
            UpgradeHashes=Json.Deserialize<Dictionary<string,string>>(Default("UpgradeHashes"));
            Require(Resources.Count==hashes.Count,"F03","安装包缺少文件，请重新下载。");
        }
    }

    /** 限定所有写入都在工程目录内，拒绝联接点或符号链接。
     * @param rel 以项目根目录为基准的相对路径。
     */
    string Local(string rel)
    {
        var path=Path.GetFullPath(Path.Combine(Root,rel));
        Require(path.StartsWith(Root+"\\",StringComparison.OrdinalIgnoreCase),"P04","路径超出工程目录。");
        for(var cur=path;cur.Length>Root.Length;cur=Path.GetDirectoryName(cur))
            if (Directory.Exists(cur)||File.Exists(cur))
                Require(!File.GetAttributes(cur).HasFlag(FileAttributes.ReparsePoint),"P05","路径含联接或链接，请先核对 "+cur);
        return path;
    }
    string Rel(string full)=>full.Substring(Root.Length+1).Replace('\\','/');
    string Default(string key)=>Utf.GetString(Resources["Defaults/"+key]);
    string Read(string rel)
    {
        string f=Local(rel);
        if(!File.Exists(f)) return "";
        var bytes=File.ReadAllBytes(f);
        Before[rel]=bytes;
        using(var reader=new StreamReader(new MemoryStream(bytes),Utf,true))return reader.ReadToEnd();
    }

    /** 仅允许显式合并的配置和构建脚本发生变化。
     * @param rel 目标路径。 @param data 新内容。 @param merge 是否为已读取的可合并文件。
     */
    void Plan(string rel,byte[] data,bool merge=false)
    {
        var path=Local(rel);
        Require(!Directory.Exists(path),"F04","目标是目录 "+rel);
        var old=File.Exists(path)?File.ReadAllBytes(path):null;
        if (old!=null && old.SequenceEqual(data)) return;
        if (old!=null)
        {
            // 只迁移已知未修改的 1.0 文件。自定义资产或源码仍保持冲突保护。
            bool original=false;
            if (!merge && UpgradeHashes.TryGetValue(rel,out var expected))
            {
                using(var sha=SHA256.Create())
                    original=BitConverter.ToString(sha.ComputeHash(old)).Replace("-","").Equals(expected,StringComparison.OrdinalIgnoreCase);
                if(original)Log("备份并升级原版文件  "+rel);
            }
            Require(original || (merge && Before.ContainsKey(rel) && Before[rel].SequenceEqual(old)),"F05","已有不同版本或被修改的文件，未覆盖 "+rel);
            Require(!File.GetAttributes(path).HasFlag(FileAttributes.ReadOnly),"F06","请先签出或解除只读 "+rel);
        }
        Before[rel]=old;
        Changes.Add(rel,data);
    }
    void PlanText(string rel,string value)
    {
        var raw=Before.ContainsKey(rel)?Before[rel]:null;
        Encoding enc=Utf;
        if (raw!=null)
            foreach(var candidate in new[]{Encoding.UTF8,Encoding.Unicode,Encoding.BigEndianUnicode})
                if (raw.Take(candidate.GetPreamble().Length).SequenceEqual(candidate.GetPreamble())) {enc=candidate;break;}
        Plan(rel,enc.GetPreamble().Concat(enc.GetBytes(value)).ToArray(),true);
    }

    /** 解析 Launcher、注册表或手选引擎路径，验证实际 Build.version 和编译程序。
     * @param association 项目声明的引擎关联。 @param hint 可选的安装根目录。
     */
    void FindEngine(string association,string hint)
    {
        var custom=Registry.GetValue(@"HKEY_CURRENT_USER\Software\Epic Games\Unreal Engine\Builds",association,null) as string;
        Require(association=="5.9" || !string.IsNullOrEmpty(custom),"V01","仅支持 UE 5.9。当前工程关联为 "+(association==""?"空":association)+"，请先用 5.9 迁移副本。");
        var dir=custom??hint;
        var manifest=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),@"Epic\UnrealEngineLauncher\LauncherInstalled.dat");
        if (string.IsNullOrWhiteSpace(dir) && File.Exists(manifest))
            foreach(var obj in Entries(Json.Deserialize<Obj>(File.ReadAllText(manifest)),"InstallationList"))
                if(Str(obj,"AppName")=="UE_5.9")dir=Str(obj,"InstallLocation");
        if (string.IsNullOrWhiteSpace(dir))dir=Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\EpicGames\Unreal Engine\5.9","InstalledDirectory",null) as string;
        Require(!string.IsNullOrWhiteSpace(dir),"V02","找不到 UE 5.9，请选择包含 Engine 的安装目录。");
        Engine=Path.GetFullPath(dir.Trim().Trim('"'));
        if(Directory.Exists(Path.Combine(Engine,"Engine")))Engine=Path.Combine(Engine,"Engine");
        foreach(var file in new[]{"Build/Build.version","Binaries/Win64/UnrealEditor.exe","Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll","Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"})
            Require(File.Exists(Path.Combine(Engine,file)),"V03","引擎目录错误或文件缺失，请验证安装。"+file);
        var ver=Json.Deserialize<Obj>(File.ReadAllText(Path.Combine(Engine,"Build/Build.version")));
        VersionUE=Str(ver,"MajorVersion")+"."+Str(ver,"MinorVersion")+"."+Str(ver,"PatchVersion");
        Require(VersionUE.StartsWith("5.9."),"V04","实际引擎版本为 "+VersionUE+"，需要 5.9。");
        Log("引擎  UE "+VersionUE+"   ·   Win64  /  Development");
    }

    /** 避免在编辑器或另一安装进程占用工程时写入。 */
    void CheckOpen()
    {
        using(var query=new ManagementObjectSearcher("SELECT CommandLine FROM Win32_Process WHERE Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'"))
        using(var list=query.Get())
            foreach(ManagementObject proc in list)
            {
                string line=Convert.ToString(proc["CommandLine"]).Replace('/','\\');
                Require(line.IndexOf(Path.GetFileName(Project),StringComparison.OrdinalIgnoreCase)<0 &&
                    !Regex.IsMatch(line,@"(?i)\s""?"+Regex.Escape(Name)+@"(""|\s|$)"),"P07","请关闭目标项目的虚幻编辑器后重试。");
            }
    }

    /** 只读检查并生成安装计划。
     * @param project .uproject 路径。 @param engine 可选引擎根目录。
     * @param names 勾选的组件名。 @param auto 是否从框架主菜单启动。
     */
    public void Prepare(string project,string engine,IEnumerable<string> names,bool auto)
    {
        Require(!string.IsNullOrWhiteSpace(project) && File.Exists(project) && Path.GetExtension(project).Equals(".uproject",StringComparison.OrdinalIgnoreCase),
            "P01","请选择存在的 .uproject 文件。");
        Project=Path.GetFullPath(project);
        Root=Path.GetDirectoryName(Project);
        Name=Path.GetFileNameWithoutExtension(Project);
        Require(Regex.IsMatch(Name,@"^[A-Za-z][A-Za-z0-9_]*$"),"P02","项目文件名需使用有效的 C++ 标识符。");
        Require(Directory.Exists(Local("Content")),"P06","缺少 Content 目录，请选择完整的 UE 项目。");
        CheckOpen();
        var source=Read(Rel(Project));
        Obj doc;
        try {doc=Json.Deserialize<Obj>(source);}
        catch(Exception){throw new InvalidDataException("[P03] 无法读取 .uproject JSON，请检查格式。");}
        Require(doc!=null && Str(doc,"FileVersion")=="3","P03","项目描述文件 FileVersion 不是 3。");
        FindEngine(Str(doc,"EngineAssociation"),engine);
        CheckCompiler();
        Selected.UnionWith(names);
        Selected.Add(Core);
        if(Selected.Contains(Hot))Selected.Add(Data);
        if(Selected.Contains(Quest)||Selected.Contains(Dialogue)||Selected.Contains(Interaction))Selected.Add(Events);
        Require(Selected.All(x=>Names.Contains(x)),"P08","存在未知组件。");
        Auto=auto && Selected.Contains(UI);
        Log("组件  "+string.Join(" · ",Names.Where(Selected.Contains)));
        if(Selected.Contains(Achievements))Log("成就默认使用本地记录。平台账号与成就定义沿用项目配置。");
        if(Selected.Contains(Hot))Log("热更新仅安装功能，不写入示例公钥或服务器地址。");
        var mods=Entries(doc,"Modules");
        var refs=Entries(doc,"Plugins");
        var deps=new HashSet<string>(Selected,StringComparer.OrdinalIgnoreCase);
        foreach(string plugin in Selected)
        {
            var prefix="Plugins/"+plugin+"/";
            var descriptor=prefix+plugin+".uplugin";
            var item=Json.Deserialize<Obj>(Utf.GetString(Resources[descriptor]));
            foreach(var dep in Entries(item,"Plugins"))deps.Add(Str(dep,"Name"));
            foreach(var module in Entries(item,"Modules"))
            {
                string id=Str(module,"Name");
                Require(Resources.ContainsKey(prefix+"Source/"+id+"/"+id+".Build.cs"),"F03","缺少模块 "+id);
            }
        }
        var external=new List<string>{Local("Plugins"),Path.Combine(Engine,"Plugins")};
        if(doc.ContainsKey("AdditionalPluginDirectories"))
            foreach(string sub in (System.Collections.IList)doc["AdditionalPluginDirectories"])external.Add(Path.GetFullPath(Path.Combine(Root,sub)));
        var missing=new HashSet<string>(deps.Where(x=>!Selected.Contains(x)),StringComparer.OrdinalIgnoreCase);
        foreach(var dir in external.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            if(!Directory.Exists(dir))continue;
            foreach(var f in Descriptors(dir))
            {
                var id=Path.GetFileNameWithoutExtension(f);
                if (Selected.Contains(id))
                    Require(string.Equals(Path.GetFullPath(f),Local("Plugins/"+id+"/"+id+".uplugin"),StringComparison.OrdinalIgnoreCase),
                        "F07","检测到外部或重复插件 "+f+"。请使用独立工程，避免加载两份源码。");
                if(dir==external[1]) missing.Remove(id);
            }
        }
        Require(missing.Count==0,"V05","引擎缺少依赖 "+string.Join(", ",missing));
        foreach(var dep in deps)
        {
            var found=refs.Where(x=>string.Equals(Str(x,"Name"),dep,StringComparison.OrdinalIgnoreCase)).ToArray();
            Require(found.Length<=1,"P09","重复插件声明 "+dep);
            if(found.Length==0)refs.Add(new Obj{{"Name",dep},{"Enabled",true}});
            else
            {
                Require(!found[0].Keys.Any(k=>Regex.IsMatch(k,"(AllowList|DenyList|Whitelist|Blacklist)$",RegexOptions.IgnoreCase)),
                    "P10","插件存在平台或目标限制，请核对 "+dep);
                if(Str(found[0],"Enabled")!="True")Log("启用原来禁用的依赖  "+dep);
                found[0]["Enabled"]=true;
            }
        }
        doc["Plugins"]=refs;
        foreach(var pair in Resources)
        {
            var k=pair.Key;
            if(k.StartsWith("Defaults/"))continue;
            if(k.StartsWith("Plugins/"))
            {
                if(!Selected.Contains(k.Split('/')[1]))continue;
            }
            else if((k.Contains("/Framework/UI/")||k.Contains("/Framework/Input/"))&&!Selected.Contains(UI))continue;
            else if(k.EndsWith(".umap")&&!Auto)continue;
            Plan(k,pair.Value);
        }
        ConfigureModules(mods);
        if(mods.Count>0)doc["Modules"]=mods;
        if(Json.Serialize(doc)!=Json.Serialize(Json.Deserialize<Obj>(source)))
            PlanText(Rel(Project),Pretty(Json.Serialize(doc)));
        ConfigureIni();
        var longest=Changes.Keys.OrderByDescending(p=>p.Length).FirstOrDefault();
        if(longest!=null)Require(Local(longest).Length<255,"F08","目标路径过长，请将项目移到更短的目录。");
        var drive=new DriveInfo(Path.GetPathRoot(Root));
        if(drive.IsReady && drive.DriveType==DriveType.Fixed)
        {
            long bytes=Changes.Sum(kv=>(long)kv.Value.Length+(Before[kv.Key]?.Length??0));
            Require(drive.AvailableFreeSpace>bytes+64L*1024*1024,"F13","项目磁盘剩余空间不足，无法写入备份和安装文件。");
            if(drive.AvailableFreeSpace<5L*1024*1024*1024)Log("提醒  项目磁盘剩余不足 5 GB，首次编译可能需要更多空间。");
        }
        Log("计划  "+Changes.Count+" 个文件变更。保留未勾选的已安装组件。");
        foreach(var path in Changes.Keys.Where(p=>!p.StartsWith("Plugins/")&&!p.StartsWith("Content/")))Log("  + "+path);
    }

    /** @param dir 插件搜索目录。只扫描到插件根，跳过编译产物。 */
    static IEnumerable<string> Descriptors(string dir)
    {
        var files=Directory.GetFiles(dir,"*.uplugin");
        if(files.Length>0){foreach(var f in files)yield return f;yield break;}
        foreach(var sub in Directory.GetDirectories(dir))
        {
            if(File.GetAttributes(sub).HasFlag(FileAttributes.ReparsePoint) ||
                Regex.IsMatch(Path.GetFileName(sub),"^(Intermediate|Binaries|Saved|Content|Source|\\.git)$",RegexOptions.IgnoreCase))continue;
            foreach(var f in Descriptors(sub))yield return f;
        }
    }
    static string Pretty(string json)
    {
        int depth=0;
        var result=new StringBuilder();
        bool quoted=false;
        for(int i=0;i<json.Length;i++)
        {
            char c=json[i];
            if(quoted && c=='\\'){result.Append(c).Append(json[++i]);continue;}
            if(c=='"')quoted=!quoted;
            if(!quoted && (c=='}'||c==']'))result.AppendLine().Append(' ',2*--depth);
            result.Append(c);
            if(quoted)continue;
            if(c==':')result.Append(' ');
            if(c=='{'||c=='[')depth++;
            if(c=='{'||c=='['||c==',')result.AppendLine().Append(' ',2*depth);
        }
        return result.AppendLine().ToString();
    }
}
