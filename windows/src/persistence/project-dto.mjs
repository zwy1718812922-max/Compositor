import {CURRENT_PROJECT_VERSION} from './project-format.mjs';
import {validateProject} from './project-schema.mjs';
// Runtime resources and derived caches never cross the persistence boundary.
export function persistentMetadata(value){
 if(value===null||['string','boolean','number','undefined'].includes(typeof value))return value;
 if(Array.isArray(value))return value.map(persistentMetadata);
 if(ArrayBuffer.isView(value))return Array.from(value);
 if(Object.getPrototypeOf(value)!==Object.prototype&&Object.getPrototypeOf(value)!==null)throw new Error('项目元数据包含运行时资源。');
 return Object.fromEntries(Object.entries(value).filter(([key])=>!key.startsWith('_')&&!['canvas','bitmap','pixels'].includes(key)).map(([key,item])=>[key,persistentMetadata(item)]));
}
export function migrateProjectDTO(input,{allowPixels=false}={}){
 validateProject(input,allowPixels);const output=persistentMetadata(input);
 // Decoder transfer buffers belong to the import protocol, never saved DTOs.
 if(allowPixels)output.layers.forEach((layer,i)=>{const source=input.layers[i];if(source.pixels)layer.pixels=source.pixels;if(source.mask?.pixels)layer.mask.pixels=source.mask.pixels;});
 // Historical versions keep their established defaults; feature gates above
 // are checked before promotion so newer fields cannot masquerade as old files.
 output.resolution??=72;output.colorSpace??='sRGB';output.colorMode??='RGB';output.guides??=[];
 output.ruler??={unit:'px',origin:{x:0,y:0},visible:true,guidesVisible:true,locked:false};
 output.version=CURRENT_PROJECT_VERSION;validateProject(output,allowPixels);return output;
}
