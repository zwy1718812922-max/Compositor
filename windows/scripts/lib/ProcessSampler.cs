using System;
using System.IO;
using System.Diagnostics;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;
public class ProcessSampler {
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct Entry { public uint size,usage,pid; public IntPtr heap;public uint module,threads,parent;public int priority;public uint flags;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string name; }
 [DllImport("kernel32.dll")] static extern IntPtr CreateToolhelp32Snapshot(uint flags,uint pid);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode)] static extern bool Process32FirstW(IntPtr h,ref Entry e);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode)] static extern bool Process32NextW(IntPtr h,ref Entry e);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
 public static void Main(string[] args) {
  int root=int.Parse(args[0]);string phasePath=args[1];
  using(var output=new StreamWriter(args[2],false)){output.AutoFlush=true;
   while(true){string phase;try{using(var file=new FileStream(phasePath,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))using(var reader=new StreamReader(file)){phase=reader.ReadToEnd().Trim();}}catch{phase="waiting";}if(phase=="STOP")break;
    var parents=new Dictionary<int,int>();var snapshot=CreateToolhelp32Snapshot(2,0);var entry=new Entry();entry.size=(uint)Marshal.SizeOf(entry);
    try{if(Process32FirstW(snapshot,ref entry))do{parents[(int)entry.pid]=(int)entry.parent;}while(Process32NextW(snapshot,ref entry));}finally{CloseHandle(snapshot);}
    var ids=new HashSet<int>();ids.Add(root);bool changed=true;while(changed){changed=false;foreach(var pair in parents)if(ids.Contains(pair.Value)&&ids.Add(pair.Key))changed=true;}
    long working=0,priv=0;var details=new List<string>();foreach(int id in ids)try{using(var p=Process.GetProcessById(id)){working+=p.WorkingSet64;priv+=p.PrivateMemorySize64;details.Add("{\"pid\":"+id+",\"workingSet\":"+p.WorkingSet64+",\"privateBytes\":"+p.PrivateMemorySize64+",\"lifetimePeakWorkingSet\":"+p.PeakWorkingSet64+"}");}}catch{}
    long utc=(long)(DateTime.UtcNow-new DateTime(1970,1,1)).TotalMilliseconds;
    output.WriteLine("{\"utcMs\":"+utc+",\"phase\":\""+phase.Replace("\\","\\\\").Replace("\"","\\\"")+"\",\"workingSet\":"+working+",\"privateBytes\":"+priv+",\"processes\":["+string.Join(",",details.ToArray())+"]}");Thread.Sleep(100);
   }
  }
 }
}
