// game/esp0e.cpp: effect id 0x0E, a lens-flare style glow drawn as a screen sprite at its projected
// world position, faded by facing, and distance.

#include "atari.h"
#include "global.h"
#include "math_sub.h"
#include "rnd.h"
#include "esp.h"
#include "main_sub.h"
#include "view.h"


typedef struct tagESP0E_WK {
    Vec wld_pos;       // 0x00 world position
    Vec dir_vec;        // 0x0C facing direction (world)
    f32 dir_ang;      // 0x18 half angle of the visible cone (rad)
    f32 center_dist_ratio;   // 0x1C 1 - gen->Vec0.x / 100: screen-centre fade factor
    f32 size_ratio;   // 0x20 gen->Vec0.y / 100: how much the alpha scales the size
    f32 del_dist;       // 0x24 camera distance where the glow is gone (gen->Vec0.z)
    Vec scr;        // 0x28 screen position (z: view depth)
    Vec scrOld;     // 0x34 previous screen position
    f32 hide_alpha;  // 0x40 alpha from the Z-buffer visibility test
    f32 hide_r;      // 0x44 radius of the visibility test (gen->Vec1.x)
    f32 alpha;      // 0x48 final alpha
    u16 flg;      // 0x4C bit0: direction test, bit1: visibility test
    u16 delay_cnt;    // 0x4E frames the visibility test is forced to 0
    u32 Rand_seed;       // 0x50 random seed for the screen jitter
    cEspSeqTbl* gen;  // 0x54
} ESP0E_WK;

// Screen-space glow (lens flare style): the sprite is drawn in screen mode at the projected
// position, faded by distance from the screen centre, and the facing direction; as on the PS2 (0x28d2d8) hidden by the depth test, 500 mm behind the lamp.
class cEsp0e : public cEsp {
public:
    ESP0E_WK m_Free;  // 0xF8

    virtual void move();
    virtual int SetFreeWork(cEspSeqTbl* gen, u32* seed);
};

static f32 GetDistAlpha(cEsp0e* esp);
static f32 GetDirAlpha(cEsp0e* esp, Vec* dir);

// EspCreateTbl[0x0E] factory.
cEsp* Esp0e_Create()
{
    return new cEsp0e;
}

// Base update and animation, then computes wld_pos and the facing direction from the parent
// parts, projects to screen (scr), and evaluates `alpha` = centre falloff x direction x distance
// x visibility (0 when behind the camera).
void cEsp0e::move()
{
    ESP0E_WK* w = &m_Free;
    Vec dir;
    Vec view;
    Vec scr;
    Vec d;
    f32 alpha;
    f32 sx;
    f32 sy;

    if (!CommonMove()) {
        return;
    }
    if (!AnmMove()) {
        PushEsp(this);
        return;
    }
    if (parent == pEffParentWorld) {
        w->wld_pos = m_Pos;
        dir = w->dir_vec;
    } else {
        cParts* parts;

        if (m_Parts_no >= m_pMod->nParts) {
            pLog->err(0, 0, "ESP0E :PARTS_NO[%d] is invalid(MAX:%d).", m_Parts_no, m_pMod->nParts);
            PushEsp(this);
            return;
        }
        parts = m_pMod->getPartsPtr(m_Parts_no);
        PSMTXMultVec(parts->mat, &m_Pos, &w->wld_pos);
        {
            Mtx m;

            PSMTXCopy(parts->mat, m);
            m[0][3] = 0.0f;
            m[1][3] = 0.0f;
            m[2][3] = 0.0f;
            PSMTXMultVec(m, &w->dir_vec, &dir);
        }
    }
    PSMTXMultVec(pG->Camera.v_mat, &w->wld_pos, &view);
    PSMTX44MultVec(pG->Camera.ProjMat, &view, &scr);
    sx = (scr.x * 0.5f + 0.5f) * Screen.width;
    sy = (-scr.y * 0.5f + 0.5f) * Screen.height;
    w->scrOld.x = w->scr.x;
    w->scrOld.y = w->scr.y;
    w->scrOld.z = w->scr.z;
    scr.x = sx;
    scr.y = sy;
    scr.z = 0.0f;
    w->scr.x = sx;
    w->scr.y = sy;
    if (view.z < 0.0f) {
        view.x = Screen.width * 0.5f;
        view.y = Screen.height * 0.5f;
        view.z = 0.0f;
        PSVECSubtract(&view, &scr, &d);
        alpha = PSVECMag(&d) / (Screen.height * (w->center_dist_ratio * 0.7f));
        alpha *= alpha;
        alpha = 1.0f - alpha;
        if (w->flg & 1) {
            alpha *= GetDirAlpha(this, &dir);
        }
        alpha *= GetDistAlpha(this);
        w->alpha = alpha;
    } else {
        w->alpha = 0.0f;
    }
    if (m_Be_flg & 1) {
        Vec v;

        PSMTXMultVec(pG->Camera.v_mat, &w->wld_pos, &v);
        w->scr.z = v.z;
    }
}

// EspTransTbl[0x0E]: when alpha > 0.01 draws a one-frame screen-sprite copy (Parts_no 0xF8) at
// scr + random R_pos jitter with the colour alpha and size scaled by `alpha`, via EspCommonTrans.
void Esp0e_Trans(cEsp0e* esp)
{
    ESP0E_WK* w = &esp->m_Free;

    if (w->alpha > 0.01f) {
        cEsp tmp;
        cEsp* p = &tmp;
        Mtx m;
        PSMTXIdentity(m);
        *p = *esp;
        p->m_Id = 0;
        p->m_pMod = NULL;
        p->m_Parts_no = ESP_PARTS_NOPARTS;
        p->m_Life_max = 1;
        p->m_Pos.x = w->scr.x + w->gen->R_pos.x * fRandSeed1_1(&w->Rand_seed);
        p->m_Pos.y = w->scr.y + w->gen->R_pos.y * fRandSeed1_1(&w->Rand_seed);
        p->m_Pos.z = 1.0f;
        p->m_Col_a *= w->alpha;
        if (w->flg & 2) {
            // PS2 (0x28d720): the glow has the lamp's depth, 500 mm nearer, and is depth tested, so walls hide it
            f32 depth = -w->scr.z - 500.0f;
            f32 kx;
            f32 ky;
            Mtx inv;

            if (depth < 450.0f) {
                depth = 450.0f;   // in front of the near plane
            }
            kx = depth / pG->Camera.ProjMat[0][0];
            ky = depth / pG->Camera.ProjMat[1][1];
            p->m_Pos.x = (p->m_Pos.x / Screen.width * 2.0f - 1.0f) * kx;
            p->m_Pos.y = (1.0f - p->m_Pos.y / Screen.height * 2.0f) * ky;
            p->m_Pos.z = -depth;
            PSMTXInverse(pG->Camera.v_mat, inv);
            PSMTXMultVec(inv, &p->m_Pos, &p->m_Pos);
            p->m_Size_base_x *= 2.0f / 512.0f * kx;
            p->m_Size_base_y *= 2.0f / 512.0f * kx;
            p->m_Ang.z = -p->m_Ang.z;
            p->m_Parts_no = ESP_PARTS_WORLD;
            p->parent = pEffParentWorld;
            p->m_Tool_flg &= ~0x80001;   // faces the camera
            p->m_Flg |= 0x20;
        }
        if (w->size_ratio != 0.0f) {
            f32 s;

            s = w->alpha * w->size_ratio + (1.0f - w->size_ratio);
            if (s < 0.0f) {
                s = 0.0f;
            }
            p->m_Size_base_x *= s;
            p->m_Size_base_y *= s;
        }
        EspCommonTrans(p);
    }
}

// Alpha from the distance to the camera: 1 at the camera, 0 at `dist`.
static f32 GetDistAlpha(cEsp0e* esp)
{
    ESP0E_WK* w = &esp->m_Free;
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

// Alpha from the angle between the facing direction and the camera: 1 when looking straight at
// the camera, 0 at the cone edge.
static f32 GetDirAlpha(cEsp0e* esp, Vec* dir)
{
    ESP0E_WK* w = &esp->m_Free;
    CAMERA* cam;
    Vec d;
    f32 ang;
    f32 c;
    f32 a;

    ang = LIMIT_ANGLE(w->dir_ang);
    cam = &pG->Camera;
    d.x = w->wld_pos.x - cam->param.Campos.x;
    d.y = w->wld_pos.y - cam->param.Campos.y;
    d.z = w->wld_pos.z - cam->param.Campos.z;
#line 295 "D:/Bio4/Prog/esp0e.cpp"
    VECNormalize(&d, &d);
    a = -PSVECDotProduct(&d, dir);
    c = cosf(ang);
    a -= c;
    if (a <= 0.0f) {
        a = 0.0f;
    } else {
        a /= 1.0f - c;
    }
    return a;
}

// Builds dir_vec / dir_ang from Vec2 (enables the direction test), the centre and size ratios
// from Vec0, the distance fade Vec0.z and the visibility radius Vec1.x; m_Flg bit3 marks the
// screen-glow OT layer. Attached effects with Release_time 0 are kept attached forever.
int cEsp0e::SetFreeWork(cEspSeqTbl* pSeq, u32* pRand_seed)
{
    ESP0E_WK* w = &m_Free;

    m_Flg |= 8;
    w->flg = 0;
    if (pSeq->Vec2.z != 0.0f) {
        Mtx mx;
        Mtx my;
        f32 rx;
        f32 ry;

        w->dir_ang = pSeq->Vec2.z * PI * 2.0f / 360.0f * 0.5f;
        w->dir_vec.x = 0.0f;
        w->dir_vec.y = 0.0f;
        w->dir_vec.z = 1.0f;
        rx = pSeq->Vec2.x * PI * 2.0f / 360.0f;
        ry = pSeq->Vec2.y * PI * 2.0f / 360.0f;
        rx = LIMIT_ANGLE(rx);
        ry = LIMIT_ANGLE(ry);
        PSMTXRotRad(mx, 'Y', ry);
        PSMTXRotRad(my, 'X', rx);
        PSMTXConcat(mx, my, mx);
        PSMTXMultVec(mx, &w->dir_vec, &w->dir_vec);
#line 442 "D:/Bio4/Prog/esp0e.cpp"
        VECNormalize(&w->dir_vec, &w->dir_vec);
        w->flg |= 1;
    }
    w->center_dist_ratio = 1.0f - pSeq->Vec0.x * 0.01f;
    if (w->center_dist_ratio > 1.0f) {
        w->center_dist_ratio = 1.0f;
    }
    w->size_ratio = pSeq->Vec0.y * 0.01f;
    w->del_dist = pSeq->Vec0.z;
    if (pSeq->Vec1.x != 0.0f) {
        w->hide_r = pSeq->Vec1.x;
        w->flg |= 2;
    }
    w->Rand_seed = 0x12345678;
    w->gen = pSeq;
    if (m_Parts_no != ESP_PARTS_WORLD && m_Release_time == 0) {
        m_Release_time = 0xFF;
    }
    return 1;
}
