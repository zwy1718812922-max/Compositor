// Incremental PNG framing and CRC validation; retains only a header and IHDR.
const table=Array.from({length:256},(_,n)=>{for(let i=0;i<8;i++)n=n&1?0xedb88320^(n>>>1):n>>>1;return n>>>0;});
function createPNGCheck(width,height){
 const signature=Buffer.from('89504e470d0a1a0a','hex'),header=Buffer.alloc(8),ihdr=Buffer.alloc(13);let phase='signature',at=0,left=0,length=0,type='',crc=0,expected=0,first=true,hasData=false,dataEnded=false,ended=false;
 const fail=()=>{throw new Error('PNG 块结构、校验和或像素格式无效。');};
 return {write(bytes){for(const byte of bytes){
  if(ended)fail();
  if(phase==='signature'){if(byte!==signature[at++])fail();if(at===8){phase='header';at=0;}continue;}
  if(phase==='header'){header[at++]=byte;if(at<8)continue;length=header.readUInt32BE(0);type=header.toString('ascii',4,8);if(!/^[A-Za-z]{4}$/.test(type)||length>512*1024*1024||first&&type!=='IHDR'||!first&&type==='IHDR'||type==='IHDR'&&length!==13||type==='IEND'&&(length!==0||!hasData)||type==='IDAT'&&dataEnded)fail();if(type!=='IDAT'&&hasData)dataEnded=true;if(type==='IDAT')hasData=true;first=false;crc=0xffffffff;for(let n=4;n<8;n++)crc=table[(crc^header[n])&255]^(crc>>>8);left=length;at=0;expected=0;phase=left?'data':'crc';continue;}
  if(phase==='data'){crc=table[(crc^byte)&255]^(crc>>>8);if(type==='IHDR')ihdr[length-left]=byte;if(!--left){phase='crc';at=0;}continue;}
  expected=(expected*256+byte)>>>0;if(++at<4)continue;if(((crc^0xffffffff)>>>0)!==expected)fail();if(type==='IHDR'&&(ihdr.readUInt32BE(0)!==width||ihdr.readUInt32BE(4)!==height||ihdr[8]!==8||ihdr[9]!==6||ihdr[10]||ihdr[11]||ihdr[12]))fail();if(type==='IEND')ended=true;phase='header';at=0;
 }},finish(){if(!ended)fail();return true;}};
}
module.exports={createPNGCheck};
