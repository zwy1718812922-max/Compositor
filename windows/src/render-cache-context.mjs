import {renderColorPolicy} from './render-color-policy.mjs';
const profiles=new WeakMap();let serial=0;
function profileVersion(profile){if(!profile)return 0;let entry=profiles.get(profile);if(!entry||entry.data!==profile.data){entry={data:profile.data,id:++serial};profiles.set(profile,entry);}return entry.id;}
// Geometry/parameters and pixel revisions remain in each surface key. This prefix
// keeps surfaces from crossing rendering contexts with different pixel semantics.
export function renderCacheContext(project,{scale=1,backend=project._backend||'auto',proof=true}={}){
 return JSON.stringify([scale,backend,renderColorPolicy(project,{proof}),profileVersion(project.colorProfile)]);
}
