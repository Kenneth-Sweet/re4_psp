// game/esp11.cpp: effect id 0x11, a light source owned by the effect. On the GameCube it makes a light and reports the
// lightning to the storm rooms. The PS2 (move 0x28df90, SetFreeWork 0x28dfc0) kept only the shell: no light, no report, so
// the hard shadows those rooms show during a flash (r10c, r117, r118, r119, r11b) never appear.

#include "atari.h"
#include "light.h"
#include "global.h"
#include "esp.h"

class cEsp11 : public cEsp {
public:
    virtual void move();
    virtual int SetFreeWork(cEspSeqTbl* gen, u32* seed);
};

// EspCreateTbl[0x11] factory.
cEsp* Esp11_Create()
{
    return new cEsp11;
}

void cEsp11::move()
{
    PushEsp(this);
}

// EspTransTbl[0x11]: draws nothing.
void Esp11_Trans(cEsp* pEsp)
{
}

// Fails on a bad type (gen->Work8[3]), as the PS2 does; kind 2 is always type 1.
int cEsp11::SetFreeWork(cEspSeqTbl* pSeq, u32* pRand_seed)
{
    return pSeq->Work8[0] == 2 || pSeq->Work8[3] < 2;
}
