/* refraction.inl: water bends the picture behind it, as on the GameCube. Part of gx.c.
 * The PS2 has no refraction (its frames never read the picture back for water, r208, 2026-12-25). GameCube (trans.cpp
 * RefractShaderSetup): the picture so far, looked up where the water's own picture says, only up or down for grey
 * ripples, by Refract_pow / 512 x 2 x 1.35 x (texel - 128) of 168 lines.
 * The GE cannot look up with a looked-up value. So the highest bit of the water's picture (its render target) goes
 * into the lowest stencil bit, and the background is drawn again where it is set, moved by the distance between the two
 * values; where it is not, the picture that is there stays (2026-12-27: half of it up and half down cost a draw more
 * and looked the same). The water's own draw comes over it as before. shortcut: two shifts instead of 256; four (two
 * bits) looked the same (r10c, r221, r333, 2026-12-26: the ripples stay near the middle grey) and cost twice as much.
 */
#define REFRACTION_ROWS                                                                                             \
    128                    /* of the copy: a texture's height, so that lookups below the screen repeat its last row \
                            */
int refraction_on = 1;     /* refraction.txt: "0" off, "2" test: the bent background without the water */
static int refraction_now; /* Refract_pow of the model being drawn, 0 = none */
static u32 refraction_copied, refraction_copies, refraction_drawn;
static f32 refraction_box[4]; /* the part of the screen in the copy */
/* what all waters of this frame and of the last one need: the first water copies it for the others too. Counted apart
 * from each time something else took the copy's memory (the characters' shadow map): waters after that need a new copy
 * anyway, and the first one was made for them as well, the whole screen twice (r10c, 2026-12-27) */
#define REFRACTION_SPANS 4
static f32 refraction_need[2][REFRACTION_SPANS][4];
static u32 refraction_need_frame;
static int refraction_span;
static int refraction_target; /* the render target it shows, -1 = its own texture */

/* the part of the screen the culled model covers, and how far (rows) the bending reaches beyond it */
static void refraction_bounds(const f32 mv[3][4], int pow, f32 box[4])
{
    const NrMesh *m = nr_culled_mesh;
    f32 k = power_of_two(-m->frac), rows = pow * (2.0f / 512.0f * 1.35f / 168.0f * 48.0f) * SCR_H + 4.0f;
    f32 x0 = SCR_W, y0 = SCR_H, x1 = 0.0f, y1 = 0.0f;
    for (int i = 0; i < 8; i++) {
        f32 p[3] = {(i & 1 ? m->box.bmax : m->box.bmin)[0] * k, (i & 2 ? m->box.bmax : m->box.bmin)[1] * k,
                    (i & 4 ? m->box.bmax : m->box.bmin)[2] * k},
            v[3];
        for (int r = 0; r < 3; r++) {
            v[r] = mv[r][0] * p[0] + mv[r][1] * p[1] + mv[r][2] * p[2] + mv[r][3];
        }
        if (v[2] > -1.0f) { /* reaches behind the camera */
            x0 = y0 = 0.0f, x1 = SCR_W, y1 = SCR_H;
            break;
        }
        f32 x = viewport_center_x - viewport_half_width * (proj[0][0] * v[0] + proj[0][2] * v[2]) / v[2],
            y = viewport_center_y + viewport_half_height * (proj[1][1] * v[1] + proj[1][2] * v[2]) / v[2];
        x0 = fminf(x0, x), x1 = fmaxf(x1, x), y0 = fminf(y0, y), y1 = fmaxf(y1, y);
    }
    box[0] = fmaxf(x0 - 4.0f, 0.0f), box[1] = fmaxf(y0 - rows, 0.0f);
    box[2] = fminf(x1 + 4.0f, SCR_W), box[3] = fminf(y1 + rows, SCR_H);
}

static void refraction_join(f32 box[4], const f32 with[4])
{
    if (with[0] < with[2]) {
        box[0] = fminf(box[0], with[0]), box[1] = fminf(box[1], with[1]);
        box[2] = fmaxf(box[2], with[2]), box[3] = fmaxf(box[3], with[3]);
    }
}

/* the model drawn next is this water's background, mv: its place; 0: normal draws again */
int nr_refraction(int pow, int target, const f32 mv[3][4])
{
    if (pow && (!refraction_on || !efb_copy_vram_offset || !frame_open || target_corner || projection_type != 0 ||
                nr_draw_id_on || !nr_culled_mesh)) {
        return 0;
    }
    f32 box[4] = {0, 0, 0, 0};
    if (pow) {
        refraction_bounds(mv, pow, box);
        if (box[0] >= box[2] || box[1] >= box[3]) {
            return 0;
        }
        if (refraction_need_frame != stat_frames) {
            if (refraction_need_frame + 1 == stat_frames) {
                memcpy(refraction_need[1], refraction_need[0], sizeof refraction_need[1]);
            } else {
                memset(refraction_need[1], 0, sizeof refraction_need[1]);
            }
            memset(refraction_need[0], 0, sizeof refraction_need[0]);
            refraction_need_frame = stat_frames;
            refraction_span = 0;
        } else if (refraction_copies != efb_copies_made && refraction_span < REFRACTION_SPANS - 1) {
            refraction_span++;
        }
        f32 *need = refraction_need[0][refraction_span];
        if (need[0] < need[2]) {
            refraction_join(need, box);
        } else {
            memcpy(need, box, sizeof box);
        }
    }
    const f32 *had = refraction_box;
    if (pow && !(refraction_copied == stat_frames && refraction_copies == efb_copies_made && box[0] >= had[0] &&
                 box[1] >= had[1] && box[2] <= had[2] && box[3] <= had[3])) {
        refraction_join(box, refraction_need[1][refraction_span]);
        memcpy(refraction_box, box, sizeof box);
        imm_batch_flush();
        nr_billboard_flush();
        if (clear_pending) {
            frame_clear();
        }
        haze_copy(box, REFRACTION_ROWS, 0, 0, 0);
        nr_forget();
        matrix_epoch++;
        refraction_copied = stat_frames;
        refraction_copies = efb_copies_made;
    }
    refraction_now = pow;
    refraction_target = target >= 0 && render_targets[target].texels ? target : -1;
    target_shown = pow ? TARGET_REFRACTION : -1;
    return 1;
}
/* the water's own draw comes next, 0 .. 255 of it over the bent background (Refract_ratio): its vertex colours have no
 * opacity */
void nr_refraction_mix(int opacity)
{
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, opacity * 0x010101, (255 - opacity) * 0x010101);
    model_state_blend = -1; /* the next nr_model_blend sends its own again */
}
/* texture coordinates from the vertex position (the GE's texture matrix): rows for u, v, q over the model's space `m`,
 * whose unit is the GE's: 16 bit positions are -1 .. 1 */
static void refraction_matrix(const f32 row[3][4], const f32 m[3][4], int frac)
{
    f32 k = power_of_two(15 - frac), t[3][4];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            t[i][j] = row[i][0] * m[0][j] + row[i][1] * m[1][j] + row[i][2] * m[2][j] + (j == 3 ? row[i][3] : 0.0f);
        }
    }
    ScePspFMatrix4 g = {{t[0][0] * k, t[1][0] * k, t[2][0] * k, 0},
                        {t[0][1] * k, t[1][1] * k, t[2][1] * k, 0},
                        {t[0][2] * k, t[1][2] * k, t[2][2] * k, 0},
                        {t[0][3], t[1][3], t[2][3], 1}};
    sceGuSetMatrix(GU_TEXTURE, &g);
}
static void refraction_bind(void)
{
    sceGuDisable(GU_ALPHA_TEST);
    if (refraction_now < 0) { /* after the part's state list: its texture and texture coordinates */
        if (refraction_target >= 0) {
            target_texture(refraction_target);
        }
        ge_tex_replace(GU_TCC_RGB);
        return;
    }
    sceGuEnable(GU_TEXTURE_2D);
    ge_tex_mode(EFB_COPY_PSM, 0, 0);
    sceGuTexImage(0, 256, REFRACTION_ROWS, EFB_COPY_STRIDE, (void *)(0x04000000u + efb_copy_vram_offset));
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    ge_tex_replace(GU_TCC_RGB);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
    sceGuTexFlush();
}
/* after dl_matrices: mv = model to view space */
static void refraction_draw(NrMesh *m, const f32 mv[3][4], f32 depth, f32 k)
{
    int pow = refraction_now;
    f32 move = pow * (2.0f / 512.0f * 1.35f / 168.0f) * SCR_H;
    ge_lighting_off();
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_BLEND);
    sceGuDepthMask(GU_TRUE);
    sceGuEnable(GU_STENCIL_TEST);
    sceGuStencilFunc(GU_ALWAYS, 0xFF, 0xFF);
    sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE);
    sceGuEnable(GU_COLOR_TEST);
    refraction_now = -1;
    sceGuPixelMask(~SPECULAR_BIT);
    sceGuColorFunc(GU_EQUAL, 0x8000, 0x8000); /* green 128 and up */
    nr_submit_rigid(m, mv, depth, k);
    sceGuDisable(GU_COLOR_TEST);
    refraction_now = pow;
    sceGuPixelMask(0xFF000000u & ~SPECULAR_BIT);
    sceGuTexMapMode(GU_TEXTURE_MATRIX, 0, 0);
    sceGuTexProjMapMode(GU_POSITION);
    refraction_bind();
    {
        const f32 step = 48.0f; /* between the texels of usual ripples, 128 - 24 and 128 + 24 */
        const f32 u = 1.0f / 512.0f, v = 1.0f / SCR_H, cx = viewport_center_x * u,
                  cy = (viewport_center_y + step * move) * v, hw = viewport_half_width * u,
                  hh = viewport_half_height * v;
        const f32 row[3][4] = {{hw * proj[0][0], 0, hw * proj[0][2] - cx, hw * proj[0][3]},
                               {0, -hh * proj[1][1], -hh * proj[1][2] - cy, -hh * proj[1][3]},
                               {0, 0, -1, 0}};
        refraction_matrix(row, mv, m->frac);
        sceGuStencilFunc(GU_EQUAL, 1, 1);
        sceGuStencilOp(GU_KEEP, GU_KEEP, GU_ZERO);
        nr_submit_rigid(m, mv, depth, k);
    }
    specular_bump_end();
    sceGuTexMapMode(GU_TEXTURE_COORDS, 0, 0);
    ge_clut = 0;
    ge_ext_gen++; /* nr_model_state sends all of it again */
    model_state_blend = -1;
    ge_light_count = -1;
    ge_lighting_on = -1;
    ge_ambient = 0x12345678u;
    ge_diff_bad = 1;
    nr_forget();
    matrix_epoch++;
    refraction_drawn++;
}
