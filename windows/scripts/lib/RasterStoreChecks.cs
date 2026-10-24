using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
internal static class RasterStoreChecks {
    static readonly JavaScriptSerializer Json=new JavaScriptSerializer();
    static void Check(bool value){if(!value)throw new Exception("Raster store check failed");}
    static Dictionary<string,object> Dict(object value){return Json.Deserialize<Dictionary<string,object>>(Json.Serialize(value));}
    static string Hash(byte[] bytes){using(var hash=SHA256.Create())return BitConverter.ToString(hash.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
    public static void Main(string[] args){
        var root=Path.GetFullPath(args[0]);Directory.CreateDirectory(root);using(var store=new RasterStore(root,512)){
            var a=Dict(store.Create());var b=Dict(store.Create());var session=(string)a["sessionId"];var id=Guid.NewGuid().ToString("N");var bytes=Enumerable.Range(0,256).Select(n=>(byte)n).ToArray();var sha=Hash(bytes);var p=new Dictionary<string,object>{{"sessionId",session},{"pageId",id},{"length",256},{"sha256",sha}};
            store.Begin(p);bool denied=false;try{store.Begin(new Dictionary<string,object>{{"sessionId",b["sessionId"]},{"pageId",Guid.NewGuid().ToString("N")},{"length",4},{"sha256",new String('a',64)}});}catch{denied=true;}Check(denied);
            p["sequence"]=1;p["data"]=Convert.ToBase64String(bytes);bool sequence=false;try{store.Append(p).GetAwaiter().GetResult();}catch{sequence=true;}Check(sequence);p["sequence"]=0;store.Append(p).GetAwaiter().GetResult();p["sequence"]=1;store.Commit(p).GetAwaiter().GetResult();Check(store.Read(session,id).SequenceEqual(bytes));var folder=Path.Combine(root,Process.GetCurrentProcess().Id+"-"+session);File.WriteAllText(Path.Combine(folder,id+".page"),"damaged");Check(store.Read(session,id).SequenceEqual(bytes));Check(File.ReadAllBytes(Path.Combine(folder,id+".page")).SequenceEqual(bytes));File.WriteAllText(Path.Combine(folder,id+".page"),"damaged");File.WriteAllText(Path.Combine(folder,id+".backup"),"damaged");bool bad=false;try{store.Read(session,id);}catch{bad=true;}Check(bad);store.Release(p);
            var second=Guid.NewGuid().ToString("N");p["pageId"]=second;p["sequence"]=0;store.Begin(p);store.Append(p).GetAwaiter().GetResult();p["sequence"]=1;Directory.CreateDirectory(Path.Combine(folder,second+".page"));bool io=false;try{store.Commit(p).GetAwaiter().GetResult();}catch{io=true;}Check(io);Directory.Delete(Path.Combine(folder,second+".page"));store.Release(p);Check(Convert.ToInt64(Dict(store.Stats())["bytes"])==0);
            var orphanId=Guid.NewGuid().ToString("N");var orphan=Path.Combine(root,"2147483647-"+orphanId);Directory.CreateDirectory(orphan);File.WriteAllText(Path.Combine(orphan,"owner.json"),Json.Serialize(new {format="compositor-raster-cache",pid=2147483647,sessionId=orphanId}));File.WriteAllText(Path.Combine(orphan,Guid.NewGuid().ToString("N")+".tmp"),"interrupted");var unrelated=Path.Combine(root,"unrelated");Directory.CreateDirectory(unrelated);File.WriteAllText(Path.Combine(unrelated,"keep.txt"),"keep");store.Create();Check(!Directory.Exists(orphan));Check(File.ReadAllText(Path.Combine(unrelated,"keep.txt"))=="keep");Console.WriteLine(Json.Serialize(new {quota=true,sequence=true,sha256=true,replicaRecovery=true,corruptPairRejected=true,commitIOFailure=true,deadOwnerCleanup=true,preservesUnrelated=true}));
        }
    }
}
