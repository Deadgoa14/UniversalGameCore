using System;
using System.IO;
using System.Diagnostics;
using System.Collections.Generic;
using System.Linq;
using Microsoft.Win32;

internal sealed partial class Setup
{
    /** 预检 Win64 的 MSVC 与 Windows SDK。精确构建条件交给 UBT 最终判断。 */
    void CheckCompiler()
    {
        if(string.IsNullOrWhiteSpace(Sdk))Sdk=Environment.GetEnvironmentVariable("UE_SDKS_ROOT");
        var dirs=new List<string>();
        if(!string.IsNullOrWhiteSpace(Sdk))
        {
            Sdk=Path.GetFullPath(Sdk.Trim().Trim('"'));
            Require(Directory.Exists(Path.Combine(Sdk,"HostWin64")),"B04","AutoSDK 路径无效，请选择包含 HostWin64 的上级目录。");
            foreach(var vs in new[]{"VS2022","VS2026"})dirs.Add(Path.Combine(Sdk,"HostWin64/Win64",vs));
        }
        var vswhere=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),@"Microsoft Visual Studio\Installer\vswhere.exe");
        if(File.Exists(vswhere))
        {
            var info=new ProcessStartInfo(vswhere,"-all -products * -property installationPath -utf8"){
                UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,StandardOutputEncoding=System.Text.Encoding.UTF8};
            using(var p=Process.Start(info))
            {
                string path;
                while((path=p.StandardOutput.ReadLine())!=null)
                    if(!string.IsNullOrWhiteSpace(path))dirs.Add(Path.Combine(path,@"VC\Tools\MSVC"));
                p.WaitForExit();
            }
        }
        var versions=new List<System.Version>();
        foreach(var root in dirs.Where(Directory.Exists))
            foreach(var folder in Directory.GetDirectories(root))
            {
                var tool=Path.Combine(folder,"bin/Hostx64/x64/cl.exe");
                if(!File.Exists(tool))continue;
                var ver=FileVersionInfo.GetVersionInfo(tool);
                var version=new System.Version(14,ver.FileMinorPart,ver.FileBuildPart);
                Log("检测到 MSVC "+version);
                if(!File.Exists(Path.Combine(folder,"lib/x64/delayimp.lib"))||!File.Exists(Path.Combine(folder,"include/vector")))continue;
                if(version.Minor==38 || (version.Minor==44&&version.Build>=35211) ||
                   (version.Minor==50&&version.Build>=35723) || version.Minor>51)versions.Add(version);
            }
        Require(versions.Count>0,"B02","缺少兼容的 MSVC x64 工具。UE 5.9.0 禁用 14.51。请用 Visual Studio Installer 安装 v14.50 最新补丁或 v14.44.35211 及以上的 14.44 版本。");
        var kits=Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows Kits\Installed Roots","KitsRoot10",null) as string;
        if(string.IsNullOrEmpty(kits))kits=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),@"Windows Kits\10");
        string include=Path.Combine(kits,"Include");
        var sdk=Directory.Exists(include)?Directory.GetDirectories(include).Select(d=>new DirectoryInfo(d).Name)
            .Where(v=>VersionCheck(v) && File.Exists(Path.Combine(include,v,"um/Windows.h")) &&
                File.Exists(Path.Combine(kits,"Lib",v,"um/x64/kernel32.lib"))).OrderByDescending(v=>v).FirstOrDefault():null;
        Require(sdk!=null || (!string.IsNullOrEmpty(Sdk) && Directory.Exists(Path.Combine(Sdk,"HostWin64/Win64/Windows Kits"))),
            "B05","缺少 Windows SDK。请安装 10.0.22621.0 或更高的兼容版本。");
        Log("Windows SDK  "+(sdk??"AutoSDK"));
    }
    static bool VersionCheck(string text)
    {
        System.Version v;
        return System.Version.TryParse(text,out v)&&v>=new System.Version(10,0,22621,0);
    }
}
