/* skin_visibility.inl: the parts of a character that are off the screen (2026-12-26). Part of gx.c.
 * In the view over his shoulder Leon's legs, boots and holster are below the picture, and a shiny part is drawn up to
 * four times (specular.inl). And close to the camera the near pass (renderer_state.inl near_pass_on) draws him again
 * for the few parts that reach into its slice. Every vertex hangs on one matrix of the palette. So a part is a box per matrix, made once
 * from its vertices; it is off the screen when all of its boxes, posed, are beyond the same side. */
typedef struct {
    u16 matrix;
    s16 lo[3], hi[3];
} SkinBox;
typedef struct {
    u32 n;
    SkinBox box[];
} SkinBoxes;
#define SKIN_VISIBILITY_DIST 4000.0f /* further away the whole model is on the screen or not, and costs little */
static u32 skin_hidden; /* bit per part of the skinned model being drawn */
static u32 skin_parts_hidden;
static int skin_visibility_on = -1;

static SkinBoxes *skin_boxes_make(const GeometryEntry *e)
{
    const SkinHeader *sk = e->sk;
    u8 slot[256]; /* matrix -> box + 1 */
    memset(slot, 0, sizeof slot);
    u32 n = 0;
    for (u32 q = 0; q < sk->nb_full; q++) {
        for (u32 j = 0; j < sk->b[q].nw; j++) {
            u32 mi = sk->b[q].mats[j];
            if (mi != 0xFFFF && (mi >= 256 || (!slot[mi] && (slot[mi] = (u8)++n) == 255))) {
                return 0;
            }
        }
    }
    SkinBoxes *s = malloc(sizeof *s + n * sizeof s->box[0]);
    if (!s) {
        return 0;
    }
    s->n = n;
    for (u32 mi = 0; mi < 256; mi++) {
        if (slot[mi]) {
            s->box[slot[mi] - 1] = (SkinBox){(u16)mi, {32767, 32767, 32767}, {-32768, -32768, -32768}};
        }
    }
    int normal = e->h->flags & 1;
    for (u32 q = 0; q < sk->nb_full; q++) {
        const SkinBatch *b = &sk->b[q];
        u32 weights = (b->nw + 1) & ~1u, stride = weights + (normal ? 14 : 10);
        const u8 *v = (const u8 *)e->h + b->vb_off;
        for (u32 i = 0; i < b->nvert; i++, v += stride) {
            const s16 *p = (const s16 *)(v + stride - 6);
            for (u32 j = 0; j < b->nw; j++) {
                if (!v[j] || b->mats[j] == 0xFFFF) {
                    continue;
                }
                SkinBox *x = &s->box[slot[b->mats[j]] - 1];
                for (int a = 0; a < 3; a++) {
                    x->lo[a] = p[a] < x->lo[a] ? p[a] : x->lo[a];
                    x->hi[a] = p[a] > x->hi[a] ? p[a] : x->hi[a];
                }
            }
        }
    }
    return s;
}

/* sides: the screen's, for a posed point before the model's scale. 1: the part cannot be seen */
#define SKIN_SIDES 6
static int skin_part_hidden(const SkinBoxes *s, const f32 sides[SKIN_SIDES][4], const u32 *pal, u32 matrices)
{
    u32 beyond = (1u << SKIN_SIDES) - 1;
    for (u32 i = 0; i < s->n && beyond; i++) {
        const SkinBox *x = &s->box[i];
        if (x->lo[0] > x->hi[0]) { /* no vertex uses it */
            continue;
        }
        union {
            u32 bits;
            f32 value;
        } m[12]; /* columns, as the GE takes them (psp_bone_words.h) */
        const u32 *w = pal + 4 + (x->matrix < matrices ? x->matrix : 0) * 16 + 1;
        for (int k = 0; k < 12; k++) {
            m[k].bits = w[k] << 8;
        }
        for (int p = 0; p < SKIN_SIDES; p++) {
            const f32 *a = sides[p];
            if (!(beyond >> p & 1)) {
                continue;
            }
            f32 d = a[0] * m[9].value + a[1] * m[10].value + a[2] * m[11].value + a[3];
            for (int c = 0; c < 3; c++) {
                f32 t = (a[0] * m[c * 3].value + a[1] * m[c * 3 + 1].value + a[2] * m[c * 3 + 2].value) *
                        (1.0f / 32768.0f);
                d += t * (f32)(t > 0.0f ? x->hi[c] : x->lo[c]);
            }
            if (d >= 0.0f) {
                beyond &= ~(1u << p);
            }
        }
    }
    return beyond != 0;
}

/* sets skin_hidden for a model about to be drawn, mv: model to view space */
static void skin_visibility(NrMesh *m, const void *pal, const f32 mv[3][4], f32 depth, int far)
{
    skin_hidden = 0;
    if (skin_visibility_on < 0) {
        char v[4] = {0};
        /* "0": all parts drawn; "2": tested and drawn all the same, to compare pictures */
        skin_visibility_on = glue_switch_text("skinvis.txt", v, sizeof v) && v[0] >= '0' && v[0] <= '2' ? v[0] - '0' : 1;
    }
    if (!skin_visibility_on || far || projection_type != 0 || target_corner || depth > SKIN_VISIBILITY_DIST ||
        m->np > 32) {
        return;
    }
    if (!near_pass_drawing && m->skin_rest) { /* nothing was hidden just now */
        m->skin_rest--;
        return;
    }
    /* the sides of the screen in view space, 2 % outside it: a x + b y + c z + d >= 0 inside; 5 %
     * before the near plane, and behind the slice of the near pass */
    f32 left = -1.02f * viewport_center_x / viewport_half_width,
        right = 1.02f * (SCR_W - viewport_center_x) / viewport_half_width,
        top = 1.02f * viewport_center_y / viewport_half_height,
        bottom = -1.02f * (SCR_H - viewport_center_y) / viewport_half_height;
    const f32 view[SKIN_SIDES][4] = {{proj[0][0], 0, proj[0][2] + left, 0},
                                     {-proj[0][0], 0, -proj[0][2] - right, 0},
                                     {0, -proj[1][1], -proj[1][2] - top, 0},
                                     {0, proj[1][1], proj[1][2] + bottom, 0},
                                     {0, 0, -1, -0.95f * near_clip_distance()},
                                     {0, 0, near_pass_drawing ? 1 : 0, 1.05f * near_plane_min}};
    f32 k = power_of_two(15 - m->frac), sides[SKIN_SIDES][4];
    for (int p = 0; p < SKIN_SIDES; p++) {
        for (int c = 0; c < 4; c++) {
            sides[p][c] = (view[p][0] * mv[0][c] + view[p][1] * mv[1][c] + view[p][2] * mv[2][c]) * (c < 3 ? k : 1.0f) +
                          (c < 3 ? 0.0f : view[p][3]);
        }
    }
    for (u32 i = 0; i < m->np; i++) {
        GeometryEntry *e = m->ent[i];
        if (!e || !e->sk) {
            continue;
        }
        if (!e->skin_boxes && !e->skin_boxes_tried) {
            e->skin_boxes_tried = 1;
            e->skin_boxes = skin_boxes_make(e);
        }
        if (e->skin_boxes && skin_part_hidden(e->skin_boxes, sides, pal, ((const u32 *)pal)[1])) {
            skin_hidden |= skin_visibility_on == 2 ? 0 : 1u << i;
            skin_parts_hidden++;
        }
    }
    if (!near_pass_drawing) {
        m->skin_rest = skin_hidden ? 0 : 3;
    }
}
