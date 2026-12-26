// Frozen upstream v0.3.0 implementation for byte-for-byte regression and performance comparison.
#include "../src/ini_text.h"
#include "fixtures/ini_text_upstream.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <algorithm>
std::string read(const char* file) {
    std::ifstream in(file,std::ios::binary); assert(in);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
int main(int argc,char**) {
    const auto en = read("bin/DesktopTilt.en.ini"), zh=read("bin/DesktopTilt.ini");
    std::mt19937 gen(1947);
    const std::vector<std::string> fragments = {"",";comment","# comment","hotkey = ","hotkey = Win+Tab, Win+Shift+Q, Ctrl+Alt+M","key_left = X",
        "key_desk_left = X","key_right = B","take_win_tab = 0","abc = xyz"," = empty key","key_left = \tx  # c","\r","language = zh",
        "hotkey_spare = A","a = 1;a2",std::string("key_up = A\0B",12),"\t","\xef\xbb\xbf","key_choose = Return","unknown = ???"};
    for(int i=0;i<6000;++i) {
        std::string old= i%3==0 ? "\xef\xbb\xbf" : "", fresh;
        for(int j=0,n=gen()%35;j<n;++j) old+=fragments[gen()%fragments.size()]+(gen()%2?"\n":"\r\n");
        if(i%3==0) fresh=en; else if(i%3==1) fresh=zh;
        else for(int j=0,n=gen()%25;j<n;++j) fresh+=fragments[gen()%fragments.size()]+(gen()%2?"\n":"\r\n");
        if(i%2) old+=fragments[gen()%fragments.size()];
        bool b1,c1,b2,c2;
        assert(IniTextUpstream::Lines(old,&b1,&c1)==IniText::Lines(old,&b2,&c2) && b1==b2 && c1==c2);
        if(IniTextUpstream::Merge(old,fresh)!=IniText::Merge(old,fresh)) {
            std::cerr<<"Mismatch case "<<i<<"\n";return 1;
        }
    }
    std::cout<<"PASS: 6,000 deterministic differential cases, exact bytes equal to upstream v0.3.0.\n";
    if(argc<2) return 0;
    std::string large="hotkey=Win+Tab, Ctrl+Alt+B\n";
    for(unsigned i=0;i<150000;++i) large+="obsolete_"+std::to_string(i)+" = 0123456\n";
    large+="enter_ms=444\n";
    assert(large.size()<4*1024*1024);
    auto timed=[&](auto merge){auto start=std::chrono::steady_clock::now();auto result=merge(large,en);auto end=std::chrono::steady_clock::now();return std::pair{result,std::chrono::duration<double,std::milli>(end-start).count()};};
    std::vector<double> oldTimes,newTimes;
    for(int i=0;i<3;++i){
        auto a=timed(IniTextUpstream::Merge),b=timed(IniText::Merge);
        assert(a.first==b.first);oldTimes.push_back(a.second);newTimes.push_back(b.second);
    }
    std::sort(oldTimes.begin(),oldTimes.end());std::sort(newTimes.begin(),newTimes.end());
    std::cout<<"INI merge benchmark: "<<large.size()<<" bytes, 150000 obsolete keys, median 3 runs, upstream="<<oldTimes[1]<<" ms, candidate="<<newTimes[1]<<" ms, ratio="<<oldTimes[1]/newTimes[1]<<"x (Linux CPU only, not renderer FPS).\n";
}
