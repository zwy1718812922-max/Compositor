// Drag sensitivity is independent of the field's keyboard/input step.
export function numericScrubValue({initial,step=1,min=-100000,max=100000,pixelsPerStep=1},distance,{shiftKey=false,altKey=false}={}){
 const sensitivity=shiftKey?.1:altKey?10:1,pixels=Number(pixelsPerStep)>0?Number(pixelsPerStep):1;
 const [fraction,exponent='0']=String(step).toLowerCase().split('e'),precision=Math.max(0,(fraction.split('.')[1]||'').length-Number(exponent));
 return Math.max(min,Math.min(max,Number(initial)+Math.round(distance*sensitivity/pixels)*step)).toFixed(precision);
}
