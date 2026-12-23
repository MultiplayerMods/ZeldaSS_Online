"""Native enemy data filters and the real publisher, without a running game."""
from pathlib import Path
import os,subprocess,shutil
root=Path(__file__).resolve().parents[1]
# ModRelay as the build finds it: MODRELAY_SDK, else beside the repository or a parent.
sdk=Path(os.environ["MODRELAY_SDK"]) if os.environ.get("MODRELAY_SDK") else next(
    p/"ModRelay" for p in root.parent.parents if (p/"ModRelay/include/modrelay").is_dir())
source=(root/"source/program/enemy_sync.inc").read_text(encoding="utf8")
function=source[source.index("void publish(){"):source.index("MODRELAY_HOOK_TRAMPOLINE(PreHook)")]
build=root/"build/enemy-options-test";build.mkdir(parents=True,exist_ok=True)
text=r"""
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <modrelay/transport.hpp>
#include "enemy_sync.h"
uint64_t now=1;namespace modrelay::platform {uint64_t ticks(){return now;}}
constexpr unsigned enemyMessage=1;
constexpr size_t snapshotHeader=offsetof(EnemySnapshot,entries);
constexpr uint64_t ticksPerMillisecond=19200;
struct Record{EnemyStateSnapshot state{};bool ambiguous=false;} records[MP_ENEMY_MAX];
unsigned used=0;EnemySnapshot local{};uint64_t lastPublished=0;bool publishedEnabled=false;
uint32_t sequence=0;uint32_t next(uint32_t s){return (s&~1u)+2;}
bool sceneCurrent(){return true;}
struct Relay{
 bool available=true;unsigned sent=0,size=0;
 modrelay::TransferStatus send(unsigned,const void*,unsigned n){
  if(!available)return modrelay::TransferStatus::unavailable;
  ++sent;size=n;return modrelay::TransferStatus::ok;
 }
}relay;
"""+function+r"""
int main(){
 for(unsigned i=0;i<MP_ENEMY_CATALOG_COUNT;++i){
  for(unsigned onA=0;onA<2;++onA)for(unsigned onB=0;onB<2;++onB)
  for(unsigned selectedA=0;selectedA<2;++selectedA)for(unsigned selectedB=0;selectedB<2;++selectedB){
   EnemySnapshot a{},b{};
   for(auto* f:{&a,&b}){f->seq=2;f->epoch=1;f->session=1;f->catalog_version=MP_ENEMY_CATALOG_VERSION;strcpy(f->stage,"F000");}
   a.enabled=onA;b.enabled=onB;b.ack_session=a.session;b.ack_epoch=a.epoch;
   a.selection[0]=selectedA?(1u<<i):0;b.selection[0]=selectedB?(1u<<i):0;
   a.count=onA&&selectedA;b.count=onB&&selectedB;
   a.entries[0].type=b.entries[0].type=mp_enemy_catalog[i].type;
   a.entries[0].generation=b.entries[0].generation=1;a.entries[0].health=10;b.entries[0].health=1;
   assert(mp_enemies_valid(&a)&&mp_enemies_valid(&b));mp_enemies_merge(&a,&b);
   assert(a.entries[0].health==((onA&&onB&&selectedA&&selectedB)?1:10));
  }
 }
 local.enabled=1;publish();assert(relay.sent==1);
 local={};now++;relay.available=false;publish();assert(publishedEnabled);
 now++;relay.available=true;publish();assert(relay.sent==2&&relay.size==snapshotHeader&&!publishedEnabled);
 now++;publish();assert(relay.sent==2);
 puts("SS_ALL_ENEMY_FAMILIES_BOTH_PEER_OPTIONS_AND_CANCELLATION_RETRY_OK");
}
"""
text=text.replace('#include <cstdio>','#include <cstdio>\n#include <initializer_list>')
cpp=build/"test.cpp";cpp.write_text(text,encoding="utf8");exe=build/"test.exe"
subprocess.run([shutil.which("g++"),"-std=c++20","-I"+str(sdk/"include"),"-I"+str(root/"source/program/game_data"),str(cpp),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
