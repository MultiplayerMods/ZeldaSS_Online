#include "game_data/visual_frame.hpp"
#include "game_data/pose_codec.hpp"
#include <cassert>

// Exercise two distinct skeletal poses, a hidden frame, and a scene change.
static PoseChannel live{}, published{}, decoded{};
static uint8_t bytes[sizeof(PoseChannel)];
int main(){
    live.seq=live.source_seq=published.seq=2;
    live.source_epoch=live.valid=live.part_count=1;
    live.format=MP_POSE_FORMAT;
    std::strcpy(live.stage,"F000");
    live.scene=mp_scene_id(live.stage,0,0);
    auto& m=live.parts[0];
    std::strcpy(m.archive,"Alink");
    std::strcpy(m.name,"al");
    m.matrix_count=2;
    m.render_matrix[0]=m.render_matrix[5]=m.render_matrix[10]=mr_bits(1);
    for(unsigned i=0;i<2;i++){
        m.matrices[1][7]=mr_bits(10.f+i);
        assert(!mp_hold_crawl(true,true,i!=0));
        assert(mp_compose_visual_frame(published,live,nullptr));
        auto size=pose_codec::encode(bytes,sizeof(bytes),published);
        assert(size&&pose_codec::decode(bytes,size,decoded));
        assert(decoded.parts[0].matrices[1][7]==mr_bits(10.f+i));
        live.source_seq+=2;
    }
    assert(mp_hold_crawl(true,false,true));
    m.render_matrix[3]=mr_bits(42);
    mp_move_held_pose(published,decoded,m.render_matrix);
    assert(published.position_bits[0]==mr_bits(42));
    assert(published.parts[0].matrices[1][7]==mr_bits(11));
    assert(!mp_hold_crawl(true,false,false));
    assert(!mp_hold_crawl(false,false,true));
}
