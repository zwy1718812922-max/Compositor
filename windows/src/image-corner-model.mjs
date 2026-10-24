export function validateImageCorners(radii,width,height){if(!Array.isArray(radii)||radii.length!==4||radii.some(r=>!Number.isFinite(r)||r<0||r>Math.min(width,height)/2))throw new Error('图片圆角参数无效。');}
export const hasImageCorners=layer=>layer.type==='raster'&&layer.cornerRadii?.some(r=>r>0);
export function imageCornerRadii(layer){const limit=Math.min(layer.canvas.width,layer.canvas.height)/2;return(layer.cornerRadii||[0,0,0,0]).map(r=>Math.max(0,Math.min(limit,r)));}
