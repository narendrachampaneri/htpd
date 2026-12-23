// judge_all FILE.pdf : per page and font every different (code, box): what it can be, what it is read as
#include <cstdio>
#include <format>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <algorithm>
#include "htpd/pdf_reader.hpp"
int main(int, char** v){ auto pdf=htpd::PdfDocument::open(v[1]); if(!pdf) return 1;
 for(int p=0;p<pdf->page_count();++p){ auto cs=pdf->drawn_characters(p); if(!cs) continue;
  for(auto& c:*cs){ if(!c.picture||c.code==0) { std::puts(std::format("{} {} {:x} seen",p,c.font.empty()?"?":c.font,(unsigned)c.code).c_str()); continue; }
   auto l=htpd::signs::look(*c.picture); float claimed=0; for(auto&[ch,q]:l) if(ch==c.code) claimed=q; std::ranges::sort(l,[](auto&a,auto&b){return a.second>b.second;});
   auto r=htpd::signs::read(*c.picture,c.code);
   std::puts(std::format("{} {} {:x} new {:x} {:.3f} {:x} {:.2f} {:x} {:.2f} {}",p,c.font.empty()?"?":c.font,(unsigned)c.code,(unsigned)r.sign,claimed,(unsigned)l[0].first,l[0].second,(unsigned)l[1].first,l[1].second,r.letter?1:0).c_str()); } } }
