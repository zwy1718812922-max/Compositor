using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Text.RegularExpressions;

internal sealed class ExportSessions : IDisposable {
    const int MaxChunk=192*1024;const long MaxBytes=512L*1024*1024;
    sealed class Session {public string Path,Temp;public FileStream Stream;public int Width,Height,Next;public long Bytes;public bool Busy,Failed;public PNGStreamCheck Check;public byte[] Head=new byte[33],Tail=new byte[12];public DateTime Touched=DateTime.UtcNow;}
    readonly Dictionary<string,Session> sessions=new Dictionary<string,Session>(),completed=new Dictionary<string,Session>();readonly Queue<string> completionOrder=new Queue<string>();bool closed;
    static string Text(Dictionary<string,object> p,string key){object value;return p.TryGetValue(key,out value)?value as string:null;}
    static long Number(Dictionary<string,object> p,string key){object value;if(!p.TryGetValue(key,out value)||value==null||value is string||value is bool)throw new Exception("导出数值无效。");var n=Convert.ToDouble(value);if(Double.IsNaN(n)||Double.IsInfinity(n)||n!=Math.Floor(n)||n<0||n>Int64.MaxValue)throw new Exception("导出数值无效。");return (long)n;}
    Session Get(Dictionary<string,object> p){Session s;var id=Text(p,"sessionId");if(id==null||!sessions.TryGetValue(id,out s)||s.Busy)throw new Exception("导出会话不存在、已关闭或正在写入。");s.Touched=DateTime.UtcNow;return s;}
    public object Begin(string path,Dictionary<string,object> p){
        foreach(var pair in new List<KeyValuePair<string,Session>>(sessions))if(!pair.Value.Busy&&(DateTime.UtcNow-pair.Value.Touched).TotalMinutes>5)Abort(new Dictionary<string,object>{{"sessionId",pair.Key}});
        var width=Number(p,"width");var height=Number(p,"height");if(closed||sessions.Count>=4||width<1||height<1||width>16384||height>16384)throw new Exception("导出尺寸或会话数量无效。");
        path=System.IO.Path.GetFullPath(path);var directory=System.IO.Path.GetDirectoryName(path);int examined=0;foreach(var candidate in Directory.EnumerateFiles(directory,".compositor-export-*.tmp")){if(++examined>1000)break;var match=Regex.Match(System.IO.Path.GetFileName(candidate),@"\A\.compositor-export-(\d+)-[a-f0-9-]{32,36}\.tmp\z");if(!match.Success)continue;bool alive=true;try{using(var process=Process.GetProcessById(Int32.Parse(match.Groups[1].Value)))alive=!process.HasExited;}catch(ArgumentException){alive=false;}catch{}if(!alive&&File.GetLastWriteTimeUtc(candidate)<DateTime.UtcNow.AddMinutes(-10))try{File.Delete(candidate);}catch{}}
        var id=Guid.NewGuid().ToString("N");var temp=System.IO.Path.Combine(directory,".compositor-export-"+Process.GetCurrentProcess().Id+"-"+id+".tmp");
        var stream=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None,4096,true);sessions[id]=new Session{Path=path,Temp=temp,Stream=stream,Width=(int)width,Height=(int)height,Check=new PNGStreamCheck((int)width,(int)height)};return new {sessionId=id,maxChunkBytes=MaxChunk};
    }
    public async Task<object> Write(Dictionary<string,object> p){
        var s=Get(p);var text=Text(p,"data");if(Number(p,"sequence")!=s.Next||String.IsNullOrEmpty(text)||text.Length>MaxChunk*4/3)throw new Exception("导出块序号或编码无效。");var bytes=Convert.FromBase64String(text);if(bytes.Length<1||bytes.Length>MaxChunk||s.Bytes+bytes.Length>MaxBytes)throw new Exception("导出文件超过配额。");s.Busy=true;
        try{s.Check.Write(bytes);await s.Stream.WriteAsync(bytes,0,bytes.Length);for(int i=0;i<bytes.Length;i++){if(s.Bytes+i<33)s.Head[(int)(s.Bytes+i)]=bytes[i];s.Tail[(int)((s.Bytes+i)%12)]=bytes[i];}s.Bytes+=bytes.Length;s.Next++;return new {sequence=s.Next,bytes=s.Bytes};}catch{s.Failed=true;throw;}finally{s.Busy=false;}
    }
    static uint Big(byte[] b,int at){return ((uint)b[at]<<24)|((uint)b[at+1]<<16)|((uint)b[at+2]<<8)|b[at+3];}
    public async Task<object> Commit(Dictionary<string,object> p){
        Session previous;var previousId=Text(p,"sessionId");if(previousId!=null&&completed.TryGetValue(previousId,out previous)){if(Number(p,"sequence")!=previous.Next||Number(p,"bytes")!=previous.Bytes)throw new Exception("导出完成参数不匹配。");return previous.Path;}
        var s=Get(p);var signature=new byte[]{137,80,78,71,13,10,26,10};var end=new byte[]{0,0,0,0,73,69,78,68,174,66,96,130};
        if(s.Failed||s.Bytes<45||Number(p,"sequence")!=s.Next||Number(p,"bytes")!=s.Bytes||Big(s.Head,8)!=13||Encoding.ASCII.GetString(s.Head,12,4)!="IHDR"||Big(s.Head,16)!=s.Width||Big(s.Head,20)!=s.Height)throw new Exception("PNG 数据不完整或尺寸不匹配。");
        for(int i=0;i<8;i++)if(s.Head[i]!=signature[i])throw new Exception("PNG 文件头无效。");for(int i=0;i<12;i++)if(s.Tail[(int)((s.Bytes+i)%12)]!=end[i])throw new Exception("PNG 文件尾无效。");s.Busy=true;
        try{s.Check.Finish();await Task.Run(()=>{if(closed)throw new Exception("导出服务已关闭。");s.Stream.Flush(true);s.Stream.Dispose();if(closed)throw new Exception("导出服务已关闭。");if(File.Exists(s.Path))File.Replace(s.Temp,s.Path,null);else File.Move(s.Temp,s.Path);});var id=Text(p,"sessionId");sessions.Remove(id);completed[id]=s;completionOrder.Enqueue(id);while(completionOrder.Count>64)completed.Remove(completionOrder.Dequeue());return s.Path;}catch{s.Failed=true;throw;}finally{s.Busy=false;}
    }
    public bool Abort(Dictionary<string,object> p){var id=Text(p,"sessionId");Session s;if(id==null||!sessions.TryGetValue(id,out s))return true;if(s.Busy)throw new Exception("导出写入尚未结束。");sessions.Remove(id);s.Stream.Dispose();if(File.Exists(s.Temp))File.Delete(s.Temp);return true;}
    public void Dispose(){closed=true;foreach(var s in sessions.Values){s.Stream.Dispose();try{if(File.Exists(s.Temp))File.Delete(s.Temp);}catch{}}sessions.Clear();}
}
