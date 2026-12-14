#include "texture.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
namespace ep45::client::resources {
namespace {
using View=std::span<const std::uint8_t>;
using Pixel=std::array<std::uint8_t,4>;
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint32_t u32(View v,std::size_t p){
    return std::uint32_t(v[p])|(std::uint32_t(v[p+1])<<8)|(std::uint32_t(v[p+2])<<16)|(std::uint32_t(v[p+3])<<24);
}
unsigned u16(View v,std::size_t p){return unsigned(v[p])|(unsigned(v[p+1])<<8);}
constexpr std::uint32_t tag(char a,char b,char c,char d){
    return std::uint32_t(a)|(std::uint32_t(b)<<8)|(std::uint32_t(c)<<16)|(std::uint32_t(d)<<24);
}
Pixel rgb565(unsigned c){
    auto r=(c>>11)&31,g=(c>>5)&63,b=c&31;
    return {static_cast<std::uint8_t>((r<<3)|(r>>2)),static_cast<std::uint8_t>((g<<2)|(g>>4)),
            static_cast<std::uint8_t>((b<<3)|(b>>2)),255};
}
Pixel blend(const Pixel& a,const Pixel& b,unsigned x,unsigned y,unsigned d){
    Pixel p{};for(unsigned i=0;i<3;++i)p[i]=static_cast<std::uint8_t>((a[i]*x+b[i]*y)/d);
    p[3]=255;return p;
}
std::array<Pixel,16> block(View v,TextureFormat f){
    const bool bc1=f==TextureFormat::bc1;
    const std::size_t start=bc1?0:8;
    const auto a=u16(v,start),b=u16(v,start+2);
    std::array<Pixel,4> palette{rgb565(a),rgb565(b),{},{}};
    if(a>b||!bc1){palette[2]=blend(palette[0],palette[1],2,1,3);palette[3]=blend(palette[0],palette[1],1,2,3);}
    else{palette[2]=blend(palette[0],palette[1],1,1,2);palette[3]={0,0,0,0};}
    const auto indices=u32(v,start+4);
    std::array<Pixel,16> pixels{};
    for(unsigned i=0;i<16;++i)pixels[i]=palette[(indices>>(2*i))&3];
    if(f==TextureFormat::bc2){
        for(unsigned i=0;i<16;++i)pixels[i][3]=static_cast<std::uint8_t>(((v[i/2]>>(4*(i%2)))&15)*17);
    }else if(f==TextureFormat::bc3){
        std::array<unsigned,8> alpha{v[0],v[1]};
        if(alpha[0]>alpha[1])for(unsigned i=1;i<=6;++i)alpha[i+1]=((7-i)*alpha[0]+i*alpha[1])/7;
        else{
            for(unsigned i=1;i<=4;++i)alpha[i+1]=((5-i)*alpha[0]+i*alpha[1])/5;
            alpha[6]=0;alpha[7]=255;
        }
        std::uint64_t bits=0;for(unsigned i=0;i<6;++i)bits|=std::uint64_t(v[2+i])<<(8*i);
        for(unsigned i=0;i<16;++i)pixels[i][3]=static_cast<std::uint8_t>(alpha[(bits>>(3*i))&7]);
    }
    return pixels;
}
std::uint64_t mip_size(std::uint32_t w,std::uint32_t h,unsigned block_bytes){
    return block_bytes?std::uint64_t((w+3)/4)*((h+3)/4)*block_bytes:std::uint64_t(w)*h*4;
}
}
const char* format_name(TextureFormat f) noexcept{
    switch(f){case TextureFormat::bc1:return "DXT1";case TextureFormat::bc2:return "DXT3";case TextureFormat::bc3:return "DXT5";case TextureFormat::bgra8:return "BGRA8";case TextureFormat::rgba8:return "RGBA8";}
    return "unknown";
}
Texture decode_dds(View v){
    need(v.size()>=128&&u32(v,0)==tag('D','D','S',' ')&&u32(v,4)==124&&u32(v,76)==32,"Invalid DDS header");
    const auto flags=u32(v,8),pf=u32(v,80),caps2=u32(v,112);
    need((flags&0x1007)==0x1007&&caps2==0&&u32(v,24)<=1,"Unsupported DDS topology");
    Texture t;t.height=u32(v,12);t.width=u32(v,16);t.mips=(flags&0x20000)?u32(v,28):1;
    need(t.width&&t.height&&t.width<=4096&&t.height<=4096,"DDS dimensions outside decoder limit");
    unsigned max_mips=1;for(auto n=std::max(t.width,t.height);n>1;n/=2)++max_mips;
    need(t.mips>=1&&t.mips<=max_mips,"Invalid DDS mip count");
    unsigned block_bytes=0;
    if(pf&4){
        switch(u32(v,84)){
        case tag('D','X','T','1'):t.format=TextureFormat::bc1;block_bytes=8;break;
        case tag('D','X','T','3'):t.format=TextureFormat::bc2;block_bytes=16;break;
        case tag('D','X','T','5'):t.format=TextureFormat::bc3;block_bytes=16;break;
        default:throw std::runtime_error("Unsupported DDS FourCC");
        }
        if(flags&0x80000)need(u32(v,20)==mip_size(t.width,t.height,block_bytes),"Invalid DDS linear size");
    }else{
        need((pf&0x40)&&u32(v,88)==32&&u32(v,108)&0x1000,"Unsupported DDS pixel format");
        const auto r=u32(v,92),g=u32(v,96),b=u32(v,100),a=u32(v,104);
        need(g==0xff00&&a==0xff000000&&((r==0xff&&b==0xff0000)||(r==0xff0000&&b==0xff)),"Unsupported DDS channel masks");
        t.format=r==0xff?TextureFormat::rgba8:TextureFormat::bgra8;
        if(flags&8)need(u32(v,20)==t.width*4,"Padded DDS pitch unsupported");
    }
    std::uint64_t size=128;
    for(unsigned i=0;i<t.mips;++i)size+=mip_size(std::max(1U,t.width>>i),std::max(1U,t.height>>i),block_bytes);
    need(size==v.size(),"DDS payload size or mip chain mismatch");
    t.rgba.resize(std::size_t(t.width)*t.height*4);
    if(!block_bytes){
        for(std::size_t i=0;i<t.rgba.size();i+=4){
            t.rgba[i]=v[128+i+(t.format==TextureFormat::bgra8?2:0)];t.rgba[i+1]=v[129+i];
            t.rgba[i+2]=v[128+i+(t.format==TextureFormat::bgra8?0:2)];t.rgba[i+3]=v[131+i];
        }
    }else{
        std::size_t pos=128;
        for(unsigned y=0;y<t.height;y+=4)for(unsigned x=0;x<t.width;x+=4){
            const auto pixels=block(v.subspan(pos,block_bytes),t.format);pos+=block_bytes;
            for(unsigned dy=0;dy<4&&y+dy<t.height;++dy)for(unsigned dx=0;dx<4&&x+dx<t.width;++dx){
                const auto offset=(std::size_t(y+dy)*t.width+x+dx)*4;
                std::copy(pixels[dy*4+dx].begin(),pixels[dy*4+dx].end(),t.rgba.begin()+offset);
            }
        }
    }
    return t;
}

Texture decode_tga(View v){
    need(v.size()>=18,"Truncated TGA header");
    const unsigned type=v[2],depth=v[16],descriptor=v[17];
    need(v[1]==0&&(type==2||type==10)&&(depth==24||depth==32),
         "Unsupported TGA image type or pixel depth");
    need((descriptor&0xc0)==0&&((descriptor&15)==0||(depth==32&&(descriptor&15)==8)),
         "Unsupported TGA descriptor");
    Texture t;t.width=u16(v,12);t.height=u16(v,14);t.mips=1;t.format=TextureFormat::rgba8;
    need(t.width&&t.height&&t.width<=4096&&t.height<=4096,"TGA dimensions outside decoder limit");
    std::size_t pos=18+v[0],written=0;
    const std::size_t total=std::size_t(t.width)*t.height,step=depth/8;
    need(pos<=v.size(),"Truncated TGA ID");
    t.rgba.resize(total*4);
    auto pixel=[&](){
        need(step<=v.size()-pos,"Truncated TGA pixel");
        Pixel p{v[pos+2],v[pos+1],v[pos],255};
        if(depth==32&&(descriptor&15)==8)p[3]=v[pos+3];
        pos+=step;return p;
    };
    auto emit=[&](const Pixel& p){
        auto x=written%t.width,y=written/t.width;
        if(descriptor&0x10)x=t.width-1-x;
        if(!(descriptor&0x20))y=t.height-1-y;
        const auto offset=(y*t.width+x)*4;
        std::copy(p.begin(),p.end(),t.rgba.begin()+offset);++written;
    };
    while(written<total){
        if(type==2){emit(pixel());continue;}
        need(pos<v.size(),"Truncated TGA packet");
        const auto header=v[pos++];const std::size_t count=(header&127)+1;
        need(count<=total-written,"TGA packet exceeds image");
        if(header&128){const auto p=pixel();for(std::size_t i=0;i<count;++i)emit(p);}
        else for(std::size_t i=0;i<count;++i)emit(pixel());
    }
    // TGA 2.0 may contain extension/developer areas and a footer.
    return t;
}
}
