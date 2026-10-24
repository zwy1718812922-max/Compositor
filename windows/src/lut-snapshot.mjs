// Keep an exact numeric snapshot: object identity alone cannot validate mutable LUTs.
export function captureLUT(lut){
 return {size:lut.size,name:lut.name,min:Float64Array.from(lut.min),max:Float64Array.from(lut.max),data:Float64Array.from(lut.data)};
}
export function sameLUT(snapshot,lut){
 if(snapshot.size!==lut.size||snapshot.name!==lut.name)return false;
 for(const key of ['min','max','data']){const previous=snapshot[key],current=lut[key];if(previous.length!==current.length)return false;for(let n=0;n<previous.length;n++)if(previous[n]!==current[n])return false;}
 return true;
}
export function lutSnapshotBytes(snapshot){return snapshot.min.byteLength+snapshot.max.byteLength+snapshot.data.byteLength+snapshot.name.length*2;}
