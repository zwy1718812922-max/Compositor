using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.IO.Pipes;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;

// Opt-in local IPC only. MCP framing and tool discovery live in the companion.
internal sealed class AutomationPipe : IDisposable {
    const int MaxRequest=128*1024,MaxResponse=8*1024*1024;
    readonly string name,token;readonly Action<string> send;
    readonly ConcurrentDictionary<string,TaskCompletionSource<object>> pending=new ConcurrentDictionary<string,TaskCompletionSource<object>>();
    volatile bool closed;NamedPipeServerStream pipe;
    static JavaScriptSerializer Json(){return new JavaScriptSerializer{MaxJsonLength=MaxResponse,RecursionLimit=64};}
    static object Failure(string code,string message){return new {ok=false,code,error=message};}
    static bool EqualToken(string a,string b){int diff=a.Length^b.Length;for(int i=0;i<b.Length;i++)diff|=(i<a.Length?a[i]:0)^b[i];return diff==0;}
    public static AutomationPipe Start(Action<string> send){
        var name=Environment.GetEnvironmentVariable("COMPOSITOR_AUTOMATION_PIPE");var token=Environment.GetEnvironmentVariable("COMPOSITOR_AUTOMATION_TOKEN");
        if(String.IsNullOrEmpty(name)&&String.IsNullOrEmpty(token))return null;
        if(name==null||token==null||!System.Text.RegularExpressions.Regex.IsMatch(name,@"\Acompositor-[a-zA-Z0-9-]{1,64}\z")||!System.Text.RegularExpressions.Regex.IsMatch(token,@"\A[a-f0-9]{64}\z"))throw new Exception("自动化连接配置无效。");
        return new AutomationPipe(name,token,send);
    }
    AutomationPipe(string name,string token,Action<string> send){this.name=name;this.token=token;this.send=send;Task.Run((Func<Task>)Run);}
    async Task<byte[]> Read(int size){var bytes=new byte[size];int offset=0;while(offset<size){int count=await pipe.ReadAsync(bytes,offset,size-offset);if(count==0)throw new EndOfStreamException();offset+=count;}return bytes;}
    async Task<object> Dispatch(Dictionary<string,object> request){
        object supplied;if(!request.TryGetValue("token",out supplied)||!EqualToken(supplied as string??"",token))return Failure("UNAUTHORIZED","自动化连接凭据无效。");
        object version,method,args;if(!request.TryGetValue("version",out version)||!Object.Equals(version,1)||!request.TryGetValue("method",out method)||!(method is string)||!request.TryGetValue("args",out args))return Failure("INVALID_REQUEST","自动化协议或请求无效。");
        var id=Guid.NewGuid().ToString("N");var completion=new TaskCompletionSource<object>(TaskCreationOptions.RunContinuationsAsynchronously);pending[id]=completion;
        try{
            send(Json().Serialize(new {automationRequest=new {id,method,args}}));
            if(await Task.WhenAny(completion.Task,Task.Delay(30000))!=completion.Task)return Failure("OUTCOME_UNKNOWN","等待编辑器超时；请读取文档或用原 operationId 重试，勿重复提交新操作。");
            return await completion.Task;
        }finally{TaskCompletionSource<object> ignored;pending.TryRemove(id,out ignored);}
    }
    async Task Serve(){
        var header=await Read(4);int length=BitConverter.ToInt32(header,0);if(length<2||length>MaxRequest)throw new InvalidDataException();
        var bytes=await Read(length);object result;
        try{var request=Json().DeserializeObject(new UTF8Encoding(false,true).GetString(bytes)) as Dictionary<string,object>;result=request==null?Failure("INVALID_REQUEST","请求必须为对象。"):await Dispatch(request);}
        catch(Exception){result=Failure("INVALID_REQUEST","自动化请求无法处理。");}
        var output=Encoding.UTF8.GetBytes(Json().Serialize(result));if(output.Length>MaxResponse)output=Encoding.UTF8.GetBytes(Json().Serialize(Failure("LIMIT_EXCEEDED","响应超过大小限制。")));
        var prefix=BitConverter.GetBytes(output.Length);await pipe.WriteAsync(prefix,0,4);await pipe.WriteAsync(output,0,output.Length);await pipe.FlushAsync();
    }
    async Task Run(){
        while(!closed){
            bool failed=false;
            try{
                var security=new PipeSecurity();security.SetAccessRuleProtection(true,false);security.AddAccessRule(new PipeAccessRule(new SecurityIdentifier(WellKnownSidType.NetworkSid,null),PipeAccessRights.FullControl,AccessControlType.Deny));security.AddAccessRule(new PipeAccessRule(WindowsIdentity.GetCurrent().User,PipeAccessRights.FullControl,AccessControlType.Allow));
                using(var connection=new NamedPipeServerStream(name,PipeDirection.InOut,1,PipeTransmissionMode.Byte,PipeOptions.Asynchronous,4096,4096,security)){
                    pipe=connection;if(closed)break;await connection.WaitForConnectionAsync();
                    var serving=Serve();if(await Task.WhenAny(serving,Task.Delay(35000))==serving)await serving;else{connection.Dispose();try{await serving;}catch{}}
                }
            }catch(Exception){failed=true;}
            finally{pipe=null;}
            if(failed&&!closed)await Task.Delay(100);
        }
    }
    public void Reply(Dictionary<string,object> reply){object value;TaskCompletionSource<object> completion;if(reply.TryGetValue("id",out value)&&value is string&&pending.TryRemove((string)value,out completion))completion.TrySetResult(reply);}
    public void Dispose(){closed=true;var connection=pipe;if(connection!=null)connection.Dispose();foreach(var entry in pending)entry.Value.TrySetResult(Failure("HOST_CLOSED","软件已关闭。"));pending.Clear();}
}
