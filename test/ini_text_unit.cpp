// Uses the actual source parser/merger on Linux, not a second implementation.
#include "../src/ini_text.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
static std::string read(const char* file) {
    std::ifstream in(file,std::ios::binary); assert(in);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static std::string get(const std::vector<std::string>& lines,const std::string& key) {
    std::string v="<absent>"; IniText::Find(lines,key,v);return v;
}
int main() {
    const auto zh = read("bin/DesktopTilt.ini"), en=read("bin/DesktopTilt.en.ini");
    auto keys=[](const std::string& s){ std::map<std::string,std::string> m; std::string k,v; for(auto& l:IniText::Lines(s)) if(IniText::Split(l,k,v)) assert(m.emplace(k,v).second); return m; };
    auto z=keys(zh), e=keys(en); assert(z==e);
    assert(z.at("capture_budget_mib")=="512" && z.at("inactive_card_update_ms")=="200" && z.at("idle_release_s")=="60");
    bool bom=false, crlf=false;
    auto v=IniText::Lines("\xef\xbb\xbf# Comment\r\na = 1\r\nb = 2 # keep\r\na = 3 ; last\r\n",&bom,&crlf);
    assert(bom && crlf && get(v,"a")=="3" && get(v,"b")=="2");
    IniText::Put(v,{}, "a","44");
    assert(get(v,"a")=="44" && get(v,"b")=="2" && v[0]=="# Comment" && v[1]=="a = 1" && v[3].find("; last")!=std::string::npos);
    IniText::Put(v,{}, "b","5");assert(v[2].find("# keep")!=std::string::npos);
    std::string old = "enter_ms = 333\nkey_up = I\nunknown_field = 123\nhotkey = Win+Tab, Win+Shift+Q, Ctrl+Alt+D\n";
    auto m = IniText::Lines(IniText::Merge(old,zh));
    assert(get(m,"enter_ms")=="333" && get(m,"key_up")=="I" && get(m,"unknown_field")=="<absent>" && get(m,"take_win_tab")=="1" && get(m,"hotkey")=="Win+Shift+Q" && get(m,"hotkey_spare")=="Ctrl+Alt+D");
    m=IniText::Lines(IniText::Merge("hotkey = Ctrl+Alt+X, Ctrl+Alt+Y\n",en));
    assert(get(m,"take_win_tab")=="0" && get(m,"hotkey")=="Ctrl+Alt+X" && get(m,"hotkey_spare")=="Ctrl+Alt+Y");
    // Shared legacy parsing keeps only the first two keys, but still notices Win+Tab
    // anywhere in the old list, including long lists and empty fields.
    auto legacy=IniText::ParseLegacyKeys(" ,Ctrl+A, , Ctrl+B,Ctrl+C,Win+Tab,");
    assert(legacy.list && legacy.tab && legacy.first=="Ctrl+A" && legacy.second=="Ctrl+B");
    auto single=IniText::ParseLegacyKeys("Ctrl+A");
    assert(!single.list && !single.tab && single.first.empty());
    std::string many="Ctrl+A,Ctrl+B,"; for(int i=0;i<100000;++i) many+="Ctrl+C,";
    many+="Win+Tab"; legacy=IniText::ParseLegacyKeys(many);
    assert(legacy.list && legacy.tab && legacy.first=="Ctrl+A" && legacy.second=="Ctrl+B");
    // More than a traditional fixed line buffer: a comment cannot masquerade as a config entry.
    std::string longcomment="# "+std::string(2048,'x')+"hotkey = BAD\n";
    m=IniText::Lines(IniText::Merge(longcomment,en)); assert(get(m,"hotkey")==e.at("hotkey"));
    // Repeated independent edits preserve all unrelated values and use the last value.
    std::mt19937 gen(420);
    v=IniText::Lines(en); const auto defaults=v; auto expected=e;
    for (int i=0;i<2000;++i) {
        auto it=expected.begin();std::advance(it,gen()%expected.size());
        const auto val=std::to_string(gen()%4096); IniText::Put(v,defaults,it->first,val);it->second=val;
    }
    for (const auto& [k,value]: expected) assert(get(v,k)==value);
    std::cout << "PASS: actual shared INI text parser, both languages, BOM/CRLF, last duplicate, comment preservation, migration, long lines, 2,000 deterministic merge edits.\n";
}
