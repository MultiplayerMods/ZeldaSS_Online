#pragma once
#include <stdint.h>
#define MP_ENEMY_CATALOG_VERSION 2u
#define MP_ENEMY_CATALOG_COUNT 31u
#define MP_ENEMY_SELECTION_MASK 0x7fffffffu
#define MP_ENEMY_DEFAULT_SELECTION 0x1ffbeedfu
typedef struct {uint32_t type;const char *name_fr,*name_en,*note;uint32_t default_enabled;} EnemyCatalogEntry;
#define MP_ENEMY_CONFIG_KEY_SIZE 17
static inline void mp_enemy_config_key(uint32_t type, char key[MP_ENEMY_CONFIG_KEY_SIZE]) {
    static const char prefix[] = "enemy.actor.";
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof(prefix) - 1; ++i) key[i] = prefix[i];
    for (unsigned i = 0; i < 4; ++i) key[12 + i] = digits[(type >> ((3 - i) * 4)) & 15];
    key[16] = '\0';
}
static const EnemyCatalogEntry mp_enemy_catalog[MP_ENEMY_CATALOG_COUNT]={
 {0x17e,"Bokoblin (gobelin rouge, bleu ou vert)","Bokoblin (red, blue or green goblin)","",1},
 {0x16d,"Keese (chauve-souris, toutes variantes)","Keese (bat, all variants)","",1},
 {0x169,"Skulltula (grande araignée)","Skulltula (large spider)","",1},
 {0x180,"Bokoblin archer (tireur à l’arc)","Archer Bokoblin (bow wielder)","",1},
 {0x17f,"Technoblin (gobelin électrifié)","Technoblin (electrified goblin)","",1},
 {0x184,"Bokoblin maudit (gobelin mort-vivant)","Cursed Bokoblin (undead goblin)","Cursed Bokoblins use a separate knockdown and native revival path.",0},
 {0x155,"Chuchu (gelée, toutes variantes)","Chuchu (slime, all variants)","",1},
 {0x16e,"Deku Baba / Quadro Baba (plante carnivore)","Deku Baba / Quadro Baba (carnivorous plant)","",1},
 {0x14f,"Armos (statue mécanique)","Armos (mechanical statue)","May complete a room puzzle or release a barrier.",0},
 {0x156,"Beamos (tourelle à laser)","Beamos (laser turret)","",1},
 {0x158,"Froak (créature flottante explosive)","Froak (explosive floating creature)","",1},
 {0x188,"Guay (oiseau noir)","Guay (black bird)","",1},
 {0x18b,"Guay aux rubis (oiseau doré)","Rupee Guay (golden bird)","Special reward and treasure behavior.",0},
 {0x18c,"Hrok (oiseau lanceur de rochers)","Hrok (rock-dropping bird)","",1},
 {0x178,"Cranioc (poisson à crâne blindé)","Cranioc (armored skull fish)","",1},
 {0x176,"Sentrobe (robot lanceur de projectiles)","Sentrobe (projectile-launching robot)","",1},
 {0x173,"Pyrup (créature cracheuse de feu)","Pyrup (fire-breathing creature)","",1},
 {0x18e,"Furnix (grand oiseau de feu)","Furnix (large fire bird)","",1},
 {0x175,"Staldra (serpent à trois têtes)","Staldra (three-headed serpent)","Regenerating heads and room-clear events.",0},
 {0x1a5,"Aracha (petit scorpion)","Aracha (small scorpion)","",1},
 {0x171,"Lizalfos (lézard guerrier, toutes variantes)","Lizalfos (warrior lizard, all variants)","",1},
 {0xc1,"Moblin (géant au bouclier de bois ou métal)","Moblin (giant with a wood or metal shield)","",1},
 {0x164,"Spume (cracheur de lave, d’eau ou électrique)","Spume (lava, water or electric spitter)","",1},
 {0x15c,"Octorok (poulpe terrestre)","Octorok (ground-dwelling octopus)","",1},
 {0x15d,"Octorok céleste (poulpe volant)","Sky Octorok (flying octopus)","",1},
 {0xc0,"Ampilus (créature à carapace électrique)","Ampilus (electric-shelled creature)","",1},
 {0x162,"Moldorm (ver à queue vulnérable)","Moldorm (worm with a vulnerable tail)","",1},
 {0x190,"Walltula (araignée murale)","Walltula (wall spider)","",1},
 {0x185,"Skytail (serpent volant)","Skytail (flying serpent)","",1},
 {0x6e,"Magmanos (main géante de lave)","Magmanos (giant lava hand)","Linked hands may control a room event.",0},
 {0x167,"Stalfos (squelette à deux épées)","Stalfos (dual-sword skeleton)","May complete a scripted encounter or open a room.",0},
};
static inline int mp_enemy_index(uint32_t type){
 switch(type){
 case 0x17e:return 0;
 case 0x17b:return 0;
 case 0x17a:return 0;
 case 0x16d:return 1;
 case 0x169:return 2;
 case 0x180:return 3;
 case 0x17f:return 4;
 case 0x184:return 5;
 case 0x155:return 6;
 case 0x16e:return 7;
 case 0x14f:return 8;
 case 0x156:return 9;
 case 0x158:return 10;
 case 0x188:return 11;
 case 0x18b:return 12;
 case 0x18c:return 13;
 case 0x178:return 14;
 case 0x176:return 15;
 case 0x173:return 16;
 case 0x18e:return 17;
 case 0x175:return 18;
 case 0x1a5:return 19;
 case 0x171:return 20;
 case 0xc1:return 21;
 case 0x164:return 22;
 case 0x15c:return 23;
 case 0x15d:return 24;
 case 0xc0:return 25;
 case 0x162:return 26;
 case 0x190:return 27;
 case 0x185:return 28;
 case 0x6e:return 29;
 case 0x167:return 30;
 default:return -1;
 }}
static inline int mp_enemy_variant_allowed(uint32_t type,uint32_t params){(void)params;return mp_enemy_index(type)>=0;}
static inline int mp_enemy_selection_valid(const uint32_t *s){return !(s[0]&~MP_ENEMY_SELECTION_MASK)&&!s[1];}
static inline int mp_enemy_selected(const uint32_t *s,uint32_t type){int i=mp_enemy_index(type);return i>=0&&(s[0]&(1u<<(unsigned)i));}
