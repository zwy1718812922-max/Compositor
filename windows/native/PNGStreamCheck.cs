using System;
using System.Text;

internal sealed class PNGStreamCheck {
    static readonly uint[] Table=MakeTable();
    static uint[] MakeTable(){var table=new uint[256];for(uint n=0;n<256;n++){var c=n;for(int i=0;i<8;i++)c=(c&1)!=0?0xedb88320^(c>>1):c>>1;table[n]=c;}return table;}
    readonly int width,height;readonly byte[] header=new byte[8],ihdr=new byte[13],signature={137,80,78,71,13,10,26,10};
    int phase,at;uint left,length,crc,expected;string type;bool first=true,hasData,dataEnded,ended;
    public PNGStreamCheck(int w,int h){width=w;height=h;}
    static uint Big(byte[] b,int p){return ((uint)b[p]<<24)|((uint)b[p+1]<<16)|((uint)b[p+2]<<8)|b[p+3];}
    static void Fail(){throw new Exception("PNG 块结构、校验和或像素格式无效。");}
    public void Write(byte[] bytes){foreach(byte b in bytes){
        if(ended)Fail();
        if(phase==0){if(b!=signature[at++])Fail();if(at==8){phase=1;at=0;}continue;}
        if(phase==1){header[at++]=b;if(at<8)continue;length=Big(header,0);type=Encoding.ASCII.GetString(header,4,4);for(int n=4;n<8;n++)if(!(header[n]>=65&&header[n]<=90||header[n]>=97&&header[n]<=122))Fail();
            if(length>512U*1024*1024||first&&type!="IHDR"||!first&&type=="IHDR"||type=="IHDR"&&length!=13||type=="IEND"&&(length!=0||!hasData)||type=="IDAT"&&dataEnded)Fail();
            if(type!="IDAT"&&hasData)dataEnded=true;if(type=="IDAT")hasData=true;first=false;crc=0xffffffff;for(int n=4;n<8;n++)crc=Table[(crc^header[n])&255]^(crc>>8);left=length;at=0;expected=0;phase=left>0?2:3;continue;}
        if(phase==2){crc=Table[(crc^b)&255]^(crc>>8);if(type=="IHDR")ihdr[length-left]=b;if(--left==0){phase=3;at=0;}continue;}
        expected=(expected<<8)|b;if(++at<4)continue;if((crc^0xffffffff)!=expected)Fail();if(type=="IHDR"&&(Big(ihdr,0)!=width||Big(ihdr,4)!=height||ihdr[8]!=8||ihdr[9]!=6||ihdr[10]!=0||ihdr[11]!=0||ihdr[12]!=0))Fail();if(type=="IEND")ended=true;phase=1;at=0;
    }}
    public void Finish(){if(!ended)Fail();}
}
