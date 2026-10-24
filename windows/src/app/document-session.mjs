// Session snapshots retain resources by reference and copy only transient values.
const fields=['documentState','project','name','dirty','path','sourcePath','history','zoom','selection','cropRect','editTarget','transformSelected','tool','transactions'];
export function documentSessionSnapshot(state){
 if(!state.project||!state.history||!state.documentState)throw new Error('Incomplete document session');
 return {...Object.fromEntries(fields.filter(key=>Object.hasOwn(state,key)).map(key=>[key,state[key]])),selected:[...(state.selected||[])],pan:{...state.pan},savedColors:state.savedColors&&[...state.savedColors]};
}
