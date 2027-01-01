template<class Add,class Number>
void cinemaTools(Add add,Number number,bool writing){
 Json track={{"type","string"},{"enum",{"intro","outro","dialogue"}}};
 if(!writing){
  add("cinematic_list","List up to 16 shots or dialogue lines.",{{"track",track},{"offset",number(0,128)}},{"track"});
  return;
 }
 auto axis=number(-32768,32768,"number");
 add("cinematic_edit","Append, update or delete a shot or dialogue line. Index starts at zero. Omit index to append.",
 {{"track",track},{"index",number(0,127)},{"remove",{{"type","boolean"}}},
 {"x",axis},{"y",axis},{"z",axis},{"yaw",number(-360,360,"number")},{"pitch",number(-89,89,"number")},
 {"motion",{{"type","string"},{"enum",{"smooth","hold","linear"}}}},
 {"duration",{{"type","number"},{"minimum",0.25},{"maximum",120}}},
 {"delay",number(0,3600,"number")},{"event",number(-1,65535)},
 {"voice",{{"type","string"},{"maxLength",52}}},{"subtitle",{{"type","string"},{"maxLength",240}}}},{"track"});
}
Json cinemaCall(Cinema &cinema,int events,const string&name,const Json&args){
 int track=args.at("track")=="intro"?0:args.at("track")=="outro"?1:2;
 if(name=="cinematic_edit"){
  auto film=cinema.tracks();
  auto&shots=film[track];
  auto index=args.value("index",shots.size());
  if(index>shots.size())throw std::runtime_error("Missing shot");
  if(args.value("remove",false)){
   if(index==shots.size()||args.size()!=3)throw std::runtime_error("Select a shot");
   shots.erase(shots.begin()+index);
  }else{
   if(index==shots.size())shots.emplace_back();
   auto &s=shots[index];
   if(track==2){
    for(auto key:{"x","y","z","yaw","pitch","motion"})if(args.contains(key))throw std::runtime_error("Camera field on dialogue");
    s.delay=args.value("delay",s.delay);s.event=args.value("event",s.event);
   }else{
    if(args.contains("delay")||args.contains("event"))throw std::runtime_error("Dialogue field on shot");
    s.x=args.value("x",s.x);s.y=args.value("y",s.y);s.z=args.value("z",s.z);
    s.yaw=args.value("yaw",s.yaw);s.pitch=args.value("pitch",s.pitch);s.motion=args.value("motion",s.motion);
   }
   s.duration=args.value("duration",s.duration);
   s.voice=args.value("voice",s.voice);s.subtitle=args.value("subtitle",s.subtitle);
  }
  cinema.replace(std::move(film),events);
  return {{"index",index},{"total",cinema.tracks()[track].size()}};
 }
 const auto &shots=cinema.tracks()[track];
 auto rows=Json::array();
 size_t i=args.value("offset",0);
 for(;i<shots.size()&&rows.size()<16;++i){
  const auto&s=shots[i];
  Json row={{"index",i},{"duration",s.duration},{"voice",s.voice},{"subtitle",s.subtitle}};
  if(track==2)row.update({{"delay",s.delay},{"event",s.event}});
  else row.update({{"x",s.x},{"y",s.y},{"z",s.z},{"yaw",s.yaw},{"pitch",s.pitch},{"motion",s.motion}});
  rows.push_back(row);
 }
 return {{"rows",rows},{"total",shots.size()}};
}
