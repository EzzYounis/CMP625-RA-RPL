#pragma once
#include <string>
#include <cmath>
inline int gateIndex(int node,int kind,int source,int hops,double now) {
    if(now<300.0 || now>=390.0) return -1;
    int i=int(std::floor(now))-300;
    if(node==22 && kind==1 && source==1) return i;
    if(node==1 && kind==2 && source==22 && hops==1) return 90+i;
    // Other first-hop paths share a separate impairment schedule.
    if(node==22 && kind==1 && source!=1) return 180+i;
    if(node!=1 && kind==2 && source==22 && hops==1) return 270+i;
    return -1;
}
