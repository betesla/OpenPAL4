#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

// Baseline JFIF 4:4:4. Single interleaved scan, edge replication, no EXIF,
// one fixed prefix table per coefficient kind. No device encoder or JNI.
namespace pal4::presentation::jpeg {
using Bytes=std::vector<std::uint8_t>;
inline constexpr int zig[64]={
     0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
    12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
inline constexpr int quant[2][64]={
    {16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,
     14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,
     18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,
     49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99},
    {17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,
     24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99}};

class Bits {
    Bytes& dest_;
    unsigned data_{},count_{};
public:
    explicit Bits(Bytes& dest):dest_(dest){}
    void put(unsigned value,unsigned n){
        data_=(data_<<n) | value;
        count_+=n;
        while(count_>=8){
            count_-=8;
            auto byte=static_cast<std::uint8_t>(data_>>count_);
            dest_.push_back(byte);
            if(byte==255)dest_.push_back(0);
        }
    }
    void value(int v,int run=-1){
        unsigned size=0;
        for(int x=std::abs(v);x;x>>=1)++size;
        if(run<0)put(size,4);
        else put(2+10*run+size-1,8);
        put(v>=0?v:v+(1<<size)-1,size);
    }
    void finish(){if(count_)put((1u<<(8-count_))-1u,8-count_);}
};
inline Bytes encode(int width,int height,std::span<const std::uint8_t> rgba,int quality){
    if(width<1 || width>16384 || height<1 || height>16384 ||
       rgba.size()!=std::size_t(width)*height*4u || quality<1 || quality>100)
        throw std::invalid_argument("invalid JPEG input");
    Bytes out;
    auto byte=[&](int v){out.push_back(static_cast<std::uint8_t>(v));};
    auto word=[&](int v){byte(v>>8);byte(v);};
    auto marker=[&](int tag,int n){byte(255);byte(tag);word(n);};
    word(0xffd8);
    marker(0xe0,16);
    for(auto v:{'J','F','I','F'})byte(v);
    byte(0);word(0x0101);byte(0);word(1);word(1);byte(0);byte(0);
    int step[2][64];
    const int scale=quality<50?5000/quality:200-quality*2;
    marker(0xdb,132);
    for(int t=0;t<2;t++){
        byte(t);
        for(int k:zig)byte(step[t][k]=std::clamp((quant[t][k]*scale+50)/100,1,255));
    }
    marker(0xc0,17);byte(8);word(height);word(width);byte(3);
    for(int c=0;c<3;c++){byte(c+1);byte(0x11);byte(c!=0);}
    // Canonical Huffman codes: DC category == four-bit code. AC uses
    // eight-bit code 0 for EOB, 1 for ZRL, then run*10+size+1.
    marker(0xc4,210);byte(0);
    for(int n=1;n<=16;n++)byte(n==4?12:0);
    for(int n=0;n<12;n++)byte(n);
    byte(0x10);
    for(int n=1;n<=16;n++)byte(n==8?162:0);
    byte(0);byte(0xf0);
    for(int run=0;run<16;run++)for(int n=1;n<=10;n++)byte(run*16+n);
    marker(0xda,12);byte(3);
    for(int c=1;c<=3;c++){byte(c);byte(0);}
    byte(0);byte(63);byte(0);

    float basis[8][8];
    for(int u=0;u<8;u++)for(int x=0;x<8;x++)
        basis[u][x]=(u?0.5f:0.35355339f)*std::cos((2*x+1)*u*0.196349540849362f);
    Bits stream(out);
    int last[3]{};
    for(int by=0;by<height;by+=8)for(int bx=0;bx<width;bx+=8){
        float samples[3][8][8];
        for(int y=0;y<8;y++)for(int x=0;x<8;x++){
            const auto i=(std::min(height-1,by+y)*width+std::min(width-1,bx+x))*4;
            const float r=rgba[i],g=rgba[i+1],b=rgba[i+2];
            samples[0][y][x]=0.299f*r+0.587f*g+0.114f*b-128;
            samples[1][y][x]=-0.168736f*r-0.331264f*g+0.5f*b;
            samples[2][y][x]=0.5f*r-0.418688f*g-0.081312f*b;
        }
        for(int c=0;c<3;c++){
            float rows[8][8]{};
            for(int y=0;y<8;y++)for(int u=0;u<8;u++)for(int x=0;x<8;x++)
                rows[y][u]+=samples[c][y][x]*basis[u][x];
            int zeros=0;
            for(int k:zig){
                float coefficient=0;
                for(int y=0;y<8;y++)coefficient+=rows[y][k%8]*basis[k/8][y];
                int v=static_cast<int>(std::lround(coefficient/step[c!=0][k]));
                if(k==0){
                    v=std::clamp(v,-1024,1023);
                    stream.value(v-last[c]);last[c]=v;
                }else if(!v)++zeros;
                else{
                    while(zeros>=16){stream.put(1,8);zeros-=16;}
                    stream.value(std::clamp(v,-1023,1023),zeros);
                    zeros=0;
                }
            }
            if(zeros)stream.put(0,8);
        }
    }
    stream.finish();word(0xffd9);
    return out;
}
} // namespace pal4::presentation::jpeg
