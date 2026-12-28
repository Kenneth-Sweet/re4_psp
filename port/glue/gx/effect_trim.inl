/* effect_trim.inl: a blended effect quad is cut to the part of its picture that can change a pixel (2026-12-26). Part
 * of gx.c. Mist and smoke are large, faint quads: r10c's waterfall fills 8 screens a frame, 1.4 ms each. The GE
 * multiplies the picture's alpha by the quad's; where that is below 4 of 255 the blend changes nothing to see. So each
 * picture has eight-sided outlines of its texels above some alphas, and the quad is drawn as the outline for its own. */
#define TRIM_LEVELS 12
static const u8 trim_alpha[TRIM_LEVELS] = {0, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192};
#define TRIM_VISIBLE 1024     /* picture alpha x quad alpha, of 255 x 255: at most 4 of 255 in the picture */
#define TRIM_MIN_PIXELS 48.0f /* a smaller quad costs less than the outline's corners */
/* disc/fxtrim.bin (port/tools/fxtrim.py). cut: the outline as limits of u, v, u + v, u - v + 1, in 1/254 (sums: 1/127);
 * lo > hi = no texel that bright */
typedef struct {
    u32 key;
    u16 w, h;
    u8 cut[TRIM_LEVELS][8];
} TrimTexture;
static TrimTexture *trim_textures;
static u32 trim_count;
static int trim_on = -1;

static void trim_load(void)
{
    char path[256] = {0};
    trim_on = !glue_switch_text("trim.txt", path, 4) || path[0] != '0'; /* "0": whole quads */
    snprintf(path, sizeof path, "%sdisc/fxtrim.bin", glue_root);
    SceUID file = sceIoOpen(path, PSP_O_RDONLY, 0);
    u32 head[2] = {0, 0};
    if (file >= 0 && sceIoRead(file, head, sizeof head) == sizeof head && head[0] == 0x52545846u && head[1] < 4096) {
        int size = head[1] * sizeof *trim_textures;
        trim_textures = malloc(size);
        if (trim_textures && sceIoRead(file, trim_textures, size) == size) {
            trim_count = head[1];
        }
    }
    if (file >= 0) {
        sceIoClose(file);
    }
    glue_log("gx: outlines of %u effect pictures\n", trim_count);
}

static const TrimTexture *trim_find(const TexObj *t)
{
    u32 a = 0, b = trim_count;
    while (a < b) {
        u32 mid = (a + b) / 2;
        if (trim_textures[mid].key < t->key) {
            a = mid + 1;
        } else {
            b = mid;
        }
    }
    return a < trim_count && trim_textures[a].key == t->key && trim_textures[a].w == t->w && trim_textures[a].h == t->h
               ? &trim_textures[a]
               : 0;
}

static int trim_can(const GeMode *m, const TexObj *t)
{
    if (trim_on < 0) {
        trim_load();
    }
    return projection_type == 0 && t->fmt == 14 && t->lv <= 1 && t->w >= 32 && t->h >= 32 &&
           !(t->w & (t->w - 1)) && !(t->h & (t->h - 1)) && m->op == 1 && m->src == GE_F_SA &&
           (m->dst == GE_F_ISA || m->dst == GE_ONE) && !(m->fl & (GE_ZW | GE_AW | GE_CULL)) && (m->tfx & 15) == GE_T_MODA;
}

/* q: a quad of the batch. Returns the corners put into o (3 to 8), 0 = nothing to see, -1 = draw it as it is */
static int trim_quad(const TrimTexture *t, const GeVtx *q, GeVtx o[8])
{
    u32 alpha = q[0].c >> 24;
    if (q[1].c != q[0].c || q[2].c != q[0].c || q[3].c != q[0].c) {
        return -1;
    }
    int l = TRIM_LEVELS;
    while (l && trim_alpha[l - 1] * alpha > TRIM_VISIBLE) {
        l--;
    }
    if (!l) {
        return -1;
    }
    const u8 *cut = t->cut[l - 1];
    if (!alpha || cut[0] > cut[1]) {
        return 0;
    }
    const GeVtx *at[2][2] = {{0, 0}, {0, 0}};
    f32 near = 1e9f, x = 0.0f, y = 0.0f;
    for (int i = 0; i < 4; i++) {
        if ((q[i].u != 0.0f && q[i].u != 1.0f) || (q[i].v != 0.0f && q[i].v != 1.0f)) {
            return -1;
        }
        at[q[i].v != 0.0f][q[i].u != 0.0f] = q + i;
        near = -q[i].z < near ? -q[i].z : near;
        x = fmaxf(x, fabsf(q[i].x - q[0].x));
        y = fmaxf(y, fabsf(q[i].y - q[0].y));
    }
    const GeVtx *a = at[0][0], *b = at[0][1], *c = at[1][0], *d = at[1][1];
    if (!a || !b || !c || !d || (near > 0.0f && fmaxf(x, y) * proj[0][0] * 240.0f < TRIM_MIN_PIXELS * near)) {
        return -1;
    }
    f32 ux = b->x - a->x, uy = b->y - a->y, uz = b->z - a->z, vx = c->x - a->x, vy = c->y - a->y, vz = c->z - a->z;
    f32 off = fabsf(a->x + ux + vx - d->x) + fabsf(a->y + uy + vy - d->y) + fabsf(a->z + uz + vz - d->z);
    if (off > 0.01f * (x + y)) { /* not a parallelogram */
        return -1;
    }
    f32 u0 = cut[0] / 254.0f, u1 = cut[1] / 254.0f, v0 = cut[2] / 254.0f, v1 = cut[3] / 254.0f, s0 = cut[4] / 127.0f,
        s1 = cut[5] / 127.0f, d0 = cut[6] / 127.0f - 1.0f, d1 = cut[7] / 127.0f - 1.0f;
    /* around the outline; the corners of a side that the diagonals leave no length for fall together */
    f32 p[8][2] = {{fmaxf(u0, s0 - v0), v0}, {fminf(u1, v0 + d1), v0}, {u1, fmaxf(v0, u1 - d1)}, {u1, fminf(v1, s1 - u1)},
                   {fminf(u1, s1 - v1), v1}, {fmaxf(u0, v1 + d0), v1}, {u0, fminf(v1, u0 - d0)}, {u0, fmaxf(v0, s0 - u0)}};
    int n = 0;
    for (int i = 0; i < 8; i++) {
        f32 u = p[i][0], v = p[i][1];
        if (n && fabsf(u - o[n - 1].u) + fabsf(v - o[n - 1].v) < 0.01f) {
            continue;
        }
        o[n++] = (GeVtx){u, v, a->c, a->x + ux * u + vx * v, a->y + uy * u + vy * v, a->z + uz * u + vz * v};
    }
    return n < 3 ? 0 : n;
}
