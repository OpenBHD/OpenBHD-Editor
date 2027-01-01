#include "campaign.hpp"
#include "document.hpp"
#include "platform.hpp"
#include "view.hpp"
#include <sys/resource.h>
#include <iostream>
#include <chrono>
#include <algorithm>
#include <cstdlib>
using Clock=std::chrono::steady_clock;
static void sample(const char* name){
 rusage stats{};getrusage(RUSAGE_SELF,&stats);
 std::cout<<name<<" peak KiB "<<stats.ru_maxrss<<" CPU ms "<<stats.ru_utime.tv_sec*1000+stats.ru_utime.tv_usec/1000<<" minor faults "<<stats.ru_minflt<<" disk blocks written "<<stats.ru_oublock<<"\n";
}
int main(int argc,char**argv){
 if(argc<3)return 2;
 auto frames=argc==4?std::clamp(std::atoi(argv[3]),10,1000):90;
 sample("Before import");
 editor::Document d;View v;
 if(!importCampaign(argv[1],argv[2],d,v))return 1;
 int index=-1;
 for(const auto&o:d.objects()){++index;if(o.type==6001){v.focus(o.x,o.y,o.z);break;}}
 Canvas c{1152,720,std::vector<uint32_t>(1152*720)};
 sample("Scene loaded");
 for(int pass=0;pass<2;++pass){
  std::vector<double> times;
  for(int i=0;i<frames;i++){
    if(pass==0)v.yaw=30.+i*.5;
    auto start=Clock::now();
    v.draw(c,0,0,c.w,c.h,d,index);
    times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
  }
  std::sort(times.begin(),times.end());
  sample(pass?"Static":"Orbit");
  std::cout<<"Frame ms median "<<times[times.size()/2]<<" p95 "<<times[times.size()*95/100]<<"\n";
 }
}
