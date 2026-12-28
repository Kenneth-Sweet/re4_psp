// game/esp45.cpp: effect id 0x45, a lens glow / light bloom with no geometry. Its projected position
// is handed to Filter00 as an additive radial spread of the effect colour.

#include "atari.h"
#include "global.h"
#include "esp.h"
#include "main_sub.h"
#include "filter.h"
#include "cam_ctrl.h"
#include "gx.h"
#include "view.h"


typedef struct tagESP45_WK {
    Vec wld_pos;       // 0x00 world position
    f32 pos_x;         // 0x0C screen position x
    f32 pos_y;         // 0x10 screen position y
    u8 type;        // 0x14 gen->Work8[0]: Filter00 spread type
    u8 alpha;       // 0x15 colour alpha as a byte
    u8 rate;        // 0x16 gen->Blend_type
    u8 pad_17;
    f32 power;      // 0x18 scaleSpd: spread power
    f32 sz;         // 0x1C view depth
    Vec scrOld;     // 0x20 previous screen position (z: view depth)
    f32 hide_alpha;  // 0x2C fade-in
    f32 hide_r;      // 0x30 radius of the visibility test (gen->Vec1.x)
    f32 hide_step;   // 0x34 what hide_alpha gains next frame
    u16 flg;      // 0x38 bit1: visibility test
    u16 delay_cnt;    // 0x3A
    f32 del_dist;       // 0x3C camera distance where the glow is gone (gen->Vec0.z)
} ESP45_WK;

// Additive radial blur (Filter00 spread) at the projected position, faded in, and by camera
// distance; as on the PS2 (0x293420) nothing hides it.
class cEsp45 : public cEsp {
public:
    ESP45_WK m_Free;  // 0xF8

    virtual void move();
    virtual int SetFreeWork(cEspSeqTbl* gen, u32* seed);
};

cEsp* Esp45_Create();
void Esp45_Trans(cEsp* esp);
static f32 GetDistAlpha(cEsp45* esp);

// EspCreateTbl[0x45] factory.
cEsp* Esp45_Create()
{
    return new cEsp45;
}

// Base update with the scale fade disabled; latches alpha and power.
void cEsp45::move()
{
    ESP45_WK* w = &m_Free;

    m_Size_mul = 1.0e22f;
    if (!CommonMove()) {
        return;
    }
    w->alpha = (u8) m_Col_a;
    w->power = m_Size_plus;
}

// EspTransTbl[0x45]: screen sprites feed their pixel position straight to Filter00SetAddSpread;
// world sprites compute wld_pos (parent parts matrix), project it, scale the alpha by the
// visibility and distance factors, call the filter and remember the screen position for the
// next visibility test.
void Esp45_Trans(cEsp* pEsp)
{
    cEsp45* esp = (cEsp45*) pEsp;
    ESP45_WK* w = &esp->m_Free;

    if (esp->m_Parts_no >= ESP_PARTS_SCR_NO_END && esp->m_Parts_no <= ESP_PARTS_SCR_NO_START) {
        f32 cx = esp->m_Pos.x * 0.001953125f - 0.5f;
        f32 cy = esp->m_Pos.y * (1.0f / 448.0f) - 0.5f;   // PSP: the PS2 data's screen is 512 x 448 (the GameCube copy's v runs over 512)
        Filter00SetAddSpread(w->type, 1, (u8) esp->m_Col_r, (u8) esp->m_Col_g, (u8) esp->m_Col_b, w->alpha, w->rate, cx,
                             cy, w->power, 1);
    } else {
        Vec view;
        Vec scr;
        f32 cx;
        f32 cy;
        int a;
        f32 sx;
        f32 sy;

        if (esp->parent == pEffParentWorld) {
            w->wld_pos = esp->m_Pos;
        } else {
            if (esp->m_Parts_no >= esp->m_pMod->nParts) {
                pLog->err(0, 0, "ESP45 :PARTS_NO[%d] is invalid(MAX:%d).", esp->m_Parts_no, esp->m_pMod->nParts);
                PushEsp(esp);
                return;
            }
            PSMTXMultVec(esp->m_pMod->getPartsPtr(esp->m_Parts_no)->mat, &esp->m_Pos, &w->wld_pos);
        }
        PSMTXMultVec(pG->Camera.v_mat, &w->wld_pos, &view);
        PSMTX44MultVec(pG->Camera.ProjMat, &view, &scr);
        scr.z = 0.0f;
        cx = scr.x * 0.5f;
        cy = scr.y * -0.5f;
        a = w->alpha;
        if (w->flg & 2) {
            // PS2 (0x293420): fades in over a few frames; off outside the picture
            a = (u8) ((f32) a * w->hide_alpha);
            if (w->hide_step != 0.0f) {
                w->hide_alpha += w->hide_step;
                w->hide_step *= 0.4f;
            } else if (w->hide_alpha < 0.5f) {
                w->hide_step = 0.6f;
            }
            if (cx < -1.0f || cx > 1.0f) {
                a = 0;
            }
        }
        a = (u8) ((f32) a * GetDistAlpha(esp));
        Filter00SetAddSpread(w->type, 1, (u8) esp->m_Col_r, (u8) esp->m_Col_g, (u8) esp->m_Col_b, a, w->rate, cx, cy, w->power,
                             1);
        PSMTX44MultVec(pG->Camera.ProjMat, &view, &scr);
        sx = (scr.x * 0.5f + 0.5f) * Screen.width;
        sy = (-scr.y * 0.5f + 0.5f) * Screen.height;
        scr.z = 0.0f;
        w->scrOld.x = w->pos_x;
        w->scrOld.y = w->pos_y;
        w->scrOld.z = w->sz;
        scr.x = sx;
        scr.y = sy;
        w->pos_x = sx;
        w->pos_y = sy;
    }
}

// Alpha from the distance to the camera: 1 at the camera, 0 at `dist`.
static f32 GetDistAlpha(cEsp45* esp)
{
    ESP45_WK* w = &esp->m_Free;
    Vec d;
    f32 a;

    if (w->del_dist != 0.0f) {
        CAMERA* cam = &pG->Camera;

        d.x = w->wld_pos.x - cam->param.Campos.x;
        d.y = w->wld_pos.y - cam->param.Campos.y;
        d.z = w->wld_pos.z - cam->param.Campos.z;
        a = PSVECMag(&d) / w->del_dist;
        if (a > 1.0f) {
            a = 1.0f;
        }
        if (a < 0.0f) {
            a = 0.0f;
        }
        return 1.0f - a;
    }
    return 1.0f;
}

// Spread type Work8[0], rate Blend_type, distance fade Vec0.z, visibility test radius Vec1.x
// (enables flg bit1).
int cEsp45::SetFreeWork(cEspSeqTbl* pSeq, u32* pRand_seed)
{
    ESP45_WK* w = &m_Free;

    w->type = pSeq->Work8[0];
    w->rate = pSeq->Blend_type;
    w->alpha = (u8) m_Col_a;
    w->power = m_Size_plus;
    w->del_dist = pSeq->Vec0.z;
    if (pSeq->Vec1.x != 0.0f) {
        w->hide_r = pSeq->Vec1.x;
        w->flg |= 2;
    }
    return 1;
}
