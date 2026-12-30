#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
int main(int argc,char** argv){
    if(argc!=3)return 1;
    std::ifstream in(argv[1]);std::string src((std::istreambuf_iterator<char>(in)),{});
    std::ofstream out(argv[2]);
    for(auto stage:{"vs","ps"}){
        ID3DBlob *blob=nullptr,*err=nullptr;
        std::string profile=std::string(stage)+"_4_0";
        auto hr=D3DCompile(src.data(),src.size(),nullptr,nullptr,nullptr,stage,profile.c_str(),D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&err);
        if(err){fprintf(stderr,"%s\n",(char*)err->GetBufferPointer());err->Release();}
        if(FAILED(hr))return 1;
        out<<"static const unsigned char "<<stage<<"Code[]={";
        for(size_t i=0;i<blob->GetBufferSize();++i){
            if(i%32==0)out<<"\n";
            out<<unsigned(((unsigned char*)blob->GetBufferPointer())[i])<<",";
        }
        out<<"};\n";blob->Release();
    }
    return !out;
}
