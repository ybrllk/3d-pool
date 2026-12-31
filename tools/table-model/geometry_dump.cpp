#include "core/table_geometry.hpp"
#include "core/ruleset.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>
using namespace snooker;
// geometry_dump chinese|snooker|american 0|1|2: a table with Pro, Club or Standard pockets
int main(int n, char** a){ if(n<3) return 1; const std::string_view name=a[1]; const auto K=name=="snooker"?GameRulesetType::Snooker:name=="american"?GameRulesetType::NineBall:GameRulesetType::Heyball; TableGeometry g(tableSpecFor(K, K==GameRulesetType::Snooker?TableSizeOption::WPBSA_12ft:TableSizeOption{}, static_cast<PocketSize>(std::atoi(a[2])))); const auto& s=g.spec();
 printf("{\"corner\":%f,\"middle\":%f,\"w\":%f,\"l\":%f,\"ow\":%f,\"ol\":%f,\"top\":%f,\"floor\":%f,\"nose\":%f,\"r\":%f,\"head\":%f,\"foot\":%f,\n\"rails\":[",s.cornerMouthWidth,s.middleMouthWidth,s.playWidth,s.playLength,s.outerWidth,s.outerLength,s.railTopY,s.floorY,s.cushionHeight,s.ballRadius,s.headStringZ,s.footSpotZ);
 bool f=true; for(auto&r:g.rails()){printf("%s[%f,%f,%f,%f,%f,%f]",f?"":",",r.a.x,r.a.z,r.b.x,r.b.z,r.normal.x,r.normal.z);f=false;}
 printf("],\n\"knuckles\":["); f=true; for(auto&k:g.knuckles()){printf("%s[%f,%f,%f,%d]",f?"":",",k.center.x,k.center.z,k.radius,k.pocketIndex);f=false;}
 printf("],\n\"throats\":["); f=true; for(auto&k:g.throatWalls()){printf("%s[%f,%f,%f,%f,%f,%f,%d]",f?"":",",k.a.x,k.a.z,k.b.x,k.b.z,k.normal.x,k.normal.z,k.pocketIndex);f=false;}
 printf("],\n\"backs\":["); f=true; for(auto&k:g.pocketBackArcs()){printf("%s[%f,%f,%f,%f,%f,%f]",f?"":",",k.center.x,k.center.z,k.outwardDir.x,k.outwardDir.z,k.radius,k.halfAngle);f=false;}
 printf("],\n\"pockets\":["); f=true; for(auto&k:g.pockets()){printf("%s[%f,%f,%f,%f,%f,%d]",f?"":",",k.mouthCenter.x,k.mouthCenter.z,k.dropCenter.x,k.dropCenter.z,k.dropRadius,k.isCorner);f=false;}
 auto st=K==GameRulesetType::Snooker?g.createSnookerRack():K==GameRulesetType::NineBall?g.createNineBallRack(3,true):g.createHeyballRack(3); printf("],\n\"balls\":["); f=true; for(auto&b:st.balls){ if(!b.inTable) continue;printf("%s[%d,%f,%f]",f?"":",",(int)b.id,b.pos.x,b.pos.z);f=false;} printf("]}\n"); }
