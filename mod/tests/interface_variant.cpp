#include "game_data/interface_variant.hpp"
#include <cassert>
#include <cstring>
#include <initializer_list>

using namespace ss::interface_variant;

int main() {
    // Two public IDs and a replacement string appended for the second ID.
    uint8_t text[]{0,0,0,3, 0,0,0,16, 0,0,0,20, 0,0,0,24,
                   0,'a',0,0, 0,'b',0,0, 0,'c',0,0};
    uint8_t links[]{0,0,0,1, 0,0,0,20, 0,0,0,24};
    for (bool choice:{true,true,false,true,false}) {
        assert(selectRows(text,sizeof(text),links,sizeof(links),choice));
        assert(readBE(text+4)==16 && readBE(text+8)==(choice?24:20));
        assert(text[21]=='b' && text[25]=='c');
    }
    links[11]=30;
    assert(!selectRows(text,sizeof(text),links,sizeof(links),true));
    assert(!selectRows(text,sizeof(text),links,sizeof(links)-1,true));
    assert(readBE(text+8)==20);

    uint32_t tpl[32]{0x20af30,2,12,32,0,68,0,0,128u<<16|128,6,128};
    tpl[17]=200u<<16|160;
    tpl[18]=6;
    tpl[19]=128+128*128*4;
    auto* raw=reinterpret_cast<uint8_t*>(tpl);
    assert(!icon(raw).stock);
    std::memcpy(raw+28,"DLT1",4);
    const auto pair=icon(raw);
    assert(pair.width==200 && pair.height==160);
    uint32_t gx[7]{uint32_t(pair.stock>>32),0,6,7,8,9,uint32_t(pair.stock)};
    auto* draw=reinterpret_cast<uint8_t*>(gx);
    Icons cache{};
    assert(!cache.apply(draw));
    cache.add(pair);
    assert(cache.apply(draw));
    assert((uint64_t(gx[0])<<32|gx[6])==pair.alternate);
    assert(gx[1]==(160u<<16|200) && gx[2]==6 && gx[5]==9);
    cache.remove(pair.stock);
    gx[0]=uint32_t(pair.stock>>32);
    gx[6]=uint32_t(pair.stock);
    assert(!cache.apply(draw));
}
