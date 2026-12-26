#include <string>
#include <omnetpp.h>
#include "inet/common/InitStages.h"
#include "inet/common/packet/Packet.h"
#include "inet/common/packet/chunk/BytesChunk.h"
#include "inet/transportlayer/contract/udp/UdpSocket.h"
#include "inet/networklayer/common/L3AddressResolver.h"
#include "inet/mobility/contract/IMobility.h"
#include "Policy.h"
#include "Gate.h"
#include <fstream>
#include <memory>
#include <vector>
#include <algorithm>
#include <cmath>
using namespace omnetpp;
using namespace inet;

class FactoryApp : public cSimpleModule {
    int id=-1, parent=-1, rank=65535, tick=0;
    int advertised[10]{},last[10]{};
    int seen[10][12]{};
    std::unique_ptr<Policy> rule;
    int received[10]{};
    std::string mask;
    UdpSocket sock;
    cMessage *timer=nullptr;
    std::ofstream out;
    int tier(int i) const {return i==0?0:i>=10?3:(i==1||i==3||i==7||i==9)?2:1;}
    void emitRow(const char *event,int src,int seq,int arg,int value) {
        out<<simTime().dbl()<<","<<id<<","<<event<<","<<src<<","<<seq<<","<<arg<<","<<value<<"\n";
    }
    void sendFrame(int dst,int kind,int src,int seq,int value,int size) {
        std::vector<uint8_t> b(size,0);
        b[0]=kind;b[1]=src;b[2]=seq>>8;b[3]=seq&255;b[4]=value>>8;b[5]=value&255;
        auto pkt=new Packet(kind==1?"advert":"sample");
        pkt->insertAtBack(makeShared<BytesChunk>(b));
        L3Address dest;
        if(dst<0)dest=L3Address("255.255.255.255");
        else dest=L3AddressResolver().addressOf(getParentModule()->getParentModule()->getSubmodule("node",dst));
        sock.sendTo(pkt,dest,6250);
    }
    void selectLink() {
        int cost[10], ranks[10], hitsById[10];
        for(int i=0;i<10;i++){
            int hits=0;
            for(int j=1;j<=10;j++) if(tick>=j && seen[i][(tick-j)%12]==tick-j+1)hits++;
            hitsById[i]=hits;
            cost[i]=(!hits||tick-last[i]>par("maxAge").intValue()||tier(i)>=tier(id))?65535:
                int(std::lround(128.0*std::min(tick,10)/hits));
            ranks[i]=advertised[i];
        }
        int before=parent;
        if(id>=10 && before>=0 && cost[before]<=512 && cost[before]+ranks[before]<=32768){
            int best=65535;
            for(int i=0;i<10;i++)
                if(i!=before && cost[i]<=512 && cost[i]+ranks[i]<=32768 &&
                   cost[i]+ranks[i]<best)best=cost[i]+ranks[i];
            if(best<65535)emitRow("choice",before,tick,cost[before],cost[before]+ranks[before]-best);
        }
        rule->observe(hitsById,tick);
        parent=rule->choose((unsigned)simTime().inUnit(SIMTIME_MS),cost,ranks);
        if(rule->accelerated())emitRow("raSwitch",id,tick,before,parent);
        rank=parent<0?65535:cost[parent]+ranks[parent];
        if(before>=0 && (parent!=before || cost[before]>128)){
            emitRow("prior",before,tick,tick-last[before],hitsById[before]);
            emitRow("priorMetric",before,tick,cost[before],ranks[before]);
            if(parent>=0)emitRow("chosenMetric",parent,tick,cost[parent],ranks[parent]);
        }
        if(parent!=before)emitRow("parent",id,tick,before,parent);
        emitRow("state",id,tick,parent,parent<0?65535:cost[parent]);
    }
    void step() {
        if(id==0)rank=128;
        else selectLink();
        if(id<10) {
            sendFrame(-1,1,id,tick,rank,12);
            emitRow("beacon",id,tick,parent,rank);
        } else {
            int period=id>=22?1:(id-10)%3==0?3:(id-10)%3==1?5:10;
            if(tick>=60 && tick<1260 && (tick-60+id)%period==0){
                emitRow("slot",id,tick,parent,rank);
                if(parent>=0)sendFrame(parent,2,id,tick,1,24);
            }
        }
        {
            auto mob=check_and_cast<IMobility *>(getParentModule()->getSubmodule("mobility"));
            auto pos=mob->getCurrentPosition();
            emitRow("position",id,tick,int(std::lround(pos.x*100)),int(std::lround(pos.y*100)));
        }
        if(++tick<1260)scheduleAt(simTime()+1,timer);
    }
  protected:
    void refreshDisplay() const override {
        if(id<0) return;
        auto& d=getParentModule()->getDisplayString();
        std::string label=id==0?"Gateway":(id<10?"Relay":"Sensor")+std::string(parent<0?" (joining)":" via ")+(parent<0?std::string():std::to_string(parent));
        d.setTagArg("t",0,label.c_str());
        d.setTagArg("t",1,"t");
        d.setTagArg("t",2,id==0?"red":id<10?"blue":"darkgreen");
    }
    int numInitStages() const override {return NUM_INIT_STAGES;}
    void initialize(int stage) override {
        if(stage!=INITSTAGE_APPLICATION_LAYER)return;
        id=getParentModule()->getIndex();
        mask=par("lossMask").stringValue();
        if(!mask.empty() && mask.size()!=360)throw cRuntimeError("Bad loss mask");
        int m=par("mode").intValue();
        rule.reset(m==0?makeStock():m==1?makeV1():m==2?makeV2():m==3?makeV3():makeRA());
        out.open(std::string(par("outfile").stringValue())+"-"+std::to_string(id)+".csv");
        if(!out)throw cRuntimeError("Cannot write event log");
        out.precision(12);
        auto ipv4=getParentModule()->getSubmodule("ipv4");
        auto core=ipv4 ? ipv4->getSubmodule("ip") : nullptr;
        if(core && core->hasPar("limitedBroadcast")){
            bool enabled=core->par("limitedBroadcast").boolValue();
            emitRow("limitedBroadcast",id,0,enabled,0);
            if(!enabled)throw cRuntimeError("IPv4 limited broadcast disabled");
        }
        sock.setOutputGate(gate("socketOut"));sock.bind(6250);sock.setBroadcast(true);
        timer=new cMessage("tick");
        scheduleAt(SimTime(1.0+(id>=10?(id-10)*0.024:0.90-id*0.03)),timer);
    }
    void handleMessage(cMessage *msg) override {
        if(msg==timer){step();return;}
        auto pkt=dynamic_cast<Packet *>(msg);
        if(pkt && pkt->getDataLength()>=B(6)){
            auto chunk=pkt->peekAtFront<BytesChunk>();
            const auto &b=chunk->getBytes();
            int src=b[1], seq=b[2]*256+b[3], val=b[4]*256+b[5];
            int k=gateIndex(id,b[0],src,val,simTime().dbl());
            if(k>=0 && !mask.empty()){
                bool reject=mask.at(k)=='1';
                emitRow("gate",src,seq,k,int(reject));
                if(reject){delete msg;return;}
            }
            if(b[0]==1 && src<10){
                if(++received[src]==1)emitRow("heard",src,seq,val,0);
            }
            if(b[0]==1 && src<10 && tier(src)<tier(id)){
                if(seq>=tick-10 && seq>=last[src]){
                    seen[src][seq%12]=seq+1;last[src]=seq;advertised[src]=val;
                }
            }else if(b[0]==2 && src>=10 && src<30){
                if(id==0)emitRow("arrive",src,seq,val,0);
                else if(id<10 && parent>=0 && val<4){
                    emitRow("forward",src,seq,parent,val+1);
                    sendFrame(parent,2,src,seq,val+1,24);
                }
                else emitRow("drop",src,seq,parent,val);
            }
        }
        delete msg;
    }
    void finish() override {
        for(int i=0;i<10;i++)emitRow("beaconCount",i,tick,received[i],0);
        out.flush();
    }
  public:
    ~FactoryApp() override {if(timer)cancelAndDelete(timer);}
};
Define_Module(FactoryApp);
