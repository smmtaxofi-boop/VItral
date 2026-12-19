using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Windows.Forms;
using Microsoft.Win32;
[assembly: AssemblyTitle("Vitral")]
[assembly: AssemblyProduct("Vitral")]
class Setup {
    static string Folder(Environment.SpecialFolder f) { return Environment.GetFolderPath(f); }
    static string root = Path.Combine(Folder(Environment.SpecialFolder.LocalApplicationData), @"Programs\Vitral");
    static string exe = Path.Combine(root,"Vitral.exe");
    const string key = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitral";
    static string[] links = {
        Path.Combine(Folder(Environment.SpecialFolder.DesktopDirectory),"Vitral.lnk"),
        Path.Combine(Folder(Environment.SpecialFolder.Programs),"Vitral.lnk")
    };
    static bool Ask(string question) {
        return MessageBox.Show(question,"Vitral",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes;
    }
    [STAThread]
    static int Main(string[] args) {
        try {
            Application.EnableVisualStyles();
#if REMOVE
            if (!Ask("¿Desinstalar Vitral? Se conservarán tus proyectos y preferencias.")) return 0;
            if (Process.GetProcessesByName("Vitral").Length>0) throw new Exception("Cierra Vitral primero.");
            using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("files"))) {
                string name;
                while((name=reader.ReadLine())!=null) {
                    string path=Path.Combine(root,name);
                    if(File.Exists(path)) File.Delete(path);
                }
            }
            foreach(string link in links) File.Delete(link);
            Registry.CurrentUser.DeleteSubKeyTree(key,false);
            MessageBox.Show("Vitral se desinstaló.","Vitral");
            Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"cmd.exe"),
                "/d /c timeout /t 2 /nobreak >nul & del /q Desinstalar.exe") {
                    WorkingDirectory=root, UseShellExecute=false, CreateNoWindow=true });
#else
            bool test=args.Length==2 && args[0]=="--extract";
            if (!test && !Ask("¿Instalar Vitral en "+root+" y crear accesos en Inicio y el escritorio?")) return 0;
            if (!test && Process.GetProcessesByName("Vitral").Length>0) throw new Exception("Cierra Vitral primero.");
            string dest=test ? Path.GetFullPath(args[1]) : root;
            if(Directory.Exists(dest) && !File.Exists(Path.Combine(dest,"Desinstalar.exe")))
                throw new Exception("La carpeta ya existe. Elige una carpeta vacía nueva: "+dest);
            string stage=dest+"-"+Guid.NewGuid().ToString("N");
            using(var form=new Form { Text="Instalando Vitral", Width=380, Height=95, ControlBox=false,
                StartPosition=FormStartPosition.CenterScreen, Icon=System.Drawing.Icon.ExtractAssociatedIcon(Application.ExecutablePath) })
            using(var zip=new ZipArchive(Assembly.GetExecutingAssembly().GetManifestResourceStream("payload"))) {
                var bar=new ProgressBar { Dock=DockStyle.Fill,Maximum=zip.Entries.Count };
                form.Controls.Add(bar);
                if(!test) form.Show();
                foreach(var e in zip.Entries) {
                    string file=Path.Combine(stage,e.FullName);
                    Directory.CreateDirectory(Path.GetDirectoryName(file));
                    e.ExtractToFile(file);
                    bar.Value++;
                    Application.DoEvents();
                }
                if(!Directory.Exists(dest)) Directory.Move(stage,dest);
                else {
                    foreach(var e in zip.Entries) {
                        string output=Path.Combine(dest,e.FullName);
                        Directory.CreateDirectory(Path.GetDirectoryName(output));
                        File.Copy(Path.Combine(stage,e.FullName),output,true);
                    }
                    Directory.Delete(stage,true);
                }
            }
            if(test) return 0;
            dynamic shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
            foreach(string path in links) {
                dynamic link=shell.CreateShortcut(path);
                link.TargetPath=exe;
                link.WorkingDirectory=root;
                link.IconLocation=exe+",0";
                link.Save();
            }
            using(var entry=Registry.CurrentUser.CreateSubKey(key)) {
                entry.SetValue("DisplayName","Vitral");
                entry.SetValue("DisplayIcon",exe);
                entry.SetValue("InstallLocation",root);
                entry.SetValue("UninstallString","\""+Path.Combine(root,"Desinstalar.exe")+"\"");
            }
            if(Ask("Vitral se instaló. ¿Abrir ahora?"))
                Process.Start(new ProcessStartInfo(exe){ WorkingDirectory=root });
#endif
            return 0;
        } catch(Exception e) {
            if(args.Length==0) MessageBox.Show(e.Message,"Vitral",MessageBoxButtons.OK,MessageBoxIcon.Error);
            else Console.Error.WriteLine(e);
            return 1;
        }
    }
}
