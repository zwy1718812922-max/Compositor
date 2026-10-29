"""Independent PSD interchange checks against the frozen original ag-psd adapter."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BASELINE = Path(r'E:\Compositor\windows')
RUN = ROOT / 'validation' / ('psd-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
RUN.mkdir(parents=True)
ENV = os.environ.copy()
ENV['PATH'] = str(ROOT / '.tools/bin') + os.pathsep + ENV['PATH']
ENV['QT_QPA_PLATFORM'] = 'offscreen'
NATIVE = ROOT / 'build/Release/Release/PrismPhotoStudio.exe'


def run(args, name):
    result = subprocess.run([str(a) for a in args], env=ENV, capture_output=True,
                            creationflags=subprocess.CREATE_NO_WINDOW, timeout=120)
    (RUN / (name + '.stdout.log')).write_bytes(result.stdout)
    (RUN / (name + '.stderr.log')).write_bytes(result.stderr)
    if result.returncode:
        raise RuntimeError(f'{name}: {result.stderr.decode("utf-8", "replace")[:1200]}')


GENERATE = r'''
(async()=>{
const fs=require('node:fs'),path=require('node:path');
const baseline=process.argv[2],out=process.argv[3];
const {PNG}=require(path.join(baseline,'node_modules/pngjs'));
const {writePsdBuffer,initializeCanvas}=require(path.join(baseline,'node_modules/ag-psd'));
const {readPsdDocument}=require(path.join(baseline,'psd.cjs'));
const {exportAdjustment}=require(path.join(baseline,'psd-adjustments.cjs'));
const {adjustments,defaults}=require(path.join(baseline,'src/fill-model.mjs'));
initializeCanvas(()=>{throw Error('No Canvas in interchange test')},(width,height)=>({width,height,data:new Uint8ClampedArray(width*height*4)}));
function pixels(width,height,seed=1,gray=false){const data=new Uint8ClampedArray(width*height*4);for(let y=0;y<height;y++)for(let x=0;x<width;x++){const i=(y*width+x)*4;data[i]=(x*31+y*47+seed)%256;data[i+1]=gray?data[i]:(x*13+y*3+seed*7)%256;data[i+2]=gray?data[i]:(x*9+y*79+seed)%256;data[i+3]=gray?255:((x+y)%5===0?0:(x+y)%5===1?127:255);}return{width,height,data};}
const base=()=>({name:'中文像素',left:-3,top:7,imageData:pixels(37,29)});
const cases=[];
cases.push(['raster-mask-groups',{children:[{name:'底图',left:0,top:0,imageData:pixels(80,60,4)},{name:'中文组',blendMode:'pass through',opened:false,opacity:.8,children:[{...base(),blendMode:'multiply',opacity:.7,clipping:false,hidden:false,protected:{position:true},mask:{left:2,top:3,defaultColor:255,userMaskDensity:.6,userMaskFeather:1.5,imageData:pixels(24,18,3,true)}},{name:'剪贴',left:8,top:2,clipping:true,imageData:pixels(14,12,6)}]}]}]);
cases.push(['text',{children:[{...base(),name:'可编辑中文',text:{text:'原生中文\nPSD test',transform:[1,0,0,1,10,28],style:{font:{name:'MicrosoftYaHei'},fontSize:18,fillColor:{r:21,g:87,b:190},fauxBold:true},shapeType:'box',boxBounds:[0,0,100,70],paragraphStyle:{justification:'center'}}}]}]);
for(const [name,matrix] of [['text-uniform',[2,0,0,2,19,42]],['text-affine',[1,.3,.2,1,19,42]]])cases.push([name,{children:[{...base(),name:'PSD 文字矩阵',text:{text:'原生仿射',transform:matrix,style:{font:{name:'MicrosoftYaHei'},fontSize:18,fillColor:{r:21,g:87,b:190}},shapeType:'point'}}]}]);
cases.push(['fill',{children:[{...base(),name:'纯色',vectorFill:{type:'color',color:{r:31,g:87,b:201}}},{...base(),name:'渐变',vectorFill:{type:'solid',name:'test',angle:32,scale:1,style:'linear',align:true,smoothness:1,colorStops:[{color:{r:10,g:20,b:40},location:0,midpoint:.5},{color:{r:200,g:120,b:80},location:1,midpoint:.5}],opacityStops:[{opacity:1,location:0,midpoint:.5},{opacity:1,location:1,midpoint:.5}]}}]}]);
const effect={enabled:true,present:true,showInDialog:true,blendMode:'multiply',opacity:.64,color:{r:34,g:55,b:89},size:{units:'Pixels',value:7},angle:121,distance:{units:'Pixels',value:8},choke:{units:'Pixels',value:3},useGlobalLight:false};
cases.push(['effects',{children:[{...base(),fillOpacity:.42,effects:{disabled:false,scale:1,solidFill:[effect],stroke:[{...effect,position:'inside',fillType:'color'}],dropShadow:[effect],innerShadow:[effect],outerGlow:effect,innerGlow:{...effect,source:'edge'},satin:{...effect,invert:true},bevel:{...effect,style:'inner bevel',technique:'smooth',strength:1.2,direction:'up',altitude:35,highlightBlendMode:'screen',shadowBlendMode:'multiply',highlightColor:{r:244,g:220,b:200},shadowColor:{r:12,g:30,b:40},highlightOpacity:.7,shadowOpacity:.6}}}]}]);
for(const kind of Object.keys(adjustments)){const values=defaults(kind);if(['photo','gradientMap'].includes(kind))Object.assign(values,{color:'#ec8d32',color2:'#ffffff'});if(kind==='selective')values.range='neutrals';if(kind==='brightness')values.brightness=29;if(kind==='levels')Object.assign(values,{black:9,white:239,gamma:1.2});if(kind==='curves')values.points={rgb:[[0,0],[78,55],[255,255]]};if(kind==='vibrance')values.vibrance=34;if(kind==='balance')values.red=15;if(kind==='exposure')Object.assign(values,{exposure:.7,offset:.04,gamma:1.2});if(kind==='hue')Object.assign(values,{hue:23,saturation:-12,lightness:7});if(kind==='photo')values.density=42;if(kind==='mixer')Object.assign(values,{red:124,green:91,blue:107});if(kind==='posterize')values.levels=7;if(kind==='threshold')values.level=119;if(kind==='selective')Object.assign(values,{cyan:12,magenta:-3,yellow:5,black:2});cases.push(['adjust-'+kind,{children:[base(),{name:'调整 '+kind,adjustment:exportAdjustment({kind,values})}]}]);}
cases.push(['text-complex',{children:[{...base(),name:'混排独立像素',text:{text:'Two fonts',transform:[1,0,0,1,10,28],styleRuns:[{length:4,style:{font:{name:'ArialMT'},fontSize:18}},{length:5,style:{font:{name:'TimesNewRomanPSMT'},fontSize:18}}]}}]}]);
for(const [name,body] of cases){const file=writePsdBuffer({width:128,height:96,bitsPerChannel:8,colorMode:3,imageData:pixels(128,96),imageResources:{resolutionInfo:{horizontalResolution:300,horizontalResolutionUnit:'PPI',verticalResolution:300,verticalResolutionUnit:'PPI',widthUnit:'Inches',heightUnit:'Inches'},gridAndGuidesInformation:{guides:[{direction:'vertical',location:12.5}]}},...body},{noBackground:true,trimImageData:false});fs.writeFileSync(path.join(out,name+'.psd'),file);const imported=readPsdDocument(file);fs.writeFileSync(path.join(out,name+'.expected.json'),JSON.stringify(imported.project));}
function recode(buffer,compression){const b=Buffer.from(buffer);let resources=30+b.readUInt32BE(26),layers=resources+4+b.readUInt32BE(resources),start=layers+4,infoEnd=start+4+b.readUInt32BE(start),merged=layers+4+b.readUInt32BE(layers),at=start+4;const count=b.readInt16BE(at);at+=2;const records=[];for(let i=0;i<Math.abs(count);i++){const begin=at,h=b.readInt32BE(at+8)-b.readInt32BE(at),w=b.readInt32BE(at+12)-b.readInt32BE(at+4),n=b.readUInt16BE(at+16);at+=18;const channels=[];for(let j=0;j<n;j++){channels.push({id:b.readInt16BE(at),length:b.readUInt32BE(at+2),patch:at+2-begin});at+=6;}at+=12;const extra=b.readUInt32BE(at),extraStart=at+4,maskLength=b.readUInt32BE(extraStart);let mw=0,mh=0;if(maskLength){mh=b.readInt32BE(extraStart+12)-b.readInt32BE(extraStart+4);mw=b.readInt32BE(extraStart+16)-b.readInt32BE(extraStart+8);}at+=4+extra;records.push({header:Buffer.from(b.subarray(begin,at)),w,h,mw,mh,channels});}const encoded=[];for(const rec of records)for(const channel of rec.channels){const original=b.subarray(at,at+channel.length);at+=channel.length;const width=channel.id===-2?rec.mw:rec.w,height=channel.id===-2?rec.mh:rec.h;let next;if(!width||!height)next=Buffer.alloc(2);else{const raw=Buffer.from(require(path.join(baseline,'cmyk-psd.cjs')).decode(original.subarray(2),original.readUInt16BE(0),width,height));if(compression===3)for(let y=0;y<height;y++)for(let x=width-1;x>0;x--)raw[y*width+x]=(raw[y*width+x]-raw[y*width+x-1])&255;const tag=Buffer.alloc(2);tag.writeUInt16BE(compression);next=Buffer.concat([tag,compression===0?raw:require('node:zlib').deflateSync(raw)]);}rec.header.writeUInt32BE(next.length,channel.patch);encoded.push(next);}const c=Buffer.alloc(2);c.writeInt16BE(count);let info=Buffer.concat([c,...records.map(r=>r.header),...encoded]);if(info.length%4)info=Buffer.concat([info,Buffer.alloc(4-info.length%4)]);const len=Buffer.alloc(4);len.writeUInt32BE(info.length);const section=Buffer.concat([len,info,b.subarray(infoEnd,merged)]);const sectionLength=Buffer.alloc(4);sectionLength.writeUInt32BE(section.length);return Buffer.concat([b.subarray(0,layers),sectionLength,section,b.subarray(merged)]);}
const raster=fs.readFileSync(path.join(out,'raster-mask-groups.psd'));
for(const compression of [0,2,3]){const name='encoding-'+compression,file=recode(raster,compression);fs.writeFileSync(path.join(out,name+'.psd'),file);fs.writeFileSync(path.join(out,name+'.expected.json'),JSON.stringify(readPsdDocument(file).project));cases.push([name,{}]);}
const profilePath='E:/Compositor/windows/validation/architecture-upgrade/p6-20261024/regression/reference.icm';
const {initColorProfile,releaseColorProfile}=require(path.join(baseline,'src/color-engine.mjs'));const owner={};const profile=await initColorProfile(fs.readFileSync(profilePath).toString('base64'),owner);
try{const file=require(path.join(baseline,'cmyk-psd.cjs')).writeCmykPsd(raster,pixels(128,96),profile);for(const compression of [1,2,3]){const data=compression===1?file:recode(file,compression),name='cmyk-'+compression;fs.writeFileSync(path.join(out,name+'.psd'),data);fs.writeFileSync(path.join(out,name+'.expected.json'),JSON.stringify(readPsdDocument(data,profile).project));cases.push([name,{}]);}}finally{releaseColorProfile(owner);}
fs.writeFileSync(path.join(out,'cases.json'),JSON.stringify(cases.map(x=>x[0])));
})().catch(e=>{console.error(e.stack);process.exitCode=1;});

'''
CHECK = r'''
(async()=>{
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const baseline=process.argv[2],out=process.argv[3];
const {PNG}=require(path.join(baseline,'node_modules/pngjs'));
const {readPsdDocument}=require(path.join(baseline,'psd.cjs'));
const {readPsd}=require(path.join(baseline,'node_modules/ag-psd'));
const cases=JSON.parse(fs.readFileSync(path.join(out,'cases.json')));
const reports=[];
function compare(expected,actual,label,exported=false){assert.equal(actual.layers.length,expected.layers.length,label+' layer count');const names=p=>new Map(p.layers.map(l=>[l.id,l.name]));const en=names(expected),an=names(actual);for(let i=0;i<expected.layers.length;i++){const e=expected.layers[i],a=actual.layers[i];for(const key of ['name','type','blend','visible','locked','clipping','collapsed'])assert.equal(a[key]??false,e[key]??false,label+' '+i+' '+key);assert.equal(an.get(a.parentId)||'',en.get(e.parentId)||'',label+' hierarchy');for(const key of ['x','y','opacity','fillOpacity'])assert.ok(Math.abs((a[key]??1)-(e[key]??1))<.005,label+' '+key);if(e.type==='raster'&&e.data){const ep=PNG.sync.read(Buffer.from(e.data.slice(22),'base64')),ap=PNG.sync.read(Buffer.from(a.data.slice(22),'base64'));assert.equal(ap.width,ep.width);assert.equal(ap.height,ep.height);assert.deepEqual(ap.data,ep.data,label+' pixels');}if(e.mask){for(const k of ['x','y','density','feather','defaultColor','enabled'])assert.equal(a.mask[k],e.mask[k],label+' mask '+k);const ep=PNG.sync.read(Buffer.from(e.mask.data.slice(22),'base64')),ap=PNG.sync.read(Buffer.from(a.mask.data.slice(22),'base64'));assert.deepEqual(ap.data,ep.data,label+' mask pixels');}if(e.type==='text'){for(const key of ['text','font','bold','italic','underline','textMode','align','boxWidth','boxHeight','color'])assert.equal(a[key]??false,e[key]??false,label+' text '+key);assert.ok(a.textRasterCache,label+' cache');assert.ok(Math.abs(a.fontSize-e.fontSize)<.0001,label+' cached font size');if(e.textGeometry){assert.ok(a.textGeometry,label+' text matrix missing');for(let m=0;m<6;m++)assert.ok(Math.abs(a.textGeometry.matrix[m]-e.textGeometry.matrix[m])<1e-7,label+' text matrix '+m);}}if(e.adjustment){assert.equal(a.adjustment.kind,e.adjustment.kind,label+' adjustment kind');const numeric=(x,y,k)=>{if(typeof x==='number')assert.ok(Math.abs(x-y)<.011,label+' adjustment '+k);else if(Array.isArray(x)){assert.equal(x.length,y.length);x.forEach((v,j)=>numeric(v,y[j],k+'.'+j));}else if(x&&typeof x==='object')for(const key of Object.keys(x))numeric(x[key],y[key],key);else assert.equal(y,x,label+' '+k);};numeric(e.adjustment.values,a.adjustment.values,'values');}if(e.fill)assert.deepEqual(a.fill,e.fill,label+' fill');if(e.styles){for(const kind of Object.keys(e.styles)){assert.ok(a.styles[kind],label+' missing effect '+kind);for(const key of ['enabled','color','color2','blend','position','direction','source','invert'])if(key in e.styles[kind])assert.equal(a.styles[kind][key],e.styles[kind][key],label+' effect '+kind+' '+key);for(const key of ['size','opacity','angle','distance','spread','depth','altitude','shadowOpacity'])if(key in e.styles[kind])assert.ok(Math.abs(a.styles[kind][key]-e.styles[kind][key])<.011,label+' effect '+kind+' '+key);}}}}
for(const name of cases){const expected=JSON.parse(fs.readFileSync(path.join(out,name+'.expected.json'))),native=JSON.parse(fs.readFileSync(path.join(out,name+'.native.ccomp')));compare(expected,native,name+' import');const file=fs.readFileSync(path.join(out,name+'.native.psd'));const opened=readPsdDocument(file);compare(native,opened.project,name+' export',true);const raw=readPsd(file,{useImageData:true,skipThumbnail:true});assert.equal(raw.width,native.width);assert.equal(raw.height,native.height);const rendered=PNG.sync.read(fs.readFileSync(path.join(out,name+'.render.png')));let max=0;for(let i=0;i<rendered.data.length;i+=4){assert.ok(Math.abs(raw.imageData.data[i+3]-rendered.data[i+3])<=1,name+' merged alpha');for(let c=0;c<3;c++)max=Math.max(max,Math.abs(raw.imageData.data[i+c]*raw.imageData.data[i+3]/255-rendered.data[i+c]*rendered.data[i+3]/255));}assert.ok(max<=2,name+' merged RGB premultiplied max '+max);reports.push({name,import:true,export:true,bytes:file.length});}
fs.writeFileSync(path.join(out,'independent-report.json'),JSON.stringify({passed:true,reports},null,2));
})().catch(e=>{console.error(e.stack);process.exitCode=1;});
'''
try:
    (RUN / 'generate.cjs').write_text(GENERATE, encoding='utf-8')
    (RUN / 'check.cjs').write_text(CHECK, encoding='utf-8')
    run(['node', RUN / 'generate.cjs', BASELINE, RUN], 'generate')
    cases = json.loads((RUN / 'cases.json').read_text(encoding='utf-8'))
    source_hashes = {n: hashlib.sha256((RUN / (n + '.psd')).read_bytes()).hexdigest() for n in cases}
    for name in cases:
        run([NATIVE, '--import-psd', RUN / (name + '.psd'), '--output', RUN / (name + '.ccompx')], name + '-import')
        run([NATIVE, '--roundtrip', RUN / (name + '.ccompx'), '--legacy', '--output', RUN / (name + '.native.ccomp')], name + '-legacy')
        run([NATIVE, '--render', RUN / (name + '.ccompx'), '--no-proof', '--output', RUN / (name + '.render.png')], name + '-render')
        run([NATIVE, '--export-psd', RUN / (name + '.ccompx'), '--output', RUN / (name + '.native.psd')], name + '-export')
    run(['node', RUN / 'check.cjs', BASELINE, RUN], 'check')
    assert source_hashes == {n: hashlib.sha256((RUN / (n + '.psd')).read_bytes()).hexdigest() for n in cases}
    (RUN / 'summary.json').write_text(json.dumps({'passed': True, 'cases': len(cases), 'sourceSha256': source_hashes}, indent=2), encoding='utf-8')
    print(RUN)
except Exception as error:
    (RUN / 'summary.json').write_text(json.dumps({'passed': False, 'error': str(error)}, indent=2), encoding='utf-8')
    raise
