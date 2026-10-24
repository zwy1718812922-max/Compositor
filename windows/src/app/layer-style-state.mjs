import {defaultEffect} from '../effect-model.mjs';
import {sameHistoryState} from './history-transaction.mjs';
const keys=['styles','stylesEnabled','fillOpacity','opacity','blend','stylesModified'];
export function captureLayerStyle(layer){return Object.fromEntries(keys.map(key=>[key,key==='styles'&&layer[key]?structuredClone(layer[key]):layer[key]]));}
export function restoreLayerStyle(layer,original){for(const key of keys){if(original[key]===undefined)delete layer[key];else layer[key]=key==='styles'?structuredClone(original[key]):original[key];}}
// Merely browsing an effect creates its disabled defaults in the working draft.
// Keep those UI defaults out of the content comparison, including the edit flag.
export function comparableLayerStyle(layer,original){
 const styles=Object.fromEntries(Object.entries(layer.styles||{}).filter(([key,value])=>original.styles?.[key]!==undefined||!sameHistoryState(value,defaultEffect(key))));
 return {styles:structuredClone(styles),stylesEnabled:layer.stylesEnabled!==false,fillOpacity:layer.fillOpacity??1,opacity:layer.opacity,blend:layer.blend};
}
