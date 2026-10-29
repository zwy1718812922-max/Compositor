export const CONTAINER_MAGIC='CCOMP16\n';
export const CONTAINER_END='CCEND16\n';
export const CONTAINER_FOOTER_BYTES=48;
export const MAX_MANIFEST_BYTES=32*1024*1024;
export const MAX_ASSET_BYTES=512*1024*1024;
export const MAX_PROJECT_CHUNK=192*1024;
const identifier=/^[a-f0-9]{64}$/;
export function assetReference(value){
 if(!value||!identifier.test(value.id)||![value.width,value.height].every(n=>Number.isInteger(n)&&n>0&&n<=16384))throw new Error('项目像素资产引用无效。');
 return value.width*value.height;
}
export function validateContainerIndex(manifest,start){
 if(!manifest||manifest.format!=='com.compositor.container'||manifest.version!==1||!Array.isArray(manifest.assets)||manifest.project?.version!==16)throw new Error('项目容器格式无效。');
 const assets=new Map(),ranges=[];
 for(const entry of manifest.assets){assetReference(entry);if(assets.has(entry.id)||!Number.isSafeInteger(entry.offset)||!Number.isSafeInteger(entry.length)||entry.offset<8||entry.length<45||entry.length>MAX_ASSET_BYTES||entry.offset+entry.length>start)throw new Error('项目资产索引越界或重复。');assets.set(entry.id,entry);ranges.push(entry);}
 ranges.sort((a,b)=>a.offset-b.offset);for(let n=1;n<ranges.length;n++)if(ranges[n-1].offset+ranges[n-1].length>ranges[n].offset)throw new Error('项目资产索引重叠。');
 for(const layer of manifest.project.layers||[])for(const item of [layer,layer.mask])if(item?.asset){assetReference(item.asset);const stored=assets.get(item.asset.id);if(!stored||stored.width!==item.asset.width||stored.height!==item.asset.height)throw new Error('项目缺少像素资产。');}
 return assets;
}
export function materializeAssets(project,storage){
 if(!storage)return project;
 return{...project,layers:project.layers.map(layer=>{const copy={...layer};for(const item of [copy,copy.mask&&(copy.mask={...copy.mask})])if(item?.asset){assetReference(item.asset);item.data=storage.assetBase+item.asset.id;}return copy;})};
}
