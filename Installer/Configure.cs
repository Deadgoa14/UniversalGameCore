using System;
using System.Linq;
using System.IO;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using Obj=System.Collections.Generic.Dictionary<string,object>;

internal sealed partial class Setup
{
    /** 为纯蓝图项目生成小型 C++ 宿主，已有项目只追加主模块缺少的依赖。
     * @param mods 项目原有模块及加载阶段。
     */
    void ConfigureModules(List<Obj> mods)
    {
        var runtime=mods.Where(x=>Str(x,"Type")=="Runtime").Select(x=>Str(x,"Name")).ToList();
        var required=Names.Where(Selected.Contains).ToList();
        if(mods.Count==0)
        {
            Require(!Directory.Exists(Local("Source"))||Directory.GetFiles(Local("Source"),"*",SearchOption.AllDirectories).Length==0,
                "C01","项目没有声明模块，但 Source 非空。请先修复项目描述。");
            Module=Name;
            Target=Name+"Editor";
            Log("蓝图项目  生成最小 C++ 宿主，不修改现有蓝图。");
            mods.Add(new Obj{{"Name",Module},{"Type","Runtime"},{"LoadingPhase","Default"}});
            foreach(var suffix in new[]{"","Editor"})
                PlanText("Source/"+Name+suffix+".Target.cs",
                    "using UnrealBuildTool;\r\npublic class "+Name+suffix+"Target : TargetRules\r\n{\r\n"+
                    "    public "+Name+suffix+"Target(TargetInfo target) : base(target)\r\n    {\r\n"+
                    "        Type = TargetType."+(suffix==""?"Game":"Editor")+";\r\n"+
                    "        DefaultBuildSettings = BuildSettingsVersion.Latest;\r\n"+
                    "        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;\r\n"+
                    "        ExtraModuleNames.Add(\""+Module+"\");\r\n    }\r\n}\r\n");
            PlanText("Source/"+Name+"/"+Name+".cpp","#include \"Modules/ModuleManager.h\"\r\n"+
                "IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, "+Name+", \""+Name+"\");\r\n");
            PlanText("Source/"+Name+"/"+Name+".Build.cs","using UnrealBuildTool;\r\npublic class "+Name+" : ModuleRules\r\n{\r\n"+
                "    public "+Name+"(ReadOnlyTargetRules target) : base(target)\r\n    {\r\n"+
                "        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;\r\n"+
                "        PublicDependencyModuleNames.AddRange(new[] { \"Core\", \"CoreUObject\", \"Engine\", \""+
                string.Join("\", \"",required)+"\" });\r\n    }\r\n}\r\n");
            return;
        }
        Module=runtime.FirstOrDefault(m=>m==Name)??(runtime.Count==1?runtime[0]:null);
        Require(Module!=null && Regex.IsMatch(Module,@"^[A-Za-z][A-Za-z0-9_]*$"),"C02","无法唯一识别主 Runtime 模块，未修改 Build.cs。");
        var src=Local("Source");
        Require(Directory.Exists(src),"C03","缺少项目 Source 源码。");
        var targets=Directory.GetFiles(src,"*Editor.Target.cs");
        string preferred=Path.Combine(src,Name+"Editor.Target.cs");
        Require(File.Exists(preferred)||targets.Length==1,"C04","缺失或存在多个 Editor.Target.cs，无法确定编译目标。");
        Target=Path.GetFileName(File.Exists(preferred)?preferred:targets[0]).Split('.')[0];
        Require(Regex.IsMatch(Target,@"^[A-Za-z][A-Za-z0-9_]*Editor$"),"C04","编辑器目标名称不受支持。");
        var rules=Directory.GetFiles(src,Module+".Build.cs",SearchOption.AllDirectories);
        Require(rules.Length==1,"C05","找不到唯一的 "+Module+".Build.cs");
        string path=Rel(rules[0]), code=Read(path);
        // 用等长空格遮住字符串和注释，避免在注释、类体或其他函数中插入代码。
        var mask=Regex.Replace(code,@"(?s)/\*.*?\*/|//[^\r\n]*|@""(?:""""|[^""])*""|""(?:\\.|[^""\\])*""|'(?:\\.|[^'\\])*'",m=>new string(' ',m.Length));
        var ctor=Regex.Matches(mask,@"\bpublic\s+"+Regex.Escape(Module)+@"\s*\(\s*ReadOnlyTargetRules\s+\w+\s*\)\s*:\s*base\s*\(\s*\w+\s*\)\s*\{");
        Require(ctor.Count==1,"C06","无法安全合并 "+path+" 的模块构造函数，未改动源码。");
        int start=ctor[0].Index+ctor[0].Length;
        int end=start,depth=1;
        for(;end<mask.Length && depth>0;end++)
        {
            if(mask[end]=='{')depth++;
            if(mask[end]=='}')depth--;
        }
        Require(depth==0,"C06","模块构造函数括号不完整 "+path);
        var body=Regex.Replace(code.Substring(start,end-start),@"(?s)/\*.*?\*/|//[^\r\n]*","");
        required.RemoveAll(m=>Regex.IsMatch(body,@"(?:Public|Private)DependencyModuleNames\s*\.\s*Add(?:Range)?\s*\([^;]*"""+Regex.Escape(m)+@"""[^;]*\)"));
        if(required.Count==0)return;
        var nl=code.Contains("\r\n")?"\r\n":"\n";
        PlanText(path,code.Insert(start,nl+"        // UniversalGameCore installer"+nl+
            "        PublicDependencyModuleNames.AddRange(new[] { \""+string.Join("\", \"",required)+"\" });"+nl));
    }

    /** 按节和键合并，保留注释、其他节、重复数组和原有换行。 */
    sealed class Ini
    {
        readonly string nl;
        readonly List<string> lines;
        readonly string file;
        readonly Setup setup;
        bool changed;
        public Ini(Setup s,string path)
        {
            file="Config/"+path+".ini";setup=s;
            var text=s.Read(file);
            nl=text.Contains("\n")&&!text.Contains("\r\n")?"\n":"\r\n";
            lines=Regex.Split(text,@"\r?\n").ToList();
            if(lines.Last()=="")lines.RemoveAt(lines.Count-1);
        }
        /** @param section 目标节名。 @param key 属性或数组名。 */
        List<int> Find(string section,string key,out int end)
        {
            var hits=new List<int>(); bool here=false; end=-1;
            for(int i=0;i<lines.Count;i++)
            {
                string line=lines[i].Trim();
                if(line.StartsWith("["))here=line.Equals("["+section+"]",StringComparison.OrdinalIgnoreCase);
                if(!here)continue;
                end=i+1;
                int split=line.IndexOf('=');
                if(split>0 && line.Substring(0,split).Trim().Equals(key,StringComparison.OrdinalIgnoreCase))hits.Add(i);
            }
            return hits;
        }
        string Value(int i)=>lines[i].Substring(lines[i].IndexOf('=')+1).Trim().Trim('"');
        public string Get(string section,string key)
        {
            int end;var hits=Find(section,key,out end);
            return hits.Count==0?"":Value(hits.Last());
        }
        /** @param section 节名。 @param key 属性名。 @param value 目标值。
         * @param allowed 可以替换的引擎默认值。未传入时保留项目自定义值。
         */
        public void Put(string section,string key,string value,params string[] allowed)
        {
            int end;var hits=Find(section,key,out end);
            if(!key.StartsWith("+") && hits.Count>1)throw new InvalidDataException("[I04] 配置项重复 "+file+" / "+key);
            if(hits.Any(i=>Value(i).Equals(value,StringComparison.OrdinalIgnoreCase)))return;
            if(key.StartsWith("+"))
            {
                if(key=="+GameTargetsSettings" && hits.Any(i=>Value(i).IndexOf("Name=\"UGCore\"",StringComparison.OrdinalIgnoreCase)>=0))
                    throw new InvalidDataException("[I03] 已有同名 UGCore 本地化目标，未覆盖。");
            }
            else if(hits.Count>0)
            {
                string old=Value(hits.Last());
                if(allowed.Length==0 && old!="" && old!="None"){setup.Log("沿用项目设置  "+key);return;}
                Require(hits.Count==1 && (old==""||old=="None"||allowed.Contains(old,StringComparer.OrdinalIgnoreCase)),
                    "I01",file+" 中 "+key+" 已自定义，请先确认兼容性。未覆盖原值。");
                lines[hits.Last()]=key+"="+value;
                changed=true;
                return;
            }
            if(end<0)
            {
                if(lines.Count>0 && lines.Last()!="")lines.Add("");
                lines.Add("["+section+"]");end=lines.Count;
            }
            while(end>0 && lines[end-1].Trim()=="")--end;
            lines.Insert(end,key+"="+value);changed=true;
        }
        public void Save(){if(changed)setup.PlanText(file,string.Join(nl,lines)+nl);}
    }

    /** 写入宿主所需的输入、音频、翻译、打包和菜单配置，不复制示例角色或游戏模式。 */
    void ConfigureIni()
    {
        var game=new Ini(this,"DefaultGame");
        var engine=new Ini(this,"DefaultEngine");
        var input=new Ini(this,"DefaultInput");
        var editor=new Ini(this,"DefaultEditor");
        const string core="/Script/UniversalGameCore.UGCDeveloperSettings",ui="/Script/UniversalGameUI.UGCUISettings",
            pack="/Script/UnrealEd.ProjectPackagingSettings",maps="/Script/EngineSettings.GameMapsSettings",
            settings="/Script/Engine.InputSettings", enhanced="/Script/EnhancedInput.EnhancedInputDeveloperSettings";
        input.Put(settings,"DefaultPlayerInputClass","/Script/EnhancedInput.EnhancedPlayerInput","/Script/Engine.PlayerInput");
        input.Put(settings,"DefaultInputComponentClass","/Script/EnhancedInput.EnhancedInputComponent","/Script/Engine.InputComponent");
        input.Put(enhanced,"bEnableUserSettings","True","False","0","1");
        input.Put(enhanced,"UserSettingsClass","/Script/UniversalGameCore.UGCInputUserSettings","/Script/EnhancedInput.EnhancedInputUserSettings");
        foreach(var key in new[]{"UIStrings","UserMix","MasterClass","MusicClass","EffectsClass","SFXPreview"})
            game.Put(core,key,Default(key));
        game.Put("Internationalization","+LocalizationPaths","%GAMEDIR%Content/Localization/UGCore");
        game.Put(pack,"+DirectoriesToAlwaysCook","(Path=\"/Game/UniversalGameStarter/Framework\")");
        game.Put(pack,"+DirectoriesToAlwaysCook","(Path=\"/Game/UniversalGameStarter/Audio\")");
        game.Put(pack,"+CulturesToStage","en");
        game.Put(pack,"+CulturesToStage","zh-Hans");
        if(!game.Get(pack,"InternationalizationPreset").Equals("All",StringComparison.OrdinalIgnoreCase))
            game.Put(pack,"InternationalizationPreset","EFIGSCJK","English","EFIGS","EFIGSCJK");
        editor.Put("/Script/Localization.LocalizationSettings","+GameTargetsSettings",Default("Target"));
        var start=engine.Get(maps,"GameDefaultMap");
        var menu=Default("MainMenu");
        if(start==menu)start=game.Get(core,"StartMap");
        if(start=="")start="/Engine/Maps/Entry.Entry";
        if(!start.Contains("."))start+="."+Path.GetFileName(start);
        game.Put(core,"StartMap",start);
        if(!string.IsNullOrWhiteSpace(Mapping))
        {
            string file=Path.GetFullPath(Mapping.Trim().Trim('"'));
            Require(file.StartsWith(Local("Content")+"\\",StringComparison.OrdinalIgnoreCase) && File.Exists(file)
                && file.EndsWith(".uasset",StringComparison.OrdinalIgnoreCase) && new FileInfo(file).Length<16777216 &&
                System.Text.Encoding.ASCII.GetString(File.ReadAllBytes(file)).Contains("InputMappingContext"),
                "I05","请从当前项目 Content 选择有效的 Input Mapping Context 资产。");
            string imc="/Game/"+Rel(file).Substring(8,Rel(file).Length-15)+"."+Path.GetFileNameWithoutExtension(file);
            game.Put(core,"GameplayContext",imc,imc);
            Log("游戏按键映射  "+imc);
        }
        else if(game.Get(core,"GameplayContext")=="")Log("未指定游戏按键映射。如需重绑定已有操作，可在高级选项选择游戏 IMC。");
        if(Selected.Contains(UI))
        {
            engine.Put("/Script/Engine.Engine","GameViewportClientClassName","/Script/CommonUI.CommonGameViewportClient","/Script/Engine.GameViewportClient");
            game.Put("/Script/CommonInput.CommonInputSettings","bEnableEnhancedInputSupport","True","False");
            game.Put("/Script/CommonInput.CommonInputSettings","InputData","/Script/UniversalGameUI.UGCInputData","/Script/CommonUI.CommonUIInputData");
            input.Put("/Script/CommonUI.CommonUIInputSettings","DefaultVirtualPointerClass","None");
            foreach(var key in new[]{"MenuContext","AcceptAction","CancelAction","Pages"})game.Put(ui,key,Default(key));
            if(Auto)
            {
                var actual=game.Get(core,"StartMap");
                var pkg=actual.Split('.')[0];
                Require((pkg.StartsWith("/Game/") && File.Exists(Local("Content/"+pkg.Substring(6)+".umap"))) ||
                    (pkg.StartsWith("/Engine/") && File.Exists(Path.Combine(Engine,"Content",pkg.Substring(8)+".umap"))),
                    "I02","开始地图不存在或不受支持，请检查 GameDefaultMap 和 StartMap。");
                Require(actual!=menu,"I02","开始地图不能与主菜单相同。");
                game.Put(core,"MainMenu",menu,menu);
                game.Put(ui,"bAutoStartUI","True","False");
                game.Put(pack,"+MapsToCook","(FilePath=\""+pkg+"\")");
                game.Put(pack,"+MapsToCook","(FilePath=\""+menu.Split('.')[0]+"\")");
                engine.Put(maps,"GameDefaultMap",menu,engine.Get(maps,"GameDefaultMap"));
                Log("从主菜单启动  →  "+actual+"。P / 手柄菜单键暂停。");
            }
            else Log("保留现有游戏入口。已配置 UI，自动挂载状态不变。");
        }
        game.Save();input.Save();engine.Save();editor.Save();
    }
}
