import {McpServer} from '@modelcontextprotocol/sdk/server/mcp.js';
import {StdioServerTransport} from '@modelcontextprotocol/sdk/server/stdio.js';
import {z} from 'zod';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
import {callEditor,connectionFromEnv} from './pipe-client.mjs';

const id=z.string().min(1).max(200),operationId=z.string().min(1).max(100),doc={documentId:id},write={...doc,expectedRevision:z.number().int().nonnegative(),operationId};
const rgb=z.string().regex(/^#[a-f\d]{6}$/i),common={name:z.string().min(1).max(200).optional(),x:z.number().min(-100000).max(100000).optional(),y:z.number().min(-100000).max(100000).optional(),scale:z.number().min(.01).max(100).optional(),scaleY:z.number().min(.01).max(100).optional(),rotation:z.number().min(-36000).max(36000).optional(),opacity:z.number().min(0).max(1).optional(),visible:z.boolean().optional()};
const text={text:z.string().max(8000).optional(),font:z.string().min(1).max(200).optional(),fontSize:z.number().min(1).max(1000).optional(),color:rgb.optional(),bold:z.boolean().optional(),italic:z.boolean().optional(),underline:z.boolean().optional(),align:z.enum(['left','center','right']).optional(),lineHeight:z.number().min(.5).max(5).optional(),letterSpacing:z.number().min(-100).max(1000).optional()};
const operation=z.discriminatedUnion('type',[
 z.object({type:z.literal('update_layer'),layerId:id,properties:z.object({...common,...text}).strict()}).strict(),
 z.object({type:z.literal('create_text'),properties:z.object({...common,...text,text:z.string().min(1).max(8000)}).strict()}).strict(),
 z.object({type:z.literal('create_shape'),kind:z.enum(['rect','ellipse','triangle','polygon','line']),width:z.number().min(.0001).max(16384),height:z.number().min(.0001).max(16384),color:rgb,properties:z.object(common).strict().optional()}).strict()
]);
export function createServer(connection){
 const server=new McpServer({name:'compositor',version:'0.1.0'},{instructions:'先读取 compositor://guide 操作说明。读取文档和图层后再编辑；写入使用 expectedRevision 和唯一 operationId。BUSY 时等待，STALE_REVISION 时重新读取。首版不提供保存、导出或任意脚本执行。',maxToolInputElements:3000});
 const tools=[
  ['list_documents','列出打开的文档及当前活动文档。',{}],
  ['get_document','读取文档尺寸、版本、脏标记和撤销状态。',doc],
  ['get_layers','按存储顺序（底部到顶部）读取图层，分页最多 200；文字超过 2000 字会截断。',{...doc,offset:z.number().int().nonnegative().optional(),limit:z.number().int().min(1).max(200).optional()}],
  ['get_preview','获取活动文档完整画布的 PNG 预览，保持比例；不含选框、标尺。',{...doc,maxEdge:z.number().int().min(64).max(1024).optional()}],
  ['activate_document','切换到指定文档，不更改内容。',doc],
  ['create_document','新建独立文档；不替换或关闭已有文档。',{operationId,width:z.number().int().min(1).max(16384),height:z.number().int().min(1).max(16384),name:z.string().min(1).max(200),background:z.union([rgb,z.literal('transparent')])}],
  ['apply_operations','在活动文档执行 1–50 项编辑，整批一个撤销步骤。只支持更新现有图层以及在根级创建文字和形状。',{...write,operations:z.array(operation).min(1).max(50)}],
  ['undo','撤销活动文档最近一次操作（可能为用户操作），必须检查版本。',write],
  ['redo','重做活动文档最近一次撤销，必须检查版本。',write]
 ];
 for(const [name,description,shape] of tools)server.registerTool(name,{description,inputSchema:z.object(shape).strict(),annotations:{readOnlyHint:['list_documents','get_document','get_layers','get_preview'].includes(name),destructiveHint:['undo','redo'].includes(name),idempotentHint:true,openWorldHint:false}},async args=>{
  try{
   const response=await callEditor(connection,name,args);if(!response.ok)return {isError:true,content:[{type:'text',text:JSON.stringify(response)}]};
   if(name==='get_preview'){const {data,...metadata}=response.value;return {content:[{type:'text',text:JSON.stringify(metadata)},{type:'image',data,mimeType:'image/png'}]};}
   return {content:[{type:'text',text:JSON.stringify(response.value)}]};
  }catch(error){return {isError:true,content:[{type:'text',text:JSON.stringify({ok:false,code:'CONNECTION_ERROR',error:error.message})}]};}
 });
 server.registerResource('ai-guide','compositor://guide',{mimeType:'text/markdown',description:'Compositor AI 操作手册'},async uri=>({contents:[{uri:uri.href,mimeType:'text/markdown',text:await readFile(new URL('../../docs/compositor-mcp-ai-guide.md',import.meta.url),'utf8')}]}));
 return server;
}
if(process.argv[1]&&path.resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 try{await createServer(connectionFromEnv()).connect(new StdioServerTransport());}catch(error){console.error(error.message);process.exitCode=1;}
}
