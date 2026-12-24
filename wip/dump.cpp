#include "core/map_slab.h"
#include <cstdio>
#include <cstdlib>
int main(int c,char**v){ // type seed size rooms
 dnd::GenOptions o; o.type=*dnd::mapTypeFromKey(v[1]); o.seed=(unsigned)atoi(v[2]); o.width=o.height=atoi(v[3]); o.rooms=atoi(v[4]);
 auto m=dnd::generateMap(o); auto s=dnd::buildMapSlab(m);
 if(c>5){auto px=dnd::renderGeneratedMap(m,24); auto png=dnd::encodePng(px,m.width*24,m.height*24); FILE*f=fopen(v[5],"wb"); fwrite(png.data(),1,png.size(),f); fclose(f);}
 fprintf(stderr,"%s %s seed %s: %zu parts %dx%d skipped %zu secrets %zu\n",v[1],m.variant.c_str(),v[2],s.parts.size(),s.columns,s.rows,s.skipped.size(),s.secrets.size()); fprintf(stderr,"%s\n",m.kind.c_str());
 for(auto&p:s.parts) printf("%d %d %d %d %s\n",p.x,p.y,p.w,p.h,p.code.c_str());}
