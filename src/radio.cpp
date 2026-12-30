// Poll the adapter in the foreground. No serial IRQ or audio timer is borrowed.
#include "rfu/LinkRawWireless.hpp"
using RF=LinkRawWireless;
inline void* operator new(__SIZE_TYPE__,void*p)noexcept{return p;}
alignas(RF) static unsigned char storage[sizeof(RF)];
static RF* dev;
static unsigned phase,guest,attempts;
static constexpr unsigned GAME=0x4d56;
extern "C" void radio_stop(){
 if(dev){dev->deactivate();dev->~RF();dev=nullptr;}
 phase=0;
}
extern "C" int radio_open(unsigned join){
 radio_stop();guest=join;
 dev=new(storage) RF{};
 if(!dev->activate()||!dev->setup(join?5:2))return 0;
 phase=1;
 return join?dev->broadcastReadStart():(dev->broadcast("MSLUG","P1",GAME)&&dev->startHost());
}
extern "C" int radio_ready(){
 if(!phase)return -1;
 if(phase==3)return 1;
 if(!guest){
  RF::PollConnectionsResponse r{};
  if(!dev->pollConnections(r))return -1;
  if(!r.connectedClientsSize)return 0;
  if(r.connectedClientsSize!=1||r.connectedClients[0].clientNumber!=0||!dev->endHost(r))return -1;
 }else if(phase==1){
  RF::BroadcastReadPollResponse r{};
  if(!dev->broadcastReadPoll(r))return -1;
  for(unsigned i=0;i<r.serversSize;i++){
   auto& s=r.servers[i];
   if(s.gameId!=GAME||s.isFull()||s.gameName[0]!='M'||s.gameName[1]!='S'||s.gameName[2]!='L'||s.gameName[3]!='U'||s.gameName[4]!='G'||s.gameName[5])continue;
   if(!dev->broadcastReadEnd()||!dev->connect(s.id))return -1;
   phase=2;attempts=0;break;
  }
  return 0;
 }else{
  RF::ConnectionStatus status{};
  if(!dev->keepConnecting(status))return -1;
  if(status.phase==RF::ConnectionPhase::STILL_CONNECTING)return ++attempts>=300?-1:0;
  if(status.phase!=RF::ConnectionPhase::SUCCESS||status.assignedClientNumber||!dev->finishConnection())return -1;
 }
 phase=3;return 1;
}
// 16 bytes for input/ACK, 80 for host-only snapshot blocks.
extern "C" int radio_exchange(const unsigned short*tx,unsigned words,unsigned short*rx){
 /* A failed SPI command clears the driver slot. Do not transmit with a
  * default host header on the guest. Only resume the original role. */
 if(dev&&phase==4){
  if(++attempts<24)return -1;
  attempts=0;
  if(!dev->restoreExistingConnection()||
     dev->getState()!=(guest?RF::State::CONNECTED:RF::State::SERVING)||
     dev->currentPlayerId()!=guest)return -1;
  phase=3;
 }
 if(!dev||phase!=3||(words!=8&&(guest||words!=40)))return -1;
 unsigned data[20];
 for(unsigned i=0;i<words/2;i++)data[i]=tx[i*2]|(unsigned(tx[i*2+1])<<16);
 RF::ReceiveDataResponse r{};
 if(!dev->sendData(data,words/2)||!dev->receiveData(r)){phase=4;attempts=0;return -1;}
 unsigned bytes=r.sentBytes[guest?0:1];
 if((bytes!=16&&(!guest||bytes!=80))||r.dataSize!=bytes/4)return 0;
 for(unsigned i=0;i<r.dataSize;i++){rx[i*2]=r.data[i];rx[i*2+1]=r.data[i]>>16;}
 return bytes/2;
}
