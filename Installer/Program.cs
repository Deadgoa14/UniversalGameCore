using System;
using System.IO;
using System.Collections.Generic;
using System.Text;
using System.Text.RegularExpressions;
using System.Linq;
using System.Windows;

internal static class Program
{
    /** @param text 状态记录。 @param project 当前工程路径，导出时替换为标记。 */
    internal static string Redact(string text,string project)
    {
        try
        {
            string root=Path.GetDirectoryName(project);
            if(!string.IsNullOrWhiteSpace(root)) text=Regex.Replace(text,Regex.Escape(root).Replace(@"\\",@"[\\/]"),"<Project>",RegexOptions.IgnoreCase);
        }
        catch(ArgumentException){}
        text=Regex.Replace(text,@"(?i)[a-z]:[\\/]Users[\\/][^\\/\r\n]+","<User>");
        return Regex.Replace(text,@"(?im)^.*(password|securitytoken|access_token|authorization:|api[_-]?key|bearer |private key|ghp_|github_pat_).*$","[redacted]");
    }
    /** @param e 可供用户反馈的错误，不收集堆栈或完整配置。 */
    internal static string Error(Exception e)
    {
        if(e.Message.StartsWith("["))return e.Message;
        string code=e is UnauthorizedAccessException?"F10 权限不足":e is IOException?"F11 文件访问失败":e is InvalidDataException?"F12 安装包异常":"X01 异常";
        return "["+code+"] "+e.Message;
    }

    /** @param args 无参数进入图形界面。命令行模式需显式指定检查或安装。 */
    [STAThread]
    public static int Main(string[] args)
    {
        bool cli=args.Length>0&&(args[0]=="--check"||args[0]=="--install");
        var lines=new List<string>{"Universal Game Installer "+Setup.Version,"Windows "+Environment.OSVersion.Version};
        string project="";
        try
        {
            if(!cli)
            {
                var app=new Application();
                app.Run(new Wizard(args).Window);
                return 0;
            }
            Setup.Require(args.Length>=2,"P01","需要 .uproject 路径");
            project=Path.GetFullPath(args[1]);
            string get(string name)=>args.FirstOrDefault(x=>x.StartsWith(name+"="))?.Substring(name.Length+1);
            var components=get("--components")??Setup.Core;
            var setup=new Setup(s=>{lock(lines)lines.Add(s);});
            setup.Mapping=get("--imc");
            setup.Prepare(project,get("--engine"),components=="all"?Setup.Names:components.Split(','),args.Contains("--menu"));
            if(args[0]=="--install")setup.Commit();
            else lines.Add("检查通过，未修改工程。");
            return 0;
        }
        catch(Exception ex)
        {
            lines.Add(Error(ex));
            if(!cli)MessageBox.Show(Error(ex),"Universal Game Installer");
            return 1;
        }
        finally
        {
            if(cli)
            {
                var path=Path.Combine(Path.GetTempPath(),"UniversalGameInstaller-"+System.Diagnostics.Process.GetCurrentProcess().Id+".log");
                File.WriteAllText(path,Redact(string.Join(Environment.NewLine,lines),project),Encoding.UTF8);
            }
        }
    }
}
