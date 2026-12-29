#include "game_data/player_variant.hpp"
#include "game_data/pose_codec.hpp"
#include <cassert>

using namespace ss::variant;
static PoseChannel local{},remote{};
static uint8_t bytes[sizeof(PoseChannel)];
int main(){
    assert(!stockArchive("Alink")&&!stockArchive("Flink_extra"));
    assert(!std::strcmp(stockArchive("Flink"),"Alink"));
    assert(!std::strcmp(stockArchive("FLSiren"),"PLSiren"));
    assert(localVoice(532,false)==532&&localVoice(532,true)==6466);
    assert(localVoice(1031,true)==6965&&localVoice(1032,true)==1032);
    assert(localVoice(531,true)==531&&localVoice(7464,true)==7464);
    local.format=MP_POSE_FORMAT;
    local.valid=local.source_epoch=1;
    local.seq=local.source_seq=local.part_count=2;
    std::strcpy(local.stage,"F404");
    local.scene=mp_scene_id(local.stage,0,0);
    auto& body=local.parts[0];
    auto& hand=local.parts[1];
    body.matrix_count=hand.matrix_count=1;
    std::strcpy(body.archive,"Flink");
    std::strcpy(body.name,"al");
    std::strcpy(hand.archive,"Flink");
    std::strcpy(hand.name,"al_hands");
    hand.material_count=14;
    assert(hands(hand)&&!hands(body));
    assert(!read(body,Voice));
    const uint32_t event=(3u<<16)|1029u;
    tag(body,Voice,event);
    tag(hand,Hands,0x0702);
    const auto size=pose_codec::encode(bytes,sizeof(bytes),local);
    assert(size&&pose_codec::decode(bytes,size,remote));
    assert(!std::strcmp(remote.parts[0].archive,"Flink"));
    assert(read(remote.parts[0],Voice)==event&&!read(remote.parts[0],Hands));
    assert(remoteVoice(remote.parts[0],event)==7961);
    assert(remoteVoice(body,1030)==0&&remoteVoice(body,531)==0);
    std::strcpy(body.archive,"PLSiren");
    assert(remoteVoice(body,532)==6966);
    std::strcpy(body.archive,"SSBank08");
    assert(!remoteVoice(body,532));
    assert(handMask(read(remote.parts[1],Hands))==0x84);
    assert(handMask(0xfe01)==2&&handMask(0x1000)==0x81&&handMask(0xffffffff)==0x81);
    std::strcpy(body.archive,"AnArchiveNameLongerThan16");
    tag(body,Voice,event);
    assert(!std::strcmp(body.archive,"AnArchiveNameLongerThan16")&&!read(body,Voice));
    assert(!pose_codec::decode(bytes,size-1,remote));
}
