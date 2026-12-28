#ifndef ROOM_LAMP_H
#define ROOM_LAMP_H
// PS2: the lamp of r301 and r406 (scenery object 1) breaks when shot; room save flag 9 = broken. The GameCube's rooms lack it.
static cEmHit* roomLampInit()
{
    cObj* lamp = SmdGetObjPtr(1);

    if (RsfCheck(G_ROOM_ID, 9) || lamp == 0) {
        return 0;
    }
    EstSet(lamp, -1, 0, 0, EFF_ROOM, 1, 1, ESP_CORE_KIND_ROOM00, 0, 0);
    cEmHit* hit = SetEmHit(CORE_ARC(CORE_DUMMY_BIN), CORE_ARC(CORE_DUMMY_TPL), &lamp->pos, &lamp->ang, 0);
    if (hit) {
        YarareInitCube(hit, 0.0f, -250.0f, 0.0f, 450.0f, 450.0f, 450.0f, 0, YAT_FLAG_ON);
    }
    return hit;
}

static void roomLampMove(cEmHit* hit)
{
    if (hit && !RsfCheck(G_ROOM_ID, 9) && hit->ckStatus() == 1) {
        cObj* lamp = SmdGetObjPtr(1);

        hit->hp = 0;
        RsfSet(G_ROOM_ID, 9);
        EffectEspDelete(1, ESP_CORE_KIND_ROOM00, 0, 0);
        EffectEspgenDelete(1, ESP_CORE_KIND_ROOM00, 0);
        EffectEfmDelete(1, ESP_CORE_KIND_ROOM00, 0);
        EstSet(0, -1, &lamp->pos, &lamp->ang, EFF_ROOM, 2, 1, ESP_CORE_KIND_NONE, 0, 0);
        SndCall(6, 8, &lamp->pos, 0, 0, 0);
    }
}
#endif
