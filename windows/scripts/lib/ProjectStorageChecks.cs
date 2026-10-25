using System;
using System.IO;
using System.Collections;
using System.Collections.Generic;
using System.Text;

internal static class ProjectStorageChecks {
    static Dictionary<string,object> Obj(object v){return ProjectContainers.Obj(v);}static object Get(Dictionary<string,object> o,string k){return ProjectContainers.Get(o,k);}static void Check(bool value,string message){if(!value)throw new Exception(message);}
    static Dictionary<string,object> Payload(object session){var result=Obj(session);return new Dictionary<string,object>{{"sessionId",Get(result,"sessionId")}};}
    static Dictionary<string,object> Project(object asset,int x){return Obj(ProjectContainers.Json().DeserializeObject("{\"format\":\"com.compositor.windows\",\"version\":16,\"width\":3,\"height\":2,\"resolution\":72,\"colorSpace\":\"sRGB\",\"colorMode\":\"RGB\",\"activeId\":\"one\",\"layers\":[{\"id\":\"one\",\"name\":\"Layer\",\"type\":\"raster\",\"asset\":"+ProjectContainers.Json().Serialize(asset)+",\"x\":"+x+",\"y\":0,\"scale\":1,\"rotation\":0,\"opacity\":1,\"blend\":\"source-over\",\"visible\":true,\"locked\":false}]}"));}
    static object AddAsset(ProjectContainers store,object session,byte[] png){var p=Payload(session);p["width"]=3;p["height"]=2;store.BeginAsset(p);p["sequence"]=0;p["data"]=Convert.ToBase64String(png);store.WriteAsset(p);p["sequence"]=1;return store.FinishAsset(p);}
    static Dictionary<string,object> Save(ProjectContainers store,string file,byte[] png,int x,object context=null,RecoveryStore recovery=null){var session=store.Begin(file,context);if(recovery!=null)recovery.Bind((string)Get(session,"sessionId"),Obj(context));var asset=AddAsset(store,session,png);var p=Payload(session);p["project"]=Project(asset,x);return store.Commit(p);}
    static Dictionary<string,object> Checkpoint(RecoveryStore recovery,ProjectContainers store,string doc,byte[] png,int x){var begun=recovery.Begin(new Dictionary<string,object>{{"documentId",doc},{"name","Recovery "+x},{"revision",x},{"sourcePath","E:\\original.ccomp"}});var saved=Save(store,(string)Get(begun,"target"),png,x,Get(begun,"context"),recovery);recovery.Accept(saved);return begun;}
    static Dictionary<string,object> Layer(Dictionary<string,object> opened){return Obj(((object[])Get(Obj(Get(opened,"project")),"layers"))[0]);}
    static void Fails(Action action,string name){bool failed=false;try{action();}catch{failed=true;}Check(failed,name+" should fail");}
    static byte[] Read(ProjectContainers store,Dictionary<string,object> opened){var storage=Obj(Get(opened,"storage"));using(var stream=store.ReadAsset((string)Get(storage,"id"),(string)Get(Obj(Get(Layer(opened),"asset")),"id")))using(var output=new MemoryStream()){stream.CopyTo(output);return output.ToArray();}}
    static void Release(ProjectContainers store,Dictionary<string,object> opened){store.Release((string)Get(Obj(Get(opened,"storage")),"id"));}
    static void Corrupt(string file,long offset){using(var stream=new FileStream(file,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){stream.Position=offset;int value=stream.ReadByte();stream.Position=offset;stream.WriteByte((byte)(value^1));}}
    public static void Main(string[] args){
        var folder=Path.GetFullPath(args[0]);Directory.CreateDirectory(folder);var png=File.ReadAllBytes(args[1]);var secondPNG=args.Length>2?File.ReadAllBytes(args[2]):png;string file=Path.Combine(folder,"test.ccompx");
        using(var store=new ProjectContainers()){
            var session=store.Begin(file,null);var asset=AddAsset(store,session,png);AddAsset(store,session,png);var p=Payload(session);p["project"]=Project(asset,0);var saved=store.Commit(p);Check(Object.ReferenceEquals(saved,store.Commit(p)),"idempotent commit");
            var opened=store.Open(file,true);Check(ProjectContainers.Equal(Read(store,opened),png),"asset bytes");Check(ProjectContainers.Equal(Read(store,opened),png),"second stream must not close source");
            Save(store,file,secondPNG,17);Check(Convert.ToInt32(Get(Layer(opened),"x"))==0,"pinned metadata");Check(ProjectContainers.Equal(Read(store,opened),png),"pinned asset after replacement");Release(store,opened);var latest=store.Open(file,true);Check(Convert.ToInt32(Get(Layer(latest),"x"))==17,"replacement metadata");Check(ProjectContainers.Equal(Read(store,latest),secondPNG),"new asset generation");Release(store,latest);
            string corrupt=Path.Combine(folder,"corrupt.ccompx");File.Copy(file,corrupt,true);Corrupt(corrupt,9);Fails(()=>store.Open(corrupt,true),"asset corruption");File.Copy(file,corrupt,true);Corrupt(corrupt,new FileInfo(corrupt).Length-49);Fails(()=>store.Open(corrupt,true),"manifest corruption");
            byte[] prior=File.ReadAllBytes(file);session=store.Begin(file,null);p=Payload(session);p["width"]=3;p["height"]=2;store.BeginAsset(p);p["sequence"]=1;p["data"]=Convert.ToBase64String(png);Fails(()=>store.WriteAsset(p),"chunk sequence");store.Abort((string)Get(session,"sessionId"));Check(ProjectContainers.Equal(File.ReadAllBytes(file),prior),"abort retained destination");
            session=store.Begin(file,null);p=Payload(session);p["project"]=Project(new{id=new string('a',64),width=3,height=2},0);Fails(()=>store.Commit(p),"missing reference");store.Abort((string)Get(session,"sessionId"));
            string blocked=Path.Combine(folder,"blocked.ccompx");Directory.CreateDirectory(blocked);session=store.Begin(blocked,null);asset=AddAsset(store,session,png);p=Payload(session);p["project"]=Project(asset,0);Fails(()=>store.Commit(p),"commit IO failure");store.Abort((string)Get(session,"sessionId"));Check(Directory.Exists(blocked),"IO failure retained target");Check(Directory.GetFiles(folder,".compositor-project-*.tmp").Length==0,"temp cleanup");
        }
        string root=Path.Combine(folder,"Recovery"),doc=Guid.NewGuid().ToString("N"),sourceDir=null;Dictionary<string,object> newest=null;
        using(var recovery=new RecoveryStore(root))using(var store=new ProjectContainers()){
            store.AuthorizeWrite=recovery.Authorize;Checkpoint(recovery,store,doc,png,9);newest=Checkpoint(recovery,store,doc,png,17);sourceDir=Path.GetDirectoryName((string)Get(newest,"target"));
        }
        string sessionName="2147483647-"+Guid.NewGuid().ToString("N"),deadDir=Path.GetFullPath(Path.Combine(root,sessionName));
        Check(Path.GetDirectoryName(sourceDir)==Path.GetFullPath(root)&&Path.GetDirectoryName(deadDir)==Path.GetFullPath(root),"move stays in harness recovery root");Directory.Move(sourceDir,deadDir);File.WriteAllText(Path.Combine(deadDir,"owner.json"),ProjectContainers.Json().Serialize(new{pid=2147483647,session=sessionName}),Encoding.UTF8);File.WriteAllText(Path.Combine(deadDir,"keep.txt"),"unknown file");
        string recoveryId=sessionName+"/"+doc;Corrupt(Path.Combine(deadDir,Path.GetFileName((string)Get(newest,"target"))),9);
        using(var recovery=new RecoveryStore(root))using(var other=new RecoveryStore(root))using(var store=new ProjectContainers()){
            var opened=Obj(recovery.Open(recoveryId,store));Check(Convert.ToInt32(Get(Layer(opened),"x"))==9,"corrupt latest fallback");Check(ProjectContainers.Equal(Read(store,opened),png),"fallback pixels");Fails(()=>other.Open(recoveryId,store),"duplicate claim");Release(store,opened);recovery.Release(recoveryId,(string)Get(opened,"recoveryClaim"));
            File.WriteAllText(Path.Combine(deadDir,doc+".json"),"broken journal");opened=Obj(recovery.Open(recoveryId,store));Check(Convert.ToInt32(Get(Layer(opened),"x"))==9,"damaged journal recovery");Release(store,opened);recovery.Discard(recoveryId,(string)Get(opened,"recoveryClaim"));Check(File.Exists(Path.Combine(deadDir,"keep.txt")),"unknown file retained");Check(Directory.GetFiles(deadDir,"*.ccompx").Length==0,"discard known generations");
        }
        using(var recovery=new RecoveryStore(Path.Combine(folder,"quota"),512))using(var store=new ProjectContainers()){
            store.AuthorizeWrite=recovery.Authorize;var begun=recovery.Begin(new Dictionary<string,object>{{"documentId",doc},{"name","Quota"},{"revision",1}});var session=store.Begin((string)Get(begun,"target"),Get(begun,"context"));recovery.Bind((string)Get(session,"sessionId"),Obj(Get(begun,"context")));var asset=AddAsset(store,session,png);var p=Payload(session);p["project"]=Project(asset,1);Fails(()=>store.Commit(p),"quota");store.Abort((string)Get(session,"sessionId"));recovery.Aborted((string)Get(session,"sessionId"));
        }
        using(var recovery=new RecoveryStore(Path.Combine(folder,"epoch")))using(var store=new ProjectContainers()){
            store.AuthorizeWrite=recovery.Authorize;var begun=recovery.Begin(new Dictionary<string,object>{{"documentId",doc},{"name","Epoch"},{"revision",1}});var session=store.Begin((string)Get(begun,"target"),Get(begun,"context"));recovery.Bind((string)Get(session,"sessionId"),Obj(Get(begun,"context")));var asset=AddAsset(store,session,png);recovery.Forget(doc);var p=Payload(session);p["project"]=Project(asset,1);Fails(()=>store.Commit(p),"late commit after discard");store.Abort((string)Get(session,"sessionId"));recovery.Aborted((string)Get(session,"sessionId"));
        }
        using(var recovery=new RecoveryStore(Path.Combine(folder,"begin-fault")))using(var store=new ProjectContainers()){
            var begun=recovery.Begin(new Dictionary<string,object>{{"documentId",doc},{"name","Begin"},{"revision",1}});string before=ProjectContainers.Json().Serialize(recovery.Stats());store.AuthorizeWrite=(context,size)=>{recovery.Authorize(context,size);throw new IOException("Injected begin failure");};Fails(()=>store.Begin((string)Get(begun,"target"),Get(begun,"context")),"begin failure");recovery.FailedBegin();Check(ProjectContainers.Json().Serialize(recovery.Stats())==before,"begin failure quota accounting");
        }
        Console.WriteLine("{\"nativeStorageFaults\":true,\"pinnedGeneration\":true,\"idempotentCommit\":true,\"crcAndHash\":true,\"sequence\":true,\"missingAsset\":true,\"ioFailure\":true,\"fallback\":true,\"damagedJournal\":true,\"duplicateClaim\":true,\"quota\":true,\"lateEpoch\":true,\"failedBeginAccounting\":true}");
    }
}
