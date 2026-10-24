const fs=require('node:fs'),fsp=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto'),zlib=require('node:zlib'),{Readable}=require('node:stream'),{pipeline}=require('node:stream/promises');
const table=Array.from({length:256},(_,n)=>{for(let k=0;k<8;k++)n=n&1?0xedb88320^(n>>>1):n>>>1;return n>>>0;});
function chunk(type,data){const b=Buffer.alloc(data.length+12);b.writeUInt32BE(data.length);b.write(type,4);data.copy(b,8);let crc=0xffffffff;for(let n=4;n<b.length-4;n++)crc=table[(crc^b[n])&255]^(crc>>>8);b.writeUInt32BE((crc^0xffffffff)>>>0,b.length-4);return b;}
function noise(index,seed=17){let n=(index+seed)>>>0;n=Math.imul(n^(n>>>16),0x21f0aaad);n=Math.imul(n^(n>>>15),0x735a2d97);return(n^(n>>>15))>>>0;}
async function makeFixture(folder,width=12000,height=8000,seed=17){
 await fsp.mkdir(folder,{recursive:true});const file=path.join(folder,'noise-'+width+'x'+height+(seed===17?'':'-s'+seed)+'.png'),manifest=file+'.json';
 const old=await fsp.readFile(manifest,'utf8').then(JSON.parse,()=>null);if(old&&old.generator==='noise-rgb24-v1'&&(old.seed??17)===seed&&(await fsp.stat(file).catch(()=>null))?.size===old.bytes)return old;
 const rgbaHash=crypto.createHash('sha256'),fileHash=crypto.createHash('sha256');
 async function* rows(){for(let y=0;y<height;y++){const row=Buffer.alloc(1+width*3),rgba=Buffer.alloc(width*4);for(let x=0;x<width;x++){const n=noise(y*width+x,seed),at=x*3+1,to=x*4;row[at]=rgba[to]=n&255;row[at+1]=rgba[to+1]=n>>>8&255;row[at+2]=rgba[to+2]=n>>>16&255;rgba[to+3]=255;}rgbaHash.update(rgba);yield row;}}
 const header=Buffer.alloc(13);header.writeUInt32BE(width);header.writeUInt32BE(height,4);header[8]=8;header[9]=2;
 async function* png(){yield Buffer.from([137,80,78,71,13,10,26,10]);yield chunk('IHDR',header);for await(const part of Readable.from(rows()).pipe(zlib.createDeflate({level:1})))yield chunk('IDAT',part);yield chunk('IEND',Buffer.alloc(0));}
 async function* hashed(){for await(const bytes of png()){fileHash.update(bytes);yield bytes;}}
 await pipeline(Readable.from(hashed()),fs.createWriteStream(file));const result={generator:'noise-rgb24-v1',seed,file,width,height,pixels:width*height,rawRGBABytes:width*height*4,bytes:(await fsp.stat(file)).size,sha256:fileHash.digest('hex'),rgbaSHA256:rgbaHash.digest('hex')};await fsp.writeFile(manifest,JSON.stringify(result,null,2));return result;
}
// Decode exported RGBA8 scanlines incrementally; never allocate a full image.
async function verifyPNG(file){
 const handle=await fsp.open(file,'r');let width,height,position=8;
 async function read(n){const b=Buffer.alloc(n);let at=0;while(at<n){const r=await handle.read(b,at,n-at,position);if(!r.bytesRead)throw Error('Truncated PNG');position+=r.bytesRead;at+=r.bytesRead;}return b;}
 async function* idat(){try{const sig=Buffer.alloc(8);await handle.read(sig,0,8,0);if(sig.toString('hex')!=='89504e470d0a1a0a')throw Error('Invalid PNG');for(;;){const h=await read(8),n=h.readUInt32BE(),type=h.toString('ascii',4);if(n>8*1024*1024)throw Error('Unbounded PNG chunk');const data=await read(n),crc=await read(4);if(!chunk(type,data).subarray(-4).equals(crc))throw Error('PNG CRC');if(type==='IHDR'){width=data.readUInt32BE();height=data.readUInt32BE(4);if(data[8]!==8||data[9]!==6||data[12]!==0)throw Error('Expected noninterlaced RGBA8');}if(type==='IDAT')yield data;if(type==='IEND')break;}}finally{await handle.close();}}
 const hash=crypto.createHash('sha256');let carry=Buffer.alloc(0),previous,rowCount=0;
 for await(const bytes of Readable.from(idat()).pipe(zlib.createInflate())){carry=Buffer.concat([carry,bytes]);const size=width*4;while(carry.length>=size+1){const filter=carry[0],row=Buffer.from(carry.subarray(1,size+1));if(filter>4)throw Error('PNG filter');for(let n=0;n<size;n++){const a=n>=4?row[n-4]:0,b=previous?.[n]||0,c=n>=4?previous?.[n-4]||0:0;let value=0;if(filter===1)value=a;if(filter===2)value=b;if(filter===3)value=(a+b)>>>1;if(filter===4){const p=a+b-c,pa=Math.abs(p-a),pb=Math.abs(p-b),pc=Math.abs(p-c);value=pa<=pb&&pa<=pc?a:pb<=pc?b:c;}row[n]=(row[n]+value)&255;}hash.update(row);previous=row;rowCount++;carry=carry.subarray(size+1);}}
 if(rowCount!==height||carry.length)throw Error('PNG scanline count');return{width,height,rgbaSHA256:hash.digest('hex'),bytes:(await fsp.stat(file)).size};
}
module.exports={makeFixture,verifyPNG,noise};
