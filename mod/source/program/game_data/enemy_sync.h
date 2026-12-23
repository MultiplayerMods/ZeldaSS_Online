#ifndef MP_ENEMY_SYNC_H
#define MP_ENEMY_SYNC_H
#include <stdint.h>
#include <string.h>
#include "enemy_catalog.h"
#include <modrelay/players.h>
#define MP_ENEMY_MAX 128u
/* Exact spawn data, no hashes and no pointers. rot[1] has a zero high half. */
typedef struct { uint32_t type,params,params2,placement,pos[3],rot[2],health,generation; } EnemyStateSnapshot;
typedef struct {
    uint32_t seq,enabled,scene,room,layer,epoch,session,ack_session,ack_epoch;
    uint32_t count,status,heartbeat;
    char stage[16];
    uint32_t selection[2],catalog_version;
    uint32_t ack_sessions[MR_BUS_PEERS-1u],ack_epochs[MR_BUS_PEERS-1u];
    EnemyStateSnapshot entries[MP_ENEMY_MAX];
} EnemySnapshot;
static inline int mp_enemy_key_equal(const EnemyStateSnapshot *a,const EnemyStateSnapshot *b) {
    if(a->type!=b->type || a->params!=b->params || a->params2!=b->params2 || a->placement!=b->placement)return 0;
    for(unsigned i=0;i<3;i++)if(a->pos[i]!=b->pos[i])return 0;
    return a->rot[0]==b->rot[0] && a->rot[1]==b->rot[1];
}
static inline int mp_enemies_valid(const EnemySnapshot *f) {
    if(f->enabled>1 || f->count>MP_ENEMY_MAX || f->status>15)return 0;
    if(!f->enabled)return f->count==0;
    if(!f->seq || (f->seq&1) || (f->status&1) || f->room>0xff || f->layer>255 || !f->epoch || !f->session ||
       f->catalog_version!=MP_ENEMY_CATALOG_VERSION || !mp_enemy_selection_valid(f->selection))return 0;
    if(!f->stage[0] || !memchr(f->stage,0,16))return 0;
    for(unsigned i=0;i<16 && f->stage[i];i++){unsigned char c=(unsigned char)f->stage[i];if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;}
    for(unsigned i=0;i<f->count;i++) {
        const EnemyStateSnapshot *e=&f->entries[i];
        if(!mp_enemy_variant_allowed(e->type,e->params) || !mp_enemy_selected(f->selection,e->type) ||
           e->placement>65535 || e->rot[1]>0xffff || e->health>65535 || !e->generation || e->generation>0x7fffffffu)return 0;
        for(unsigned j=0;j<3;j++)if((e->pos[j]&0x7f800000u)==0x7f800000u)return 0;
        for(unsigned j=0;j<i;j++)if(mp_enemy_key_equal(e,&f->entries[j]))return 0;
    }
    return 1;
}
static inline int mp_enemies_same_room(const EnemySnapshot *a,const EnemySnapshot *b) {
    return a->scene==b->scene && a->room==b->room && a->layer==b->layer && memcmp(a->stage,b->stage,16)==0;
}
static inline void mp_enemies_ack(EnemySnapshot *f,unsigned slot,uint32_t session,uint32_t epoch) {
    if(!slot){f->ack_session=session;f->ack_epoch=epoch;}
    else if(slot<MR_BUS_PEERS){f->ack_sessions[slot-1]=session;f->ack_epochs[slot-1]=epoch;}
}
static inline int mp_enemies_acknowledges(const EnemySnapshot *f,uint32_t session,uint32_t epoch) {
    if(f->ack_session==session && f->ack_epoch==epoch)return 1;
    for(unsigned i=0;i<MR_BUS_PEERS-1u;i++)
        if(f->ack_sessions[i]==session && f->ack_epochs[i]==epoch)return 1;
    return 0;
}
static inline int mp_enemies_can_merge(const EnemySnapshot *local,const EnemySnapshot *remote) {
    return local->enabled && remote->enabled && mp_enemies_valid(local) && mp_enemies_valid(remote) &&
        mp_enemies_same_room(local,remote) && mp_enemies_acknowledges(remote,local->session,local->epoch);
}
static inline void mp_enemies_merge(EnemySnapshot *local,const EnemySnapshot *remote) {
    if(!mp_enemies_can_merge(local,remote))return;
    for(unsigned i=0;i<local->count;i++)for(unsigned j=0;j<remote->count;j++)
        if(mp_enemy_selected(local->selection,local->entries[i].type) &&
           mp_enemy_selected(remote->selection,local->entries[i].type) &&
           mp_enemy_key_equal(&local->entries[i],&remote->entries[j])) {
            EnemyStateSnapshot *a=&local->entries[i];const EnemyStateSnapshot *b=&remote->entries[j];
            if(b->generation>a->generation) {a->generation=b->generation;a->health=b->health;}
            else if(b->generation==a->generation && b->health<a->health)a->health=b->health;
        }
}
#endif
