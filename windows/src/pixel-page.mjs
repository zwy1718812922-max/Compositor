import {createManagedJobs} from './managed-jobs.js';
const states=new WeakMap(),resources=new WeakMap(),pages=new Set(),releases=new Set();
let backend,target=192*1024*1024,resident=0,pumping,force=false,lastError=null;
const jobs=createManagedJobs('raster-paging');
function state(page){const value=states.get(page);if(!value)throw new Error('Invalid immutable pixel page');return value;}
function notify(s){for(const listener of s.listeners)listener();}
function releaseFile(file){if(!file)return;const pending=Promise.resolve(file.driver.release(file.record)).then(()=>schedule()).catch(error=>{lastError=error.message;}).finally(()=>releases.delete(pending));releases.add(pending);}
export function createPixelPage(data){const page=Object.freeze({length:data.length}),s={data,refs:0,listeners:new Set(),file:null};states.set(page,s);return page;}
export function canSharePixelPage(page){const s=state(page);return !!(s.data||s.file);}
export function retainPixelPage(page){const s=state(page);if(!s.refs++){pages.add(page);resident+=s.data?.byteLength||0;}schedule();}
export function releasePixelPage(page){const s=state(page);if(!s.refs||--s.refs)return;pages.delete(page);resident-=s.data?.byteLength||0;s.data=null;releaseFile(s.file);s.file=null;notify(s);}
export function pixelPageData(page){const s=state(page);if(!s.refs)throw new Error('Pixel page is released');if(s.data)return s.data;if(!s.file)throw new Error('Pixel page has no readable backing');const bytes=s.file.driver.read(s.file.record);return bytes;}
export function pixelPageResidentBytes(page){return state(page).data?.byteLength||0;}
export function pixelPageResource(page){let resource=resources.get(page);if(!resource){const s=state(page);resource=Object.freeze({get bytes(){return s.data?.byteLength||0;},logicalBytes:page.length,subscribe(listener){s.listeners.add(listener);schedule();return()=>s.listeners.delete(listener);}});resources.set(page,resource);}return resource;}
function candidate(){for(const page of pages){const s=state(page);if(s.refs&&s.data&&!s.file&&s.listeners.size)return page;}return null;}
function schedule(){if(pumping||!backend||!force&&resident<=target)return;pumping=Promise.resolve().then(async()=>{try{while(backend&&(force||resident>target)){const page=candidate();if(!page)break;const s=state(page),driver=backend,bytes=s.data;try{const record=await jobs.submit({owner:driver,kind:'raster-page',latest:false,priority:0,estimatedBytes:0,valid:()=>s.refs>0&&s.listeners.size>0,run:()=>driver.write(bytes),discard:record=>record&&releaseFile({driver,record})});if(!record)continue;if(!s.refs||!s.listeners.size){releaseFile({driver,record});continue;}s.file={driver,record};if(s.data===bytes){resident-=bytes.byteLength;s.data=null;notify(s);}lastError=null;}catch(error){lastError=error.message;break;}}}finally{force=false;pumping=null;}});}
export function configurePixelPaging(driver,{residentLimit=192*1024*1024}={}){if(!Number.isSafeInteger(residentLimit)||residentLimit<0)throw new Error('Invalid pixel page residency limit');backend=driver;target=residentLimit;schedule();}
export async function flushPixelPages({all=false}={}){force||=all;schedule();while(pumping)await pumping;await Promise.all([...releases]);return pixelPagingStats();}
export function pixelPagingStats(){let diskPages=0,diskBytes=0;for(const page of pages){const s=state(page);if(s.file){diskPages++;diskBytes+=s.file.record.length*2;}}return{residentBytes:resident,residentLimit:target,pages:pages.size,diskPages,diskBytes,pendingReleases:releases.size,writing:!!pumping,lastError};}
