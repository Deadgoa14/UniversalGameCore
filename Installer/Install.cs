using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Diagnostics;
using System.Collections.Generic;
using System.Text.RegularExpressions;

internal sealed partial class Setup
{
    /** 临时文件放在目标的同一目录，确保原子提交。
     * @param path 目标路径。 @param data 完整内容。 @param exists 原文件是否存在。
     */
    static void WriteAtomic(string path,byte[] data,bool exists)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        var temp=Path.Combine(Path.GetDirectoryName(path),Path.GetRandomFileName());
        try
        {
            File.WriteAllBytes(temp,data);
            if(exists)File.Replace(temp,path,null);
            else File.Move(temp,path);
        }
        finally{if(File.Exists(temp))File.Delete(temp);}
    }

    /** 安装失败时逆序恢复；跳过用户在安装中途改动的文件。
     * @param written 已成功提交的相对路径。
     */
    void Rollback(List<string> written)
    {
        var failed=new List<string>();
        written.Reverse();
        foreach(var key in written)
        {
            try
            {
                var f=Local(key);
                if(!File.Exists(f)||!File.ReadAllBytes(f).SequenceEqual(Changes[key])){failed.Add(key);continue;}
                if(Before[key]==null)File.Delete(f);
                else WriteAtomic(f,Before[key],true);
            }
            catch{failed.Add(key);}
        }
        Require(failed.Count==0,"R01","文件被锁定或已再次修改，请按备份清单还原 "+string.Join(", ",failed));
        Log("已回滚安装器的文件改动。保留备份及 UE 构建缓存。");
    }

    /** 锁定工程，备份原件，提交后用 UBT 编译，失败时撤销改动。 */
    public void Commit()
    {
        CheckOpen();
        var home=Local("Saved/UniversalGameInstaller");
        Directory.CreateDirectory(home);
        using(var handle=new FileStream(Local("Saved/UniversalGameInstaller/install.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None))
        {
            Backup=Path.Combine(home,DateTime.Now.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,6));
            Directory.CreateDirectory(Backup);
            Log("备份  Saved/UniversalGameInstaller/"+Path.GetFileName(Backup));
            var written=new List<string>();
            try
            {
                var manifest=new List<string>();
                foreach(var key in Changes.Keys)
                {
                    if(Before[key]==null){manifest.Add("NEW  "+key);continue;}
                    string copy=Path.Combine("original",key);
                    // 深层工程中缩短备份名称，清单记录原路径与备份的对应关系。
                    if(Path.Combine(Backup,copy).Length>=240)
                        copy=Path.Combine("original","file-"+manifest.Count+".bak");
                    WriteAtomic(Path.Combine(Backup,copy),Before[key],false);
                    manifest.Add("EDIT "+key+"  <-  "+copy);
                }
                File.WriteAllLines(Path.Combine(Backup,"changes.txt"),manifest,Encoding.UTF8);
                foreach(var pair in Changes)
                {
                    var file=Local(pair.Key);
                    var old=Before[pair.Key];
                    Require(old==null?!File.Exists(file):File.Exists(file)&&File.ReadAllBytes(file).SequenceEqual(old),
                        "F09","文件在检查后发生变化 "+pair.Key);
                    WriteAtomic(file,pair.Value,old!=null);
                    written.Add(pair.Key);
                }
                Log("正在编译 "+Target+"，首次构建可能需要数分钟…");
                Build();
                Log("安装完成  ·  可以打开 "+Path.GetFileName(Project));
            }
            catch(Exception ex)
            {
                Log("失败  "+ex.Message);
                Rollback(written);
                throw;
            }
        }
    }

    /** 直接调用引擎自带的 .NET 和 UBT，记录完整构建日志到本地备份目录。 */
    void Build()
    {
        var info=new ProcessStartInfo
        {
            FileName=Path.Combine(Engine,@"Binaries\ThirdParty\DotNet\10.0\win-x64\dotnet.exe"),
            Arguments="\""+Path.Combine(Engine,@"Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll")+"\" "+Target+
                " Win64 Development -Project=\""+Project+"\" -WaitMutex -NoHotReloadFromIDE -gather",
            WorkingDirectory=Engine,UseShellExecute=false,CreateNoWindow=true,
            RedirectStandardOutput=true,RedirectStandardError=true,StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8
        };
        if(!string.IsNullOrWhiteSpace(Sdk))info.EnvironmentVariables["UE_SDKS_ROOT"]=Sdk;
        using(var proc=new Process{StartInfo=info})
        using(var writer=new StreamWriter(Path.Combine(Backup,"build.log"),false,Encoding.UTF8))
        {
            writer.AutoFlush=true;
            bool logError=false;
            var errors=new List<string>();
            DataReceivedEventHandler line=(sender,args)=>{
                var msg=args.Data;
                if(string.IsNullOrEmpty(msg))return;
                lock(writer)
                {
                    if(!logError)
                    {
                        try {writer.WriteLine(msg);}
                        catch(IOException){logError=true;Log("磁盘日志写入失败，请检查空间。");}
                    }
                    if(Regex.IsMatch(msg,@"(?i)(error|fatal|failed|exception|not found|cannot|banned|unable|错误|失败|缺少|找不到)") && errors.Count<8)errors.Add(msg);
                    if(Regex.IsMatch(msg,@"^\[\d+/\d+\]|^Using Visual Studio|^Result:"))Log(msg);
                }
            };
            proc.OutputDataReceived+=line;
            proc.ErrorDataReceived+=line;
            proc.Start();
            proc.BeginOutputReadLine();proc.BeginErrorReadLine();
            proc.WaitForExit();
            if(proc.ExitCode!=0)
            {
                foreach(var err in errors)Log(err);
                var reason=string.Join(" ",errors);
                if(Regex.IsMatch(reason,"(?i)toolchain|Visual Studio|Windows SDK|MSVC|compiler version"))
                    throw new Exception("[B02] 工具链不兼容。建议使用 MSVC 14.50.35723 或更新的 14.50 补丁版及 Windows SDK 22621 或更新版。");
                throw new Exception("[B01] UBT 编译失败，退出码 "+proc.ExitCode+"。请检查首条错误及备份目录中的 build.log。");
            }
        }
        foreach(var n in Selected)
        {
            var path=Local("Plugins/"+n+"/Binaries/Win64/UnrealEditor-"+n+".dll");
            Require(File.Exists(path)&&new FileInfo(path).Length>0,"B03","未生成编辑器模块 "+n+"，检查目标的插件限制。");
        }
    }
}
