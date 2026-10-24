import {desktop} from './platform/desktop-bootstrap.js';
export function screenColorAvailable(){return desktop.capabilities.pickScreenColor||typeof window.EyeDropper==='function';}

export async function pickScreenColor({signal}={}){
 if(signal?.aborted)throw new DOMException('已取消屏幕取色','AbortError');
 if(!desktop.capabilities.pickScreenColor)return new window.EyeDropper().open({signal});
 const id=crypto.randomUUID(),abort=()=>{void desktop.cancelScreenColor(id);};signal?.addEventListener('abort',abort,{once:true});
 try{const response=await desktop.pickScreenColor(id);if(signal?.aborted||response.ok&&!response.value)throw new DOMException('已取消屏幕取色','AbortError');if(!response.ok)throw new Error(response.error||'无法启动屏幕取色');if(!/^#[\da-f]{6}$/i.test(response.value))throw new Error('屏幕色值无效');return{sRGBHex:response.value};}
 finally{signal?.removeEventListener('abort',abort);}
}
