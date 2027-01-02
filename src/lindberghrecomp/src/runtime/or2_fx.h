/* Flat effects in depth, for or2_eye.h's draws. Included by stereo.c.
 *
 * The game draws its race display and its glares with the same sprite code. A
 * display piece keeps its place on the screen; a glare is put there again
 * every picture by the race camera, so it wanders. What wanders belongs in
 * the world. Trails and smoke are true 3D but run through the camera, which
 * on a monitor is a wisp and in a headset is a sheet across both eyes: the
 * part nearer than arm's reach is left out. */
extern GLfloat or2_nv_pose[84 * 4];      /* the vertex programs' c[8..91] */

static int   g_or2_sprite;              /* inside the game's display sprites */
static float g_fx_trail = 3.0f, g_fx_smoke = 1.6f, g_fx_puff = 1;     /* metres from the camera */
static int   g_fx_aa = 1;
static unsigned g_mark = ~0u, g_marks;  /* a picture whose draws are listed and saved */

void stereo_or2_sprite(int in) { g_or2_sprite = in; }

typedef struct {
    GLuint tex; uint32_t hash; int w, h;
    int told, force;                    /* force: a kind from vr-effects.txt, -1 none */
    unsigned frame, age, uses, most;
    float x, y, x0, x1, y0, y1, moving;
    int scene;
    struct { float x, y; unsigned frame, run; } still[12];  /* places it has kept: display pieces that share its picture */
} FxTex;
static FxTex g_fx[256];
static unsigned g_nfx;
static struct { uint32_t hash; int kind; } g_fx_rule[64];
static unsigned g_nfx_rule;
static struct { uint32_t hash; int count; } g_fx_hide[32];      /* pieces of the world left out in the driver's seat */
static unsigned g_nfx_hide;
static int g_limbs_on = 1, g_limb_shoes, g_limb_show = 1, g_limb_menu;     /* or2_limbs.h */

static void fx_settings(void)
{
    FILE *f = fopen("../../../vr-effects.txt", "r");
    if (!f) return;
    char line[256], a[64], b[64];
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%63s %63s", a, b) != 2 || a[0] == '#') continue;
        if (!strcmp(a, "trail_near")) g_fx_trail = (float)atof(b);
        else if (!strcmp(a, "smoke_near")) g_fx_smoke = (float)atof(b);
        else if (!strcmp(a, "smoke_size")) g_fx_puff = (float)atof(b);
        else if (!strcmp(a, "smooth_edges")) g_fx_aa = atoi(b);
        else if (!strcmp(a, "limbs")) g_limbs_on = atoi(b);
        else if (!strcmp(a, "shoes")) g_limb_shoes = !strcmp(b, "trainers") ? 1 : !strcmp(b, "heels") ? 2 : !strcmp(b, "sandals") ? 3 : 0;
        else if (!strcmp(a, "hide_draw")) {
            int n = 0;
            if (g_nfx_hide < 32 && sscanf(line, "%*s %*s %d", &n) == 1) { g_fx_hide[g_nfx_hide].hash = (uint32_t)strtoul(b, NULL, 16); g_fx_hide[g_nfx_hide++].count = n; }
        }
        else if (g_nfx_rule < 64) {
            int k = !strcmp(b, "display") ? EYE_HUD : !strcmp(b, "far") ? EYE_SKY : !strcmp(b, "near") ? EYE_NEAR : !strcmp(b, "hide") ? EYE_DROP : -1;
            if (k >= 0) { g_fx_rule[g_nfx_rule].hash = (uint32_t)strtoul(a, NULL, 16); g_fx_rule[g_nfx_rule++].kind = k; }
        }
    }
    fclose(f);
    fprintf(stderr, "[fx] vr-effects.txt: %u textures, trail %.1f, smoke %.1f, smooth edges %d\n", g_nfx_rule, g_fx_trail, g_fx_smoke, g_fx_aa);
}

static void fx_forget(GLuint tex)
{
    for (unsigned i = 0; i < g_nfx; i++) if (g_fx[i].tex == tex) { g_fx[i] = g_fx[--g_nfx]; return; }
}

/* A name for a picture that is the same on every run: its size and a hash of
 * a small level. The texture is the one bound to unit 0. */
static void fx_name(FxTex *t)
{
    GLint unit = 0, w = 0, h = 0, pack = 0, level = 0, row = 0, align = 4;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    if (unit != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    t->w = w; t->h = h;
    GLint lw = w, lh = h;
    while (lw > 64 || lh > 64) {
        GLint nw = 0, nh = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, level + 1, GL_TEXTURE_WIDTH, &nw);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, level + 1, GL_TEXTURE_HEIGHT, &nh);
        if (nw < 1 || nh < 1) break;
        level++; lw = nw; lh = nh;
    }
    uint32_t k = 2166136261u;
    if (lw > 0 && lh > 0 && lw <= 2048 && lh <= 2048) {
        unsigned char *px = (unsigned char *)malloc((size_t)lw * lh * 4);
        if (px) {
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack); glGetIntegerv(GL_PACK_ROW_LENGTH, &row); glGetIntegerv(GL_PACK_ALIGNMENT, &align);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); glPixelStorei(GL_PACK_ROW_LENGTH, 0); glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glGetTexImage(GL_TEXTURE_2D, level, GL_RGBA, GL_UNSIGNED_BYTE, px);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack); glPixelStorei(GL_PACK_ROW_LENGTH, row); glPixelStorei(GL_PACK_ALIGNMENT, align);
            for (size_t i = 0; i < (size_t)lw * lh * 4; i++) k = (k ^ (px[i] >> 3)) * 16777619u;
            free(px);
        }
    }
    t->hash = (k ^ (uint32_t)w) * 16777619u ^ (uint32_t)h;
    if (unit != GL_TEXTURE0) glActiveTexture((GLenum)unit);
}

static FxTex *fx_texture(GLuint tex)
{
    for (unsigned i = 0; i < g_nfx; i++) if (g_fx[i].tex == tex) return &g_fx[i];
    if (g_nfx == sizeof g_fx / sizeof *g_fx) g_nfx = 0;     /* start over rather than stop learning */
    FxTex *t = &g_fx[g_nfx++];
    memset(t, 0, sizeof *t);
    t->tex = tex; t->force = -1; t->frame = ~0u - 8;
    for (int i = 0; i < 12; i++) t->still[i].frame = g_frame - 100;
    fx_name(t);
    for (unsigned i = 0; i < g_nfx_rule; i++) if (g_fx_rule[i].hash == t->hash) t->force = g_fx_rule[i].kind;
    return t;
}

/* A piece drawn at the very same place for most of a second is the display's,
 * whatever else is cut from the same picture (the rival's marker shares one
 * with the rev counter). */
static int fx_still(FxTex *t, const float *box)
{
    float x = (box[0] + box[2]) / 2, y = (box[1] + box[3]) / 2;
    int old = 0;
    for (int i = 0; i < 12; i++) {
        if (g_frame - t->still[i].frame <= 1 && fabsf(x - t->still[i].x) + fabsf(y - t->still[i].y) < 0.0003f) {
            if (!g_replaying && t->still[i].frame != g_frame) { t->still[i].frame = g_frame; t->still[i].run++; }
            return t->still[i].run >= 40;
        }
        if (g_frame - t->still[i].frame > g_frame - t->still[old].frame) old = i;
    }
    if (!g_replaying) { t->still[old].x = x; t->still[old].y = y; t->still[old].frame = g_frame; t->still[old].run = 0; }
    return 0;
}

/* Learns from the first eye's draw: does this sprite wander? */
static void fx_learn(FxTex *t, const float *box)
{
    if (t->frame == g_frame) { if (++t->uses > t->most) t->most = t->uses; return; }
    float x = (box[0] + box[2]) / 2, y = (box[1] + box[3]) / 2;
    if (g_frame - t->frame != 1) { t->age = 0; t->moving = 0; t->x0 = t->x1 = x; t->y0 = t->y1 = y; }
    else {
        int moved = fabsf(x - t->x) + fabsf(y - t->y) > 0.0004f;
        t->age++;
        t->moving += 0.05f * ((float)moved - t->moving);
        if (x < t->x0) t->x0 = x; if (x > t->x1) t->x1 = x; if (y < t->y0) t->y0 = y; if (y > t->y1) t->y1 = y;
    }
    t->x = x; t->y = y; t->frame = g_frame; t->uses = 1;
    if (!t->most) t->most = 1;
    int far_enough = (t->x1 - t->x0) + (t->y1 - t->y0) > 0.26f;
    if (!t->scene && t->most <= 3 && t->age >= 45 && t->moving > 0.7f && far_enough) t->scene = 1;
    else if (t->scene && t->most > 3) t->scene = 0;     /* letters, after all */
}

static float fx_ground(const float *box);

/* A marker over another car (Rival): a sprite that wanders both ways with the
 * road while everything about its shape stays as it is. Several may be up at
 * once, cut from the picture the rev counter is on, so each is followed by
 * itself; text that slides in goes one way only, a needle changes shape. */
typedef struct { GLuint tex; float x, y, shape, size, x0, x1, y0, y1, moving; signed char way; int turns, age; unsigned frame; int tag; } FxTrack;
static FxTrack g_fx_track[48];
static struct { GLuint tex; float shape, size; } g_fx_mark[8]; static int g_nfx_mark;
static int fx_follows(const FxTex *tx, const float *box)
{
    const float w = box[2] - box[0], h = box[3] - box[1], x = (box[0] + box[2]) / 2, y = (box[1] + box[3]) / 2;
    if (w < 0.01f || h < 0.01f || w > 0.4f || h > 0.4f) return 0;
    if (g_replaying) {                  /* the other eye's: as it was for the first */
        for (int i = 0; i < 48; i++) if (g_fx_track[i].tex == tx->tex && g_fx_track[i].frame == g_frame && fabsf(g_fx_track[i].x - x) + fabsf(g_fx_track[i].y - y) < 1e-4f) return g_fx_track[i].tag;
        return 0;
    }
    const float shape = w / h, size = w;
    int best = -1, old = 0; float near_ = 0.16f;
    for (int i = 0; i < 48; i++) {
        FxTrack *k = &g_fx_track[i];
        if (g_frame - k->frame > g_frame - g_fx_track[old].frame) old = i;
        if (k->tex != tx->tex || g_frame - k->frame != 1 || fabsf(k->shape - shape) > 0.04f * shape || fabsf(k->size - size) > 0.12f * size) continue;
        const float d = fabsf(k->x - x) + fabsf(k->y - y);
        if (d < near_) { near_ = d; best = i; }
    }
    int known = 0;
    for (int i = 0; i < g_nfx_mark; i++) if (g_fx_mark[i].tex == tx->tex && fabsf(g_fx_mark[i].shape - shape) < 0.04f * shape && fabsf(g_fx_mark[i].size - size) < 0.35f * size) known = 1;
    if (best < 0) { g_fx_track[old] = (FxTrack){ tx->tex, x, y, shape, size, x, x, y, y, 0, 0, 0, 0, g_frame, known }; return known; }
    FxTrack *k = &g_fx_track[best]; const float dx = x - k->x, dy = y - k->y;
    k->moving += 0.05f * ((float)(fabsf(dx) + fabsf(dy) > 0.0004f) - k->moving);
    const int way = dx > 0.0006f ? 1 : dx < -0.0006f ? -1 : 0;
    if (way && way != k->way) { if (k->way) k->turns++; k->way = (signed char)way; }
    k->x = x; k->y = y; k->size = size; k->frame = g_frame; k->age++;
    if (x < k->x0) k->x0 = x; if (x > k->x1) k->x1 = x; if (y < k->y0) k->y0 = y; if (y > k->y1) k->y1 = y;
    if (!known && k->age >= 60 && k->moving > 0.6f && k->turns >= 3 && k->x1 - k->x0 > 0.02f && k->y1 - k->y0 > 0.01f && k->x1 - k->x0 + k->y1 - k->y0 > 0.06f) {
        const int at = g_nfx_mark < 8 ? g_nfx_mark++ : (int)(g_frame % 8);
        g_fx_mark[at].tex = tx->tex; g_fx_mark[at].shape = shape; g_fx_mark[at].size = size; known = 1;
        fprintf(stderr, "[fx] frame %u: a marker that follows a car, picture %u, %.3f x %.3f, at %.2f %.2f\n", g_frame, tx->tex, w, h, x, y);
    }
    return k->tag = known && !(k->age > 60 && k->moving < 0.05f);
}

static int fx_kind(const float *box, GLint src, GLint dst)
{
    static const char *const names[] = { "plain", "world", "display", "far", "near", "hidden" };
    FxTex *t = fx_texture(g_tex2d_on ? g_tex2d_bound : 0);
    if (!g_replaying) fx_learn(t, box);
    const int still = g_or2_sprite && fx_still(t, box);
    int kind = EYE_HUD;
    g_fx_tag = g_or2_sprite && t->force < 0 && g_vr_world && fx_follows(t, box);
    if (t->force >= 0) kind = t->force;
    else if (g_fx_tag) kind = EYE_SKY;
    else if (!g_or2_sprite || (t->scene && !still)) kind = dst == GL_ONE && fx_ground(box) < 150 ? EYE_NEAR : EYE_SKY;
    if (!g_replaying && (t->told != kind + 1 || g_mark == g_frame)) {
        static unsigned lines;
        if (g_mark == g_frame || lines++ < 400)
            fprintf(stderr, "[fx] %s%08x %dx%d %s: %s, blend %#x/%#x, box %.2f,%.2f..%.2f,%.2f, frame %u\n", g_mark == g_frame ? "mark " : "",
                    t->hash, t->w, t->h, g_or2_sprite ? "sprite" : "scene", names[kind], src, dst, box[0], box[1], box[2], box[3], g_frame);
        t->told = kind + 1;
    }
    return kind;
}

/* ---- trails and smoke ---- */
/* Which program registers hold this draw's whole transform: the ones whose
 * clip depth and w agree the way the projection makes them. */
static const float *fx_transform(const float *P, const unsigned char *v, uint32_t stride, int count)
{
    static const int at[] = { 8, 24, 12, 16, 20 };
    for (unsigned a = 0; a < sizeof at / sizeof *at; a++) {
        const float *c = or2_nv_pose + (at[a] - 8) * 4;
        int good = 0, tried = 0;
        for (int i = 0; i < count; i += count / 3 + 1, tried++) {
            float p[3]; memcpy(p, v + (size_t)i * stride, 12);
            float z = c[8] * p[0] + c[9] * p[1] + c[10] * p[2] + c[11], w = c[12] * p[0] + c[13] * p[1] + c[14] * p[2] + c[15];
            if (fabsf(z + P[10] * w - P[14]) < 0.02f + 2e-5f * fabsf(w) && fabsf(w) > 1e-4f) good++;
        }
        if (tried && good == tried) return c;
    }
    return NULL;
}

/* Draws an unindexed batch without its nearest part. 1: drawn (or nothing left). */
static int fx_trim(CPU *c, const float *P, int program)
{
    GLenum mode = A32(0);
    int first = AI32(1), count = AI32(2);
    const Arr *a = &g_arr[ARR_VERTEX];
    if (mode == GL_QUADS && program && !g_tex2d_on && !g_replaying) {
        float mv[16]; glGetFloatv(GL_MODELVIEW_MATRIX, mv); seat_drawn(mv);
    }
    if (count < 4 || count > 16384 || first < 0 || !a->on || a->vbo || !a->ptr || a->size < 3 || a->type != GL_FLOAT) return 0;
    uint32_t stride = a->stride ? (uint32_t)a->stride : (uint32_t)a->size * 4;
    const unsigned char *v = (const unsigned char *)GP(a->ptr) + (size_t)first * stride;
    float nearest = 1e9f, farthest = -1e9f;
    int done = 0;
    if (mode == GL_TRIANGLE_STRIP && program) {
        const float *t = fx_transform(P, v, stride, count);
        if (t) {
            int best = 0, len = 0, from = -1;
            for (int i = 0; i <= count - 2; i += 2) {
                int out = 0;
                for (int k = 0; k < 2; k++) {
                    float p[3]; memcpy(p, v + (size_t)(i + k) * stride, 12);
                    float w = t[12] * p[0] + t[13] * p[1] + t[14] * p[2] + t[15];
                    if (w < nearest) nearest = w; if (w > farthest) farthest = w;
                    if (w < g_fx_trail) out = 1;
                }
                if (out) from = -1;
                else { if (from < 0) from = i; if (i + 2 - from > len) { best = from; len = i + 2 - from; } }
            }
            if (nearest < g_fx_trail) { if (len >= 4) glDrawArrays(mode, first + best, len); done = 1; }
        }
    } else if (mode == GL_QUADS && !program && !gl_bound_buffer(GL_ELEMENT_ARRAY_BUFFER)) {
        static GLushort index[16384];
        float mv[16]; int n = 0;
        glGetFloatv(GL_MODELVIEW_MATRIX, mv);
        for (int i = 0; i + 3 < count; i += 4) {
            int out = 0; float p[4][3];
            for (int k = 0; k < 4; k++) {
                memcpy(p[k], v + (size_t)(i + k) * stride, 12);
                float w = -(mv[2] * p[k][0] + mv[6] * p[k][1] + mv[10] * p[k][2] + mv[14]);
                if (w < g_fx_smoke) out = 1;
            }
            if (!memcmp(p[0], p[1], 12) && !memcmp(p[0], p[2], 12)) continue;       /* an unused place */
            if (!out) for (int k = 0; k < 4; k++) index[n++] = (GLushort)(first + i + k);
        }
        if (n) glDrawElements(GL_QUADS, n, GL_UNSIGNED_SHORT, index);
        done = 1;
    }
    if (g_mark == g_frame && !g_replaying) {
        GLint s = 0, d = 0; glGetIntegerv(GL_BLEND_SRC, &s); glGetIntegerv(GL_BLEND_DST, &d);
        FxTex *x = g_tex2d_on && g_tex2d_bound ? fx_texture(g_tex2d_bound) : NULL;
        float mv[16]; glGetFloatv(GL_MODELVIEW_MATRIX, mv);
        if (program && mode == GL_QUADS) fprintf(stderr, "[seat] mark body: at %.3f %.3f %.3f facing %.3f %.3f %.3f, up %.3f %.3f %.3f\n", mv[12], mv[13], mv[14], -mv[8], -mv[9], -mv[10], mv[4], mv[5], mv[6]);
        fprintf(stderr, "[fx] mark batch: mode %u, %d points, program %d, %08x %dx%d, blend %#x/%#x, depth %.2f..%.2f%s\n", mode, count, program,
                x ? x->hash : 0, x ? x->w : 0, x ? x->h : 0, s, d, nearest, farthest, done ? ", trimmed" : "");
    }
    return done;
}

/* ---- smoke, leaves and dust ----
 * The game places these on its flat screen itself, hundreds of quads in one
 * draw with each corner's depth kept for the depth test. The depth gives them
 * back their place in the world: the eye's matrix takes the game's clip space
 * whole. A quad with no depth of its own is light in the lens and goes to the
 * far distance. 1: drawn here. */
static void replay_pointer(int i, uint32_t va);
static int fx_batch(CPU *c, int program)
{
    static float pos[16384][4];
    static GLushort near_[16384], far_[16384];
    GLenum mode = A32(0);
    int first = AI32(1), count = AI32(2);
    const Arr *a = &g_arr[ARR_VERTEX];
    const float *lens = g_or2_lens;
    if (mode != GL_QUADS || program || g_or2_sprite || count <= 64 || count > 16384 || first < 0 || first + count > 16384) return 0;
    if (!a->on || a->vbo || !a->ptr || a->size < 3 || a->type != GL_FLOAT || gl_bound_buffer(GL_ELEMENT_ARRAY_BUFFER)) return 0;
    if (lens[0] == 0 || lens[5] == 0 || lens[14] == 0) return 0;
    const uint32_t stride = a->stride ? (uint32_t)a->stride : (uint32_t)a->size * 4;
    const unsigned char *v = (const unsigned char *)GP(a->ptr) + (size_t)first * stride;
    const float k = g_or2_normal[1] > 0 ? lens[5] / g_or2_normal[1] : 1;
    float mv[16], m[16], M[16], close = 1e9f, away = 0;
    int nn = 0, nf = 0, used = 0, dropped = 0, fourth = 0;
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    mat_mul(m, g_proj[g_proj_top], mv);
    for (int i = 0; i + 3 < count; i += 4) {
        float p[4][3], w[4], cx = 0, cy = 0; int deep = 1, nearer = 0;
        for (int j = 0; j < 4; j++) memcpy(p[j], v + (size_t)(i + j) * stride, 12);
        if (!memcmp(p[0], p[1], 12) && !memcmp(p[0], p[2], 12)) continue;       /* an unused place */
        used++;
        for (int j = 0; j < 4; j++) {
            float *o = pos[first + i + j], q[4];
            for (int r = 0; r < 4; r++) q[r] = m[r] * p[j][0] + m[4 + r] * p[j][1] + m[8 + r] * p[j][2] + m[12 + r];
            if (fabsf(q[3]) < 1e-9f) q[3] = 1;
            o[0] = q[0] / q[3]; o[1] = q[1] / q[3]; o[2] = q[2] / q[3]; o[3] = 1;
            cx += o[0] / 4; cy += o[1] / 4;
            const float z = o[2] + lens[10];
            w[j] = fabsf(z) > 1e-9f ? lens[14] / z : 0;
            if (!(w[j] > 0.2f && w[j] < 3000)) {        /* no depth: perhaps kept beside it, as w or 1 / w */
                float r = 1; if (stride >= 16) memcpy(&r, v + (size_t)(i + j) * stride + 12, 4);
                if (r > 1.001f && r < 3000) w[j] = r; else if (r > 1.0f / 3000 && r < 0.999f) w[j] = 1 / r; else { deep = 0; continue; }
                o[2] = lens[14] / w[j] - lens[10]; fourth++;
            }
            if (w[j] < g_fx_smoke) nearer = 1;
            if (w[j] < close) close = w[j]; if (w[j] > away) away = w[j];
        }
        if (deep) {
            if (g_vr_world && (nearer || g_fx_puff <= 0)) { dropped++; continue; }
            if (g_vr_world && g_fx_puff != 1) for (int j = 0; j < 4; j++) {
                float *o = pos[first + i + j];
                o[0] = cx + (o[0] - cx) * g_fx_puff; o[1] = cy + (o[1] - cy) * g_fx_puff;
            }
            for (int j = 0; j < 4; j++) {               /* clip space as a lens leaves it: how far it is in w (or2_split) */
                float *o = pos[first + i + j];
                for (int r = 0; r < 4; r++) o[r] *= w[j];
                near_[nn++] = (GLushort)(first + i + j);
            }
        } else {
            float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
            for (int j = 0; j < 4; j++) {
                float *o = pos[first + i + j];
                if (o[0] < x0) x0 = o[0]; if (o[0] > x1) x1 = o[0]; if (o[1] < y0) y0 = o[1]; if (o[1] > y1) y1 = o[1];
            }
            if (x0 <= -0.95f && x1 >= 0.95f && y0 <= -0.95f && y1 >= 0.95f) return 0;   /* a pass over the picture */
            for (int j = 0; j < 4; j++) {               /* its usual size: the game's lens is widened for the headset */
                float *o = pos[first + i + j];
                o[0] = cx + (o[0] - cx) * k; o[1] = cy + (o[1] - cy) * k; o[2] = 0;
                far_[nf++] = (GLushort)(first + i + j);
            }
        }
    }
    if (!g_replaying) {
        static unsigned told;
        if (g_mark == g_frame || (used && told < 6)) {
            GLint s = 0, d = 0; glGetIntegerv(GL_BLEND_SRC, &s); glGetIntegerv(GL_BLEND_DST, &d);
            float q[4] = { 0 }; int at = nn ? near_[0] : nf ? far_[0] : first;
            memcpy(q, v + (size_t)(at - first) * stride, stride >= 16 ? 16 : 12);
            fprintf(stderr, "[fx] %sflat batch: texture %u, %d points, %d quads: %d in the world, %d far, %d too near, depth %.2f..%.2f (%d from the fourth), blend %#x/%#x, depth test %d, first %.3f %.3f %.6f %.6f, frame %u\n",
                    g_mark == g_frame ? "mark " : "", g_tex2d_bound, count, used, nn / 4, nf / 4, dropped, close, away, fourth, s, d, glIsEnabled(GL_DEPTH_TEST), q[0], q[1], q[2], q[3], g_frame);
            if (used) told++;
        }
    }
    if (!nn && !nf) return 1;
    GLint vbo = 0; glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &vbo);
    if (vbo) glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexPointer(4, GL_FLOAT, 0, pos);
    if (vbo) glBindBuffer(GL_ARRAY_BUFFER, (GLuint)vbo);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    if (nn) { or2_matrix(g_eye, EYE_WORLD, lens, NULL, M); glLoadMatrixf(M); glDrawElements(GL_QUADS, nn, GL_UNSIGNED_SHORT, near_); }
    if (nf) { or2_matrix(g_eye, EYE_SKY, lens, NULL, M); glLoadMatrixf(M); glDrawElements(GL_QUADS, nf, GL_UNSIGNED_SHORT, far_); }
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glMatrixMode(g_mode);
    g_proj_dirty = 1;                       /* the next draw's own */
    replay_pointer(ARR_VERTEX, a->ptr);
    return 1;
}

/* What a marked picture draws through that nothing above lists. */
static void fx_tell(const char *n, CPU *c, int kind, const float *P)
{
    static const char *const names[] = { "plain", "world", "display", "far", "near", "hidden" };
    GLint s = 0, d = 0; glGetIntegerv(GL_BLEND_SRC, &s); glGetIntegerv(GL_BLEND_DST, &d);
    fprintf(stderr, "[fx] mark draw: %s %#x %#x %#x, texture %u%s, %s, %s, program %d, blend %#x/%#x, fb %u view %dx%d\n", n, A32(0), A32(1), A32(2),
            g_tex2d_bound, g_tex2d_on ? "" : " (off)", names[kind], is_perspective(P) ? "perspective" : "flat", glIsEnabled(GL_VERTEX_PROGRAM_ARB) != 0, s, d,
            (unsigned)g_game_fb, g_vp[2], g_vp[3]);
}

/* From the driver's seat: is this piece one to leave out? A marked picture
 * lists what stands within arm's reach, with where its own origin is. */
static int fx_close(CPU *c, const float *P)
{
    const int count = AI32(1);
    int maybe = 0;
    for (unsigned i = 0; i < g_nfx_hide; i++) maybe |= g_fx_hide[i].count == count;
    if (!maybe && (g_mark != g_frame || g_replaying)) return 0;
    if (!g_tex2d_bound) return 0;
    if (maybe) {
        const uint32_t hash = fx_texture(g_tex2d_bound)->hash;
        for (unsigned i = 0; i < g_nfx_hide; i++) if (g_fx_hide[i].count == count && g_fx_hide[i].hash == hash) return 1;
    }
    if (g_mark != g_frame || g_replaying) return 0;
    static const int at[] = { 8, 24, 12, 16, 20 };
    for (unsigned a = 0; a < sizeof at / sizeof *at; a++) {
        const float *t = or2_nv_pose + (at[a] - 8) * 4;
        int fits = fabsf(t[11] + P[10] * t[15] - P[14]) < 0.02f && fabsf(t[12]) + fabsf(t[13]) + fabsf(t[14]) > 0.1f;
        for (int i = 0; i < 3; i++) if (fabsf(t[8 + i] + P[10] * t[12 + i]) > 0.005f) fits = 0;
        if (!fits) continue;
        const float x = t[3] / P[0], y = t[7] / P[5], z = -t[15], *l = g_or2_level;
        const float q[3] = { l[0] * x + l[4] * y + l[8] * z + l[12], l[1] * x + l[5] * y + l[9] * z + l[13], l[2] * x + l[6] * y + l[10] * z + l[14] };
        if (q[0] * q[0] + q[1] * q[1] + q[2] * q[2] < 2.2f) {
            const FxTex *x_ = fx_texture(g_tex2d_bound);
            fprintf(stderr, "[seat] mark close: %08x %d, %dx%d, at %.2f %.2f %.2f, c[%d]\n", x_->hash, count, x_->w, x_->h, q[0], q[1], q[2], at[a]);
        }
        break;
    }
    return 0;
}

/* ---- marking a picture: both sticks pressed in, or Insert ---- */
static void fx_poll_mark(void)
{
    typedef DWORD (WINAPI *GetState)(DWORD, void *);
    static GetState pad; static int looked, held;
    if (!looked) {
        looked = 1;
        HMODULE m = LoadLibraryW(L"xinput1_4.dll");
        if (m) pad = (GetState)(void *)GetProcAddress(m, "XInputGetState");
    }
    int down = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    for (DWORD i = 0; pad && i < 2; i++) {
        struct { DWORD packet; WORD buttons; BYTE rest[10]; } s;
        if (!pad(i, &s) && (s.buttons & 0x00C0) == 0x00C0) down = 1;
    }
    if (down && !held && g_marks < 12) {
        g_mark = g_frame; g_marks++;
        fprintf(stderr, "[fx] mark %u: frame %u, race %d, headset world %d, seat %d, car %.3f %.3f %.3f facing %.3f %.3f %.3f\n", g_marks, g_frame, g_or2_race, g_vr_world,
                g_seat_live, g_seat_pose[12], g_seat_pose[13], g_seat_pose[14], -g_seat_pose[8], -g_seat_pose[9], -g_seat_pose[10]);
        fprintf(stderr, "[seat] mark: drawn %.3f %.3f %.3f from the place in memory, turned %.3f %.3f %.3f\n", g_seat_slow[12], g_seat_slow[13], g_seat_slow[14], g_seat_slow[8], g_seat_slow[9], g_seat_slow[6]);
    }
    held = down;
}

static void fx_save_mark(void)
{
    if (g_mark != g_frame) return;
    unsigned char *px = (unsigned char *)malloc((size_t)g_ew * g_eh * 4);
    if (!px) return;
    GLint was = 0, pack = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &was); glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); glPixelStorei(GL_PACK_ROW_LENGTH, 0); glPixelStorei(GL_PACK_SKIP_ROWS, 0); glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    for (int e = 0; e < 2; e++) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_eye_fbo[e]);
        glReadPixels(0, 0, g_ew, g_eh, GL_BGRA, GL_UNSIGNED_BYTE, px);
        int step = g_ew > 1920 ? 4 : 2, w = g_ew / step, h = g_eh / step;
        uint32_t row = ((uint32_t)w * 3 + 3) & ~3u;
        char name[96]; snprintf(name, sizeof name, "../../../vr-mark-%u-%s.bmp", g_marks, e ? "right" : "left");
        FILE *f = fopen(name, "wb");
        if (!f) continue;
        unsigned char head[54] = { 'B', 'M' }, pad[4] = { 0 };
        uint32_t v[] = { 54 + row * (uint32_t)h, 0, 54, 40, (uint32_t)w, (uint32_t)h, 1 | 24u << 16, 0, row * (uint32_t)h };
        memcpy(head + 2, v, sizeof v);
        fwrite(head, 1, 54, f);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) fwrite(px + ((size_t)y * step * g_ew + (size_t)x * step) * 4, 1, 3, f);
            fwrite(pad, 1, row - (uint32_t)w * 3, f);
        }
        fclose(f);
    }
    glPopClientAttrib();
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack); glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)was);
    free(px);
}
