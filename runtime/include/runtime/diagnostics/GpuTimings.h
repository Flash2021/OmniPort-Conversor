#pragma once
// Sparse asynchronous GL_TIME_ELAPSED samples. Results are read only after
// GL_QUERY_RESULT_AVAILABLE; this collector never calls glFinish/glFlush.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
class Px21GpuTimingV20 {
 using Gen=void(*)(int,unsigned*);using Delete=void(*)(int,const unsigned*);
 using Begin=void(*)(unsigned,unsigned);using End=void(*)(unsigned);
 using Available=void(*)(unsigned,unsigned,int*);using Result=void(*)(unsigned,unsigned,uint64_t*);
 using CounterBits=void(*)(unsigned,unsigned,int*);
 struct Slot{unsigned id=0,category=0;uint64_t dispatch=0;bool pending=false;};
 std::array<Slot,32>slots{};Gen gen=nullptr;Delete del=nullptr;Begin begin=nullptr;End end=nullptr;Available available=nullptr;Result result=nullptr;FILE*log=nullptr;uint64_t dispatches=0,samples=0,dropped=0;bool enabled=false,inside=false;
 void poll(){for(auto&s:slots)if(s.pending){int ready=0;available(s.id,0x8867u,&ready);if(!ready)continue;uint64_t ns=0;result(s.id,0x8866u,&ns);std::fprintf(log,"{\"dispatch\":%llu,\"category\":%u,\"elapsedNs\":%llu}\n",(unsigned long long)s.dispatch,s.category,(unsigned long long)ns);s.pending=false;++samples;}}
 bool start(unsigned cat){if(!enabled||inside)return false;++dispatches;if((dispatches&63u)!=1u)return false;poll();for(auto&s:slots)if(!s.pending){s.pending=true;s.category=cat;s.dispatch=dispatches;begin(0x88bfu,s.id);inside=true;return true;}++dropped;return false;}
 void finish(){end(0x88bfu);inside=false;}
public:
 template<class Loader>void initialize(Loader load){const char*v=nullptr,*d=nullptr;if(!v||std::strcmp(v,"1")||!d||!*d)return;gen=reinterpret_cast<Gen>(load("glGenQueries"));del=reinterpret_cast<Delete>(load("glDeleteQueries"));begin=reinterpret_cast<Begin>(load("glBeginQuery"));end=reinterpret_cast<End>(load("glEndQuery"));available=reinterpret_cast<Available>(load("glGetQueryObjectiv"));result=reinterpret_cast<Result>(load("glGetQueryObjectui64v"));auto bits=reinterpret_cast<CounterBits>(load("glGetQueryiv"));if(!gen||!del||!begin||!end||!available||!result||!bits)return;int n=0;bits(0x88bfu,0x8864u,&n);if(n<=0)return;try{std::filesystem::create_directories(d);log=std::fopen((std::filesystem::path(d)/"PX21_GPU_TIMINGS_V20.jsonl").string().c_str(),"wb");}catch(...){return;}if(!log)return;std::array<unsigned,32>ids{};gen(32,ids.data());for(unsigned i=0;i<32;i++)slots[i].id=ids[i];enabled=true;}
 void shutdown(){if(!enabled)return;poll();std::array<unsigned,32>ids{};for(unsigned i=0;i<32;i++){ids[i]=slots[i].id;if(slots[i].pending)++dropped;}del(32,ids.data());std::fprintf(log,"{\"summary\":true,\"dispatches\":%llu,\"sampledDispatches\":%llu,\"dropped\":%llu,\"periodDispatches\":64,\"forcedWait\":false}\n",(unsigned long long)dispatches,(unsigned long long)samples,(unsigned long long)dropped);std::fclose(log);log=nullptr;enabled=false;}
 struct Scope {Px21GpuTimingV20*owner=nullptr;Scope(Px21GpuTimingV20&o,unsigned category){if(o.start(category))owner=&o;}~Scope(){if(owner)owner->finish();}};
};
