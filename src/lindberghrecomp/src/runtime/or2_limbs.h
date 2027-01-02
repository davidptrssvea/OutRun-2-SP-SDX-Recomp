/* Hands, lower legs and shoes for the people in the car. Included by stereo.c.
 *
 * The game never expected anyone to sit beside its driver: arms stop at the
 * wrist and the passenger's legs at the knee. What is missing is modelled
 * here, from scratch, and grown out of the game's own pieces as they are
 * drawn: each limb is found by its shape (a forearm hangs from an upper arm
 * and nothing hangs from it), so any passenger gets her own. The skin takes
 * its colour from the picture on the piece, and is lit by the piece's own
 * vertex and fragment programs.
 *
 * Everything is worked out in the car's own axes, as or2_seat.h has them (x
 * right, y up, z to the rear, metres), and handed over in the piece's.
 * Local\vr-effects.txt: `limbs 0` turns all this off, `shoes trainers` or
 * `shoes heels` or `shoes sandals` picks for every passenger. */
#define LIMB_PIECES 96
#define LIMB_DIRS 32
enum { LIMB_NONE, LIMB_HAND, LIMB_LEGS, LIMB_WHEEL, LIMB_HEAD };

typedef struct {
    GLuint vbo, ibo, tex; GLenum mode; int count; uint32_t offset; const void *at;     /* what it is known by */
    unsigned seen, read; int nv, nt, bad, before;
    float (*v)[3], (*uv)[2]; int (*t)[3]; uint32_t sum;
    float A[16];                        /* its space to the car's, this picture */
    int role, side, person;             /* person: 0 the driver, 1 beside him */
    float joint[3], end[3], axis[3], len;       /* its own space */
    struct LimbCut { float c[3], a[3], u[3], w[3], r[LIMB_DIRS], mean; unsigned char rgb[LIMB_DIRS][3]; int open, ok; } cut[2];
    float rim, rim_off, rim_n[3], rim_thick;    /* the steering wheel */
    float hold; unsigned held;          /* a hand on its way to or from the wheel */
} Limb;
static Limb g_limb[LIMB_PIECES];
static int  g_nlimb, g_limb_head, g_limb_next = -1;
static unsigned g_limb_turn = ~0u;
static float g_limb_wheel[16]; static unsigned g_limb_wheel_at = ~0u; static Limb *g_limb_wheel_of; static unsigned g_limb_wheel_seen, g_limb_wheel_loose;
static float g_limb_floor[2][16]; static int g_limb_floor_car = -1, g_limb_floor_state; static float g_limb_knee[2][3];
static int limb_wrist_near(const float *cam, const float *p, float far_);
static float g_limb_cam[16]; static unsigned g_limb_cam_at = ~0u;       /* camera to car */

/* A sleeve, not skin: the driver's always, hers when it is wide. */
static int limb_sleeve(const Limb *l)
{
    float c[3] = { 0 };
    if (l->person == 0 || l->cut[0].mean > 0.041f) return 1;
    for (int i = 0; i < LIMB_DIRS; i++) for (int b = 0; b < 3; b++) c[b] += l->cut[0].rgb[i][b];
    return c[0] - c[2] < 0.17f * c[0];              /* paler than anybody's arm: a jacket's, however tight */
}
#define LIMB_SLEEVE(l) limb_sleeve(l)
static float l_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void  l_cross(float *o, const float *a, const float *b) { float r[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; memcpy(o, r, 12); }
static float l_unit(float *a) { float n = sqrtf(l_dot(a, a)); if (n > 1e-9f) for (int i = 0; i < 3; i++) a[i] /= n; return n; }
static void  l_off(float *a, const float *n) { float d = l_dot(a, n); for (int i = 0; i < 3; i++) a[i] -= d * n[i]; }        /* a, square to n */
static void  l_at(float *o, const float *a, float k, const float *d) { for (int i = 0; i < 3; i++) o[i] = a[i] + k * d[i]; }
static float l_far(const float *a, const float *b) { float d[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; return sqrtf(l_dot(d, d)); }
static void  l_point(float *o, const float *A, const float *p) { float r[3]; for (int i = 0; i < 3; i++) r[i] = A[i] * p[0] + A[4 + i] * p[1] + A[8 + i] * p[2] + A[12 + i]; memcpy(o, r, 12); }
static void  l_turn(float *o, const float *A, const float *p) { float r[3]; for (int i = 0; i < 3; i++) r[i] = A[i] * p[0] + A[4 + i] * p[1] + A[8 + i] * p[2]; memcpy(o, r, 12); }

/* Between her legs: x = split at the knees, slanting back to the hips when she sits turned. */
static float g_limb_lean, g_limb_lean_z;
#define LIMB_SIDE(q) ((q)[0] - g_limb_lean * ((q)[2] - g_limb_lean_z))

/* ---- the piece's own points ---- */
typedef struct { GLint on, size, type, norm, stride, buf; const char *at; } LimbArr;
static int limb_bytes(GLenum t) { return t == GL_FLOAT || t == GL_INT || t == GL_UNSIGNED_INT ? 4 : t == GL_BYTE || t == GL_UNSIGNED_BYTE ? 1 : t == GL_DOUBLE ? 8 : 2; }
static float limb_half(uint16_t h)
{
    int e = h >> 10 & 31, m = h & 1023;
    float f = e ? ldexpf(1 + m / 1024.0f, e - 15) : ldexpf(m / 1024.0f, -14);
    return h & 0x8000 ? -f : f;
}
static float limb_get(const LimbArr *a, const char *p, int i)
{
    float k = 1;
    switch (a->type) {
    case GL_FLOAT: { float f; memcpy(&f, p + 4 * i, 4); return f; }
    case GL_HALF_FLOAT: { uint16_t h; memcpy(&h, p + 2 * i, 2); return limb_half(h); }
    case GL_SHORT: { int16_t s; memcpy(&s, p + 2 * i, 2); if (a->norm) k = 32767; return s / k; }
    case GL_UNSIGNED_SHORT: { uint16_t s; memcpy(&s, p + 2 * i, 2); if (a->norm) k = 65535; return s / k; }
    case GL_BYTE: if (a->norm) k = 127; return (signed char)p[i] / k;
    case GL_UNSIGNED_BYTE: if (a->norm) k = 255; return (unsigned char)p[i] / k;
    }
    return 0;
}
static void limb_put(const LimbArr *a, char *p, int i, float f)
{
    switch (a->type) {
    case GL_FLOAT: memcpy(p + 4 * i, &f, 4); break;
    case GL_HALF_FLOAT: {
        int e = 0; float m = frexpf(fabsf(f), &e); uint16_t h = 0;
        if (m > 0 && e > -14) h = (uint16_t)((e + 14) << 10 | ((int)(m * 2048) & 1023));
        if (f < 0) h |= 0x8000;
        memcpy(p + 2 * i, &h, 2); break; }
    case GL_SHORT: { int16_t s = (int16_t)(a->norm ? f * 32767 : f); memcpy(p + 2 * i, &s, 2); break; }
    case GL_UNSIGNED_SHORT: { uint16_t s = (uint16_t)(a->norm ? f * 65535 : f); memcpy(p + 2 * i, &s, 2); break; }
    case GL_BYTE: p[i] = (char)(signed char)(a->norm ? f * 127 : f); break;
    case GL_UNSIGNED_BYTE: p[i] = (char)(unsigned char)(a->norm ? f * 255 : f); break;
    }
}

/* What the driver itself says the draw reads: true on the first pass and on
 * the second eye's alike. 1: by number (what a vertex program sees; 0 is the
 * place, 2 the normal, 8 the picture's), 0: by name. */
static int limb_arrays(LimbArr a[16])
{
    memset(a, 0, 16 * sizeof *a);
    if (glGetVertexAttribiv) {
        glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a[0].on);
        if (a[0].on) {
            for (GLuint i = 0; i < 16; i++) {
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a[i].on);
                if (!a[i].on) continue;
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &a[i].buf);
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a[i].size);
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a[i].type);
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a[i].norm);
                glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a[i].stride);
                GLvoid *p = NULL; glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &p); a[i].at = (const char *)p;
            }
            return 1;
        }
    }
    static const GLenum cap[] = { GL_VERTEX_ARRAY, 0, GL_NORMAL_ARRAY, GL_COLOR_ARRAY, 0, 0, 0, 0, GL_TEXTURE_COORD_ARRAY };
    static const GLenum q[][5] = {
        { GL_VERTEX_ARRAY_SIZE, GL_VERTEX_ARRAY_TYPE, GL_VERTEX_ARRAY_STRIDE, GL_VERTEX_ARRAY_BUFFER_BINDING, GL_VERTEX_ARRAY_POINTER }, { 0 },
        { 0, GL_NORMAL_ARRAY_TYPE, GL_NORMAL_ARRAY_STRIDE, GL_NORMAL_ARRAY_BUFFER_BINDING, GL_NORMAL_ARRAY_POINTER },
        { GL_COLOR_ARRAY_SIZE, GL_COLOR_ARRAY_TYPE, GL_COLOR_ARRAY_STRIDE, GL_COLOR_ARRAY_BUFFER_BINDING, GL_COLOR_ARRAY_POINTER }, { 0 }, { 0 }, { 0 }, { 0 },
        { GL_TEXTURE_COORD_ARRAY_SIZE, GL_TEXTURE_COORD_ARRAY_TYPE, GL_TEXTURE_COORD_ARRAY_STRIDE, GL_TEXTURE_COORD_ARRAY_BUFFER_BINDING, GL_TEXTURE_COORD_ARRAY_POINTER } };
    GLint unit = 0; glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &unit);
    if (unit != GL_TEXTURE0) glClientActiveTexture(GL_TEXTURE0);
    for (int i = 0; i < 9; i++) if (cap[i] && glIsEnabled(cap[i])) {
        a[i].on = 1; a[i].size = 3; a[i].norm = i == 2 || i == 3;
        if (q[i][0]) glGetIntegerv(q[i][0], &a[i].size);
        glGetIntegerv(q[i][1], &a[i].type); glGetIntegerv(q[i][2], &a[i].stride); glGetIntegerv(q[i][3], &a[i].buf);
        GLvoid *p = NULL; glGetPointerv(q[i][4], &p); a[i].at = (const char *)p;
    }
    if (unit != GL_TEXTURE0) glClientActiveTexture((GLenum)unit);
    return 0;
}

static void limb_point(int numbered, int i, const LimbArr *a, int stride, const void *p)
{
    if (numbered) glVertexAttribPointer((GLuint)i, a->size, (GLenum)a->type, (GLboolean)a->norm, stride, p);
    else if (i == 0) glVertexPointer(a->size, (GLenum)a->type, stride, p);
    else if (i == 2) glNormalPointer((GLenum)a->type, stride, p);
    else if (i == 3) glColorPointer(a->size, (GLenum)a->type, stride, p);
    else if (i == 8) {
        GLint unit = 0; glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &unit);
        if (unit != GL_TEXTURE0) glClientActiveTexture(GL_TEXTURE0);
        glTexCoordPointer(a->size, (GLenum)a->type, stride, p);
        if (unit != GL_TEXTURE0) glClientActiveTexture((GLenum)unit);
    }
}

/* Reads bytes of an array, wherever it lives. */
static int limb_fetch(const LimbArr *a, size_t from, size_t n, void *out)
{
    if (!a->buf) { if (!a->at) return 0; memcpy(out, a->at + from, n); return 1; }
    GLint was = 0, size = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &was);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)a->buf);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
    const size_t at = (size_t)(uintptr_t)a->at + from;
    const int ok = at + n <= (size_t)size;
    if (ok) glGetBufferSubData(GL_ARRAY_BUFFER, (GLintptr)at, (GLsizeiptr)n, out);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)was);
    return ok;
}

/* The draw's triangles and points. The caller frees v, uv and t. */
static int limb_read(GLenum mode, int count, GLenum type, uint32_t offset, float (**v)[3], float (**uv)[2], int (**t)[3], int *nv, int *nt, uint32_t *sum)
{
    LimbArr a[16];
    *v = NULL; *uv = NULL; *t = NULL; *nv = *nt = 0;
    if (count < 3 || count > 30000 || (type != GL_UNSIGNED_SHORT && type != GL_UNSIGNED_INT)) return 0;
    limb_arrays(a);
    if (!a[0].on || a[0].size < 3) return 0;
    const int ib = limb_bytes(type);
    char *raw = (char *)malloc((size_t)count * ib);
    int *ix = (int *)malloc((size_t)count * sizeof *ix), ok = raw && ix, lo = INT_MAX, hi = -1;
    if (ok) {
        GLint ibo = 0, size = 0; glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo);
        if (ibo) {
            glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
            ok = (size_t)offset + (size_t)count * ib <= (size_t)size;
            if (ok) glGetBufferSubData(GL_ELEMENT_ARRAY_BUFFER, (GLintptr)offset, (GLsizeiptr)count * ib, raw);
        } else memcpy(raw, GP(offset), (size_t)count * ib);
    }
    for (int i = 0; ok && i < count; i++) {
        if (ib == 2) { uint16_t s; memcpy(&s, raw + 2 * i, 2); ix[i] = s; } else memcpy(&ix[i], raw + 4 * i, 4);
        if (ib == 2 && ix[i] == 0xffff) { ix[i] = -1; continue; }
        if (ix[i] < 0) ok = 0;
        if (ix[i] < lo) lo = ix[i]; if (ix[i] > hi) hi = ix[i];
    }
    ok = ok && hi >= lo && hi - lo < 60000;
    const int n = ok ? hi - lo + 1 : 0;
    if (ok) {
        *v = malloc((size_t)n * sizeof **v); *uv = calloc((size_t)n, sizeof **uv); *t = malloc((size_t)count * sizeof **t);
        ok = *v && *uv && *t;
    }
    for (int k = 0; ok && k < 2; k++) {
        const LimbArr *b = &a[k ? 8 : 0];
        if (!b->on || (k && b->size < 2)) continue;
        const int elem = b->size * limb_bytes((GLenum)b->type), stride = b->stride ? b->stride : elem;
        char *p = (char *)malloc((size_t)(n - 1) * stride + elem);
        if (p && limb_fetch(b, (size_t)lo * stride, (size_t)(n - 1) * stride + elem, p)) {
            for (int i = 0; i < n; i++) for (int j = 0; j < 3 - k; j++) {
                const float f = limb_get(b, p + (size_t)i * stride, j);
                if (!(fabsf(f) < 1e6f)) ok = 0;
                if (k) (*uv)[i][j] = f; else (*v)[i][j] = f;
            }
        } else if (!k) ok = 0;
        free(p);
    }
    if (ok) {
        int m = 0, from = 0;
#define TRI(x, y, z) do { int q_[3] = { ix[x], ix[y], ix[z] }; if (q_[0] >= 0 && q_[1] >= 0 && q_[2] >= 0 && q_[0] != q_[1] && q_[1] != q_[2] && q_[0] != q_[2]) { \
        for (int j_ = 0; j_ < 3; j_++) (*t)[m][j_] = q_[j_] - lo; m++; } } while (0)
        for (int i = 0; i < count; i++) {
            if (ix[i] < 0) { from = i + 1; continue; }
            const int k = i - from;
            if (mode == GL_TRIANGLES && k % 3 == 2) TRI(i - 2, i - 1, i);
            else if (mode == GL_TRIANGLE_STRIP && k >= 2) TRI(i - 2, i - 1, i);
            else if (mode == GL_QUAD_STRIP && k >= 2) TRI(i - 2, i - 1, i);
            else if ((mode == GL_TRIANGLE_FAN || mode == GL_POLYGON) && k >= 2) TRI(from, i - 1, i);
            else if (mode == GL_QUADS && k % 4 == 3 && m + 2 <= count) { TRI(i - 3, i - 2, i - 1); TRI(i - 3, i - 1, i); }
        }
#undef TRI
        *nt = m; *nv = n;
        uint32_t h = 2166136261u;
        const unsigned char *b = (const unsigned char *)*v;
        for (size_t i = 0; i < (size_t)n * 12; i++) h = (h ^ b[i]) * 16777619u;
        *sum = h ^ (uint32_t)m * 2654435761u;
        ok = m > 0;
    }
    free(raw); free(ix);
    if (!ok) { free(*v); free(*uv); free(*t); *v = NULL; *uv = NULL; *t = NULL; *nv = *nt = 0; }
    return ok;
}

/* ---- a limb cut across ----
 * How far the skin is in each direction from the limb's middle, where a plane
 * square to it goes through. half: only what lies on that side of x = split. */
static int limb_section(const Limb *l, const float *at, const float *axis, int half, float split, struct LimbCut *cut, float (*uv)[2])
{
    struct LimbCut c = { 0 };
    float mid[3] = { 0 }; int n = 0;
    float seg[256][2][5]; int ns = 0;
    for (int i = 0; i < l->nt && ns < 256; i++) {
        const float *p[3]; float d[3], x = 0; int m = 0;
        for (int j = 0; j < 3; j++) {
            p[j] = l->v[l->t[i][j]];
            float q[3]; l_point(q, l->A, p[j]); x += LIMB_SIDE(q) / 3;
            d[j] = (p[j][0] - at[0]) * axis[0] + (p[j][1] - at[1]) * axis[1] + (p[j][2] - at[2]) * axis[2];
        }
        if (half && (x - split) * half < 0) continue;
        for (int j = 0; j < 3 && m < 2; j++) {
            const int k = (j + 1) % 3;
            if ((d[j] < 0) == (d[k] < 0)) continue;
            const float f = d[j] / (d[j] - d[k]);
            for (int b = 0; b < 3; b++) seg[ns][m][b] = p[j][b] + f * (p[k][b] - p[j][b]);
            for (int b = 0; b < 2; b++) seg[ns][m][3 + b] = l->uv[l->t[i][j]][b] + f * (l->uv[l->t[i][k]][b] - l->uv[l->t[i][j]][b]);
            m++;
        }
        if (m == 2) { ns++; }
    }
    if (ns < 3) return 0;
    float low[3] = { 1e9f, 1e9f, 1e9f }, high[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < ns; i++) for (int e = 0; e < 2; e++, n++) for (int b = 0; b < 3; b++) { if (seg[i][e][b] < low[b]) low[b] = seg[i][e][b]; if (seg[i][e][b] > high[b]) high[b] = seg[i][e][b]; }
    for (int b = 0; b < 3; b++) mid[b] = (low[b] + high[b]) / 2;
    memcpy(c.c, mid, 12); memcpy(c.a, axis, 12);
    float some[3] = { fabsf(axis[0]) < 0.7f, fabsf(axis[0]) >= 0.7f, 0 };
    l_off(some, axis); l_unit(some); memcpy(c.u, some, 12); l_cross(c.w, axis, c.u);
    int hits = 0; float sum = 0;
    for (int k = 0; k < LIMB_DIRS; k++) {
        const float g = 6.2831853f * k / LIMB_DIRS, dx = cosf(g), dy = sinf(g);
        for (int i = 0; i < ns; i++) {
            float a[3], b[3];
            for (int j = 0; j < 3; j++) { a[j] = seg[i][0][j] - mid[j]; b[j] = seg[i][1][j] - mid[j]; }
            const float ax = l_dot(a, c.u), ay = l_dot(a, c.w), bx = l_dot(b, c.u), by = l_dot(b, c.w);
            const float sa = dx * ay - dy * ax, sb = dx * by - dy * bx;
            if ((sa < 0) == (sb < 0)) continue;
            const float f = sa / (sa - sb), r = (ax + f * (bx - ax)) * dx + (ay + f * (by - ay)) * dy;
            if (r > c.r[k]) { c.r[k] = r; if (uv) for (int j = 0; j < 2; j++) uv[k][j] = seg[i][0][3 + j] + f * (seg[i][1][3 + j] - seg[i][0][3 + j]); }
        }
        if (c.r[k] > 0) { hits++; sum += c.r[k]; }
    }
    if (hits < 6) return 0;
    c.mean = sum / hits;
    for (int k = 0; k < LIMB_DIRS; k++) if (!(c.r[k] > 0)) for (int s = 1; s < LIMB_DIRS; s++) {
        const int j = (k + s) % LIMB_DIRS, i = (k + LIMB_DIRS - s) % LIMB_DIRS, w = c.r[j] > 0 ? j : c.r[i] > 0 ? i : -1;
        if (w >= 0) { c.r[k] = -c.r[w]; if (uv) memcpy(uv[k], uv[w], 8); break; }
    }
    for (int k = 0; k < LIMB_DIRS; k++) c.r[k] = fabsf(c.r[k]);
    c.ok = hits;
    *cut = c;
    return 1;
}

/* The last whole section before the limb's end: a wrist may be cut at a
 * slant, and a knee is closed by a flat lid. */
static int limb_cut(Limb *l, const float *end, const float *axis, int half, float split, struct LimbCut *out, float (*uv)[2])
{
    struct LimbCut c, back;
    float p[3], n[LIMB_DIRS][2]; int got = 0;
    l_at(p, end, -0.05f, axis);
    const float full = limb_section(l, p, axis, half, split, &back, NULL) ? back.mean : 0;
    for (float s = 0.003f; s < 0.10f; s += 0.004f) {
        l_at(p, end, -s, axis);
        if (!limb_section(l, p, axis, half, split, &c, n)) continue;
        if (!got || c.ok >= out->ok) { const int first = !got; *out = c; memcpy(uv, n, sizeof n); got = 1; if (first) out->open = c.ok < LIMB_DIRS; }
        if (c.ok == LIMB_DIRS && c.mean > full * 0.86f) { out->open = s > 0.02f; break; }
    }
    return got;
}

/* ---- who is who ---- */
static void limb_colours(Limb *l, struct LimbCut *cut, float (*uv)[2]);
/* Its colours from a little way up: the very edge lies on the picture's seam. */
static void limb_colours_in(Limb *l, struct LimbCut *cut, int half, float split, float (*uv)[2])
{
    struct LimbCut in; float n[LIMB_DIRS][2], p[3];
    for (float s = 0.028f; s > 0.01f; s -= 0.006f) {
        l_at(p, cut->c, -s, cut->a);
        if (limb_section(l, p, cut->a, half, split, &in, n) && in.ok + 2 >= cut->ok) { limb_colours(l, cut, n); return; }
    }
    limb_colours(l, cut, uv);
}

static void limb_forget(void)
{
    for (int i = 0; i < g_nlimb; i++) { free(g_limb[i].v); free(g_limb[i].uv); free(g_limb[i].t); }
    memset(g_limb, 0, sizeof g_limb);
    g_nlimb = 0; g_limb_wheel_of = NULL; g_limb_head = 0; g_limb_floor_state = 0;
}

static void limb_colours(Limb *l, struct LimbCut *cut, float (*uv)[2])
{
    GLint unit = 0, w = 0, h = 0, pack = 0, row = 0, align = 4, bound = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit); if (unit != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); glBindTexture(GL_TEXTURE_2D, l->tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    unsigned char *px = w > 0 && h > 0 && w <= 8192 && h <= 8192 ? (unsigned char *)malloc((size_t)w * h * 4) : NULL;
    if (px) {
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack); glGetIntegerv(GL_PACK_ROW_LENGTH, &row); glGetIntegerv(GL_PACK_ALIGNMENT, &align);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); glPixelStorei(GL_PACK_ROW_LENGTH, 0); glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack); glPixelStorei(GL_PACK_ROW_LENGTH, row); glPixelStorei(GL_PACK_ALIGNMENT, align);
        for (int k = 0; k < LIMB_DIRS; k++) {
            float s[3] = { 0 };                     /* a small patch: the skin's picture is grainy */
            const int cx = (int)floorf(uv[k][0] * w), cy = (int)floorf(uv[k][1] * h), rad = w >= 1024 ? 4 : 2; int n = 0;
            for (int y = -rad; y <= rad; y++) for (int x = -rad; x <= rad; x++, n++) {
                const unsigned char *q = px + 4 * ((size_t)(((cy + y) % h + h) % h) * w + ((cx + x) % w + w) % w);
                for (int b = 0; b < 3; b++) s[b] += q[b];
            }
            for (int b = 0; b < 3; b++) cut->rgb[k][b] = (unsigned char)(s[b] / n + 0.5f);
        }
        free(px);
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (unit != GL_TEXTURE0) glActiveTexture((GLenum)unit);
}

static void limb_wheel_shape(Limb *l)
{
    float C[3][3] = { { 0 } }, mid[3] = { 0 }, best = 1e9f, n[3] = { 0, 0, 1 };
    if (l->nv < 12 || l->A[14] > -0.15f) return;
    for (int i = 0; i < l->nv; i++) for (int a = 0; a < 3; a++) mid[a] += l->v[i][a] / l->nv;
    /* about its own middle: the joint may lie well behind the rim */
    for (int i = 0; i < l->nv; i++) for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) C[a][b] += (l->v[i][a] - mid[a]) * (l->v[i][b] - mid[b]) / l->nv;
    for (int i = 0; i < 24; i++) for (int j = 0; j < 48; j++) {
        const float p = 1.5707963f * i / 23, q = 6.2831853f * j / 48, d[3] = { sinf(p) * cosf(q), sinf(p) * sinf(q), cosf(p) };
        float e = 0; for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) e += d[a] * C[a][b] * d[b];
        if (e < best) { best = e; memcpy(n, d, 12); }
    }
    float R = 0, sum = 0, off = 0, in = 1e9f, u[3] = { fabsf(n[0]) < 0.7f, fabsf(n[0]) >= 0.7f, 0 }, w[3]; int m = 0; unsigned round = 0;
    l_off(u, n); l_unit(u); l_cross(w, n, u);
    for (int i = 0; i < l->nv; i++) { float q[3]; memcpy(q, l->v[i], 12); l_off(q, n); const float r = sqrtf(l_dot(q, q)); if (r > R) R = r; }
    for (int i = 0; i < l->nv; i++) {
        float q[3]; memcpy(q, l->v[i], 12); const float d = l_dot(q, n); l_off(q, n); const float r = sqrtf(l_dot(q, q));
        if (r > R - 0.035f) { sum += r; off += d; m++; if (r < in) in = r; round |= 1u << (int)((atan2f(l_dot(q, w), l_dot(q, u)) + 3.1415927f) / 6.2831855f * 11.999f); }
    }
    /* flat, and a rim all the way round */
    const float flat = C[0][0] + C[1][1] + C[2][2] - best; int sides = 0;
    for (int i = 0; i < 12; i++) sides += round >> i & 1;
    const int ok = m >= 8 && best < 0.0025f && best * 6 < flat && R > 0.13f && R < 0.27f && sides >= 9;
    static int told; if (R > 0.13f && R < 0.27f && told < 6) { told++; fprintf(stderr, "[limbs] %s: %d, %d points, across %.3f, %d on the rim, %d of 12 sides, thin %.5f flat %.5f, rim at %.3f\n", ok ? "a wheel" : "no wheel", l->count, l->nv, R, m, sides, best, flat, m ? off / m : 0); }
    if (!ok) return;
    l->role = LIMB_WHEEL; l->rim = sum / m; l->rim_off = off / m; memcpy(l->rim_n, n, 12);
    l->rim_thick = (R - in) / 2; if (l->rim_thick > 0.018f) l->rim_thick = 0.018f; if (l->rim_thick < 0.009f) l->rim_thick = 0.009f;
}

/* A thigh's end by its points alone, for one no clean cut goes through. */
static int limb_knee(const Limb *l, int s, float split, float front, const float *inv, struct LimbCut *cut, float (*uv)[2])
{
    float lo[2][3], hi[2][3], c[2][3], a[3], q[3], way[3] = { -g_limb_lean, 0, -1 }, across[3], end = -1e9f; int n[2] = { 0 };
    static const float up[3] = { 0, 1, 0 };
    (void)front; l_unit(way); l_cross(across, way, up);         /* measured along the thigh, across it and up */
    for (int b = 0; b < 3; b++) { lo[0][b] = lo[1][b] = 1e9f; hi[0][b] = hi[1][b] = -1e9f; }
    for (int i = 0; i < l->nv; i++) { l_point(q, l->A, l->v[i]); if ((LIMB_SIDE(q) > split) == s && l_dot(q, way) > end) end = l_dot(q, way); }
    for (int i = 0; i < l->nv; i++) {
        l_point(q, l->A, l->v[i]); if ((LIMB_SIDE(q) > split) != s) continue;
        const float d = end - l_dot(q, way), m[3] = { l_dot(q, across), q[1], l_dot(q, way) }; const int k = d < 0.055f ? 0 : d > 0.08f && d < 0.24f ? 1 : -1; if (k < 0) continue;
        n[k]++; for (int b = 0; b < 3; b++) { if (m[b] < lo[k][b]) lo[k][b] = m[b]; if (m[b] > hi[k][b]) hi[k][b] = m[b]; }
    }
    if (n[0] < 3) return 0;
    for (int k = 0; k < 2; k++) {
        const float x = (lo[k][0] + hi[k][0]) / 2, y = (lo[k][1] + hi[k][1]) / 2, z = k ? (lo[k][2] + hi[k][2]) / 2 : end - 0.012f;
        for (int b = 0; b < 3; b++) c[k][b] = x * across[b] + y * up[b] + z * way[b];
    }
    memcpy(a, way, 12); if (n[1] >= 3) { for (int b = 0; b < 3; b++) a[b] = c[0][b] - c[1][b]; if (l_unit(a) < 0.03f || l_dot(a, way) < 0.6f) memcpy(a, way, 12); }
    float r = ((hi[0][0] - lo[0][0]) + (hi[0][1] - lo[0][1])) / 4; if (r < 0.042f) r = 0.042f; if (r > 0.075f) r = 0.075f;
    memset(cut, 0, sizeof *cut); cut->mean = r; cut->ok = LIMB_DIRS;
    l_point(cut->c, inv, c[0]); l_turn(cut->a, inv, a); l_unit(cut->a);
    float some[3] = { fabsf(cut->a[0]) < 0.7f, fabsf(cut->a[0]) >= 0.7f, 0 };
    l_off(some, cut->a); l_unit(some); memcpy(cut->u, some, 12); l_cross(cut->w, cut->a, cut->u);
    for (int k = 0; k < LIMB_DIRS; k++) {
        const float g = 6.2831853f * k / LIMB_DIRS; float at[3], best = 1e9f;
        cut->r[k] = r; l_at(at, cut->c, r * cosf(g), cut->u); l_at(at, at, r * sinf(g), cut->w); l_at(at, at, -0.03f, cut->a);
        for (int i = 0; i < l->nv; i++) { l_point(q, l->A, l->v[i]); if ((LIMB_SIDE(q) > split) != s) continue; const float f = l_far(at, l->v[i]); if (f < best) { best = f; memcpy(uv[k], l->uv[i], 8); } }
    }
    return 1;
}

/* Once a picture, before anything is drawn: looks through the pieces of the
 * last one when there are new ones among them. */
static void limb_sort(void)
{
    if (g_limb_turn == g_frame) return;
    const unsigned last = g_limb_turn; g_limb_turn = g_frame;
    if (!g_limbs_on || g_nlimb < 6) return;
    static unsigned looked; static uint32_t had; uint32_t now = 0; int count = 0;
    for (int i = 0; i < g_nlimb; i++) if (g_limb[i].seen == last && g_limb[i].nt > 0) { now += (g_limb[i].sum + (uint32_t)i) * 2654435761u; count++; }
    int whole = 0; for (int i = 0; i < g_nlimb; i++) if (g_limb[i].seen == last) whole += g_limb[i].role == LIMB_HAND || g_limb[i].role == LIMB_LEGS ? 1 : 0;
    static unsigned tries;
    if (whole < 5) tries = 0;
    if (whole >= 5 && ((g_limb_wheel_of && g_limb_head) || tries > 5)) return;
    if (now == had && g_frame - looked < 90) return;
    static int steady; static uint32_t was;
    if (now != was) { was = now; steady = 0; return; }
    if (++steady < 4) return;                       /* all of them have been met */
    looked = g_frame; had = now; steady = 0; tries++;

    /* Pieces that hang from one joint go together. */
    struct { int n, person, limb, parent, child, big; float o[3], end[3], len; int of[24]; } g[LIMB_PIECES]; int ng = 0;
    memset(g, 0, sizeof g);
    for (int i = 0; i < g_nlimb; i++) {
        Limb *l = &g_limb[i];
        if (l->seen != last || l->nt <= 0) continue;
        int k = 0; while (k < ng && l_far(g[k].o, l->A + 12) > 0.004f) k++;
        if (k == ng) { memcpy(g[ng].o, l->A + 12, 12); g[ng].person = l->A[12] > 0; g[ng++].parent = -1; }
        if (g[k].n < 24) g[k].of[g[k].n++] = i;
    }
    for (int k = 0; k < ng; k++) {
        float mean[3] = { 0 }, d[3], width = 0; int n = 0;
        for (int p = 0; p < g[k].n; p++) { const Limb *l = &g_limb[g[k].of[p]]; g[k].big += l->nt; for (int i = 0; i < l->nv; i++, n++) { float q[3]; l_point(q, l->A, l->v[i]); for (int b = 0; b < 3; b++) mean[b] += q[b]; } }
        for (int b = 0; b < 3; b++) d[b] = mean[b] / n - g[k].o[b];
        l_unit(d);
        for (int p = 0; p < g[k].n; p++) { const Limb *l = &g_limb[g[k].of[p]]; for (int i = 0; i < l->nv; i++) {
            float q[3]; l_point(q, l->A, l->v[i]); for (int b = 0; b < 3; b++) q[b] -= g[k].o[b];
            const float s = l_dot(q, d); l_off(q, d); const float w = sqrtf(l_dot(q, q));
            if (s > g[k].len) g[k].len = s; if (w > width) width = w; } }
        g[k].limb = g[k].len > 0.13f && g[k].len < 0.42f && width < 0.13f && width < g[k].len * 0.62f && g[k].big < 260;
        l_at(g[k].end, g[k].o, g[k].len, d);
    }
    for (int k = 0; k < ng; k++) if (g[k].limb) for (int j = 0; j < ng; j++) if (j != k && g[j].limb && g[j].person == g[k].person && l_far(g[k].o, g[j].end) < 0.11f && l_far(g[k].o, g[j].o) > 0.15f) {
        if (g[k].parent < 0 || l_far(g[k].o, g[j].end) < l_far(g[k].o, g[g[k].parent].end)) g[k].parent = j;
    }
    for (int k = 0; k < ng; k++) if (g[k].parent >= 0) g[g[k].parent].child = 1;

    int hands = 0, legs = 0, wheel = 0;
    static Limb kept[LIMB_PIECES]; const int kept_head = g_limb_head; Limb *const kept_wheel = g_limb_wheel_of;
    memcpy(kept, g_limb, sizeof kept);
    g_limb_head = 0; g_limb_wheel_of = NULL;
    for (int i = 0; i < g_nlimb; i++) g_limb[i].role = LIMB_NONE;
    for (int k = 0; k < ng; k++) {
        float uv[LIMB_DIRS][2];
        Limb *l = &g_limb[g[k].of[0]];
        for (int p = 1; p < g[k].n; p++) if (g_limb[g[k].of[p]].nt > l->nt) l = &g_limb[g[k].of[p]];
        l->person = g[k].person;
        if (g[k].limb && g[k].parent >= 0 && !g[k].child) {
            float inv[16], d[3], c[3] = { 0 };
            seat_unturn(l->A, inv);
            for (int i = 0; i < l->nv; i++) for (int b = 0; b < 3; b++) c[b] += l->v[i][b] / l->nv;
            memset(l->joint, 0, 12); memcpy(d, c, 12); l_unit(d);
            /* twice over: its line runs through its own middles, not from the joint */
            for (int turn = 0; turn < 3; turn++) {
                float hi = -1e9f; for (int i = 0; i < l->nv; i++) { const float s = l_dot(l->v[i], d); if (s > hi) hi = s; }
                l_at(l->end, l->joint, hi, d); l->len = hi;
                struct LimbCut x, y; float p[3];
                l_at(p, l->joint, hi - 0.045f, d); if (!limb_section(l, p, d, 0, 0, &x, NULL)) break;
                l_at(p, l->joint, hi * 0.45f, d); if (!limb_section(l, p, d, 0, 0, &y, NULL)) break;
                for (int b = 0; b < 3; b++) d[b] = x.c[b] - y.c[b];
                l_unit(d);
                hi = -1e9f; for (int i = 0; i < l->nv; i++) { float q[3] = { l->v[i][0] - x.c[0], l->v[i][1] - x.c[1], l->v[i][2] - x.c[2] }; const float s = l_dot(q, d); if (s > hi) hi = s; }
                l_at(l->end, x.c, hi, d);
            }
            memcpy(l->axis, d, 12);
            if (!limb_cut(l, l->end, d, 0, 0, &l->cut[0], uv)) continue;
            limb_colours_in(l, &l->cut[0], 0, 0, uv);
            /* which arm: the side its shoulder is on */
            float middle = 0; int n = 0;
            for (int j = 0; j < ng; j++) if (g[j].limb && g[j].person == g[k].person && g[j].child) { middle += g[j].o[0]; n++; }
            l->side = n == 2 ? (g[g[k].parent].o[0] > middle / 2 ? 1 : -1) : (g[g[k].parent].o[0] > (g[k].person ? 0.36f : -0.36f) ? 1 : -1);
            l->role = LIMB_HAND; hands++;
        } else if (g[k].person == 1 && !g[k].limb && !legs) {
            /* hips with thighs: reaches forward on both sides of its joint */
            if (g[k].o[1] > 0.75f || l->nv < 12) continue;
            float all = 1e9f, split = g[k].o[0], front[2] = { 1e9f, 1e9f };
            for (int i = 0; i < l->nv; i++) { float q[3]; l_point(q, l->A, l->v[i]); if (q[2] < all) all = q[2]; }
            if (g[k].o[2] - all < 0.22f || g[k].o[2] - all > 0.8f) continue;
            /* she may sit askew: between the knees is where there is most room */
            float xs[256], wide = 0; int nx = 0;
            g_limb_lean = 0; g_limb_lean_z = all + 0.06f;
            for (int turn = 0; turn < 2; turn++) {
                for (int i = 0; i < l->nv && nx < 256; i++) { float q[3]; l_point(q, l->A, l->v[i]); if (q[2] > all + 0.12f) continue; const float x = LIMB_SIDE(q); int j = nx++; while (j > 0 && xs[j - 1] > x) { xs[j] = xs[j - 1]; j--; } xs[j] = x; }
                for (int i = 1; i < nx; i++) if (xs[i] - xs[i - 1] > wide && fabsf((xs[i] + xs[i - 1]) / 2 - (xs[0] + xs[nx - 1]) / 2) < 0.15f * (xs[nx - 1] - xs[0])) { wide = xs[i] - xs[i - 1]; split = (xs[i] + xs[i - 1]) / 2; }
                if (wide < 0.004f && nx > 1) split = (xs[0] + xs[nx - 1]) / 2;
                if (turn) break;
                const float lean = (g[k].o[0] - split) / (g[k].o[2] - g_limb_lean_z);
                if (!(fabsf(lean) > 0.10f) || fabsf(lean) > 0.8f) break;
                g_limb_lean = lean; nx = 0; wide = 0;
            }
            for (int i = 0; i < l->nv; i++) { float q[3]; l_point(q, l->A, l->v[i]); const int s = LIMB_SIDE(q) > split; if (q[2] < front[s]) front[s] = q[2]; }
            float inv[16]; seat_unturn(l->A, inv);
            const char *why = NULL; int ok = 1, plain = 0;
            if (g[k].o[2] - front[0] < 0.20f || g[k].o[2] - front[1] < 0.20f) { ok = 0; why = "one side is short"; }
            for (int s = 0; s < 2 && ok; s++) {
                float ax[3] = { -g_limb_lean, 0, -1 }, a[3]; l_unit(ax); struct LimbCut x, y; float p[3]; int cut = 1;
                l_turn(a, inv, ax);
                for (int turn = 0; turn < 3 && cut; turn++) {
                    float q[3] = { split, g[k].o[1], front[s] };
                    if (!turn) { l_point(p, inv, q); l_at(p, p, -0.05f, a); } else { l_at(p, l->cut[s].c, -0.05f, a); }
                    cut = limb_section(l, p, a, s ? 1 : -1, split, &x, NULL); if (!cut) break;
                    l_at(p, x.c, -0.09f, a); cut = limb_section(l, p, a, s ? 1 : -1, split, &y, NULL); if (!cut) break;
                    for (int b = 0; b < 3; b++) a[b] = x.c[b] - y.c[b];
                    l_unit(a);
                    float hi = -1e9f;
                    for (int i = 0; i < l->nv; i++) { float w[3], e[3]; l_point(w, l->A, l->v[i]); if ((LIMB_SIDE(w) > split) != s) continue; for (int b = 0; b < 3; b++) e[b] = l->v[i][b] - x.c[b]; const float f = l_dot(e, a); if (f > hi) hi = f; }
                    l_at(l->cut[s].c, x.c, hi, a);
                }
                if (cut) {
                    float end[3]; memcpy(end, l->cut[s].c, 12);
                    cut = limb_cut(l, end, a, s ? 1 : -1, split, &l->cut[s], uv) && l->cut[s].mean > 0.03f && l->cut[s].mean < 0.11f;
                }
                if (!cut) { plain |= 1 << s; cut = limb_knee(l, s, split, front[s], inv, &l->cut[s], uv); }
                if (cut) limb_colours_in(l, &l->cut[s], s ? 1 : -1, split, uv);
                else { ok = 0; why = "no end to a thigh"; }
            }
            static int told_; if (told_ < 12) { told_++;
                fprintf(stderr, "[limbs] thighs %d: %s, %d points, joint %.2f %.2f %.2f, reaching %.2f and %.2f, parted at %.3f (%.3f), turned %.2f, by points %d, radius %.3f %.3f, sides %d %d\n", l->count, ok ? "found" : why, l->nv,
                        g[k].o[0], g[k].o[1], g[k].o[2], g[k].o[2] - front[0], g[k].o[2] - front[1], split, wide, g_limb_lean, plain, l->cut[0].mean, l->cut[1].mean, l->cut[0].ok, l->cut[1].ok); }
            if (ok) { l->role = LIMB_LEGS; legs = 1; }
        } else if (g[k].person == 0) {
            for (int p = 0; p < g[k].n && !wheel; p++) { Limb *w = &g_limb[g[k].of[p]]; if (w->count > 30) limb_wheel_shape(w); if (w->role == LIMB_WHEEL) { wheel = 1; g_limb_wheel_of = w; } }
        }
    }
    /* The driver's head: what the player's own eyes are inside of. */
    int head = -1;
    for (int k = 0; k < ng; k++) if (g[k].person == 0 && !(g[k].limb && (g[k].child || g[k].parent >= 0)) && g[k].n >= 2 && (head < 0 || g[k].o[1] > g[head].o[1])) head = k;
    if (head >= 0 && hands >= 2 && g[head].o[1] > 0.7f) {
        for (int p = 0; p < g[head].n; p++) if (g_limb[g[head].of[p]].role == LIMB_NONE) g_limb[g[head].of[p]].role = LIMB_HEAD;
        g_limb_head = 1;
    }
    /* whose arm it is, the picture tells for sure: the driver's are of his head's, wherever the car was thought to be */
    GLuint hers = 0; for (int i = 0; i < g_nlimb; i++) if (g_limb[i].role == LIMB_LEGS && g_limb[i].seen == last) hers = g_limb[i].tex;       /* unless the two share one */
    if (g_limb_head) for (int i = 0; i < g_nlimb; i++) if (g_limb[i].role == LIMB_HAND && g_limb[i].seen == last)
        for (int j = 0; j < g_nlimb; j++) if (g_limb[j].role == LIMB_HEAD && g_limb[j].tex == g_limb[i].tex && g_limb[j].tex != hers) { g_limb[i].person = 0; break; }
    for (int who = 0; who < 2; who++) {     /* and with both of somebody's met, the one further to the right is the right one */
        Limb *two[2]; int n = 0;
        for (int i = 0; i < g_nlimb; i++) if (g_limb[i].role == LIMB_HAND && g_limb[i].seen == last && g_limb[i].person == who) { if (n < 2) two[n] = &g_limb[i]; n++; }
        if (n == 2 && two[0]->side == two[1]->side) { const int second = two[1]->A[12] > two[0]->A[12]; two[second]->side = 1; two[!second]->side = -1; }
    }
    int old = 0, new_ = 0;                  /* an odd pose can hide who is who: what was known stays */
    for (int i = 0; i < g_nlimb; i++) if (g_limb[i].seen == last) { old += kept[i].role != LIMB_NONE; new_ += g_limb[i].role != LIMB_NONE; }
    if (new_ <= old && old) { memcpy(g_limb, kept, sizeof kept); g_limb_head = kept_head; g_limb_wheel_of = kept_wheel; return; }
    if (g_limb_floor_car != (int)rd32(GVA(0x8304048))) { g_limb_floor_car = (int)rd32(GVA(0x8304048)); g_limb_floor_state = 0; }
    static int told; if (told < 12) { told++;
        fprintf(stderr, "[limbs] frame %u: %d pieces, %d joints, %d hands, %s legs, %s wheel, %s head\n", g_frame, count, ng, hands, legs ? "her" : "no", wheel ? "a" : "no", g_limb_head ? "his" : "no");
        for (int i = 0; i < g_nlimb; i++) { const Limb *l = &g_limb[i]; if (!l->role) continue;
            const struct LimbCut *c = &l->cut[0];
            fprintf(stderr, "[limbs]  %d: %s, person %d side %d, %d points, texture %08x, end %.3f %.3f %.3f long %.3f, cut %d/%d radius %.3f colour %d %d %d, rim %.3f thick %.3f\n", l->count,
                    l->role == LIMB_HAND ? "forearm" : l->role == LIMB_LEGS ? "thighs" : l->role == LIMB_WHEEL ? "wheel" : "head", l->person, l->side, l->nv, fx_texture(l->tex)->hash,
                    l->end[0], l->end[1], l->end[2], l->len, c->ok, LIMB_DIRS, c->mean, c->rgb[0][0], c->rgb[0][1], c->rgb[0][2], l->rim, l->rim_thick); }
    }
}

/* ---- modelling ---- */
typedef struct { float p[3], n[3], u, v; } LimbVert;
static LimbVert g_lv[12000]; static GLushort g_li[60000];
static int g_nlv, g_nli;
#define SKIN_W 256
#define SKIN_H 256
enum { INK_SKIN, INK_NAIL, INK_CUFF, INK_WHITE, INK_SOLE, INK_ACCENT, INK_SOCK, INK_PALM, INK_CORK, INK_BAND, INK_STRIPE, INK_RIBBON, INKS };
enum { SKIN_FINGER = 100, SKIN_PALM, SKIN_THUMB };    /* painted ones, unrolled: round it and along it */

typedef struct { float c[3], u[3], w[3], a, b, square; } LimbRing;     /* middle; two half axes and their lengths; 2 is an ellipse */

/* A skin over rings. ink: a plain colour; strip: from ring 0's own colours to the plain one. */
static int limb_corner(int n) { return g_nlv + n < (int)(sizeof g_lv / sizeof *g_lv) - 4 && g_nli + 6 * n < (int)(sizeof g_li / sizeof *g_li) - 200; }
static void limb_loft(const LimbRing *r, int n, int seg, int row, int ink, const struct LimbCut *cut, const float *A, int strip, int lids)
{
    if (!limb_corner(n * (seg + 1) + 2)) return;
    const int first = g_nlv, wide = seg + 1;
    float along[24] = { 0 }; for (int i = 1; i < n && i < 24; i++) along[i] = along[i - 1] + l_far(r[i].c, r[i - 1].c);
    if (along[n - 1] > 0) for (int i = 0; i < n; i++) along[i] /= along[n - 1];
    for (int i = 0; i < n; i++) for (int k = 0; k <= seg; k++) {
        LimbVert *o = &g_lv[g_nlv++];
        const float g = 6.2831853f * (k % seg) / seg, cs = cosf(g), sn = sinf(g), e = 2 / (r[i].square > 0 ? r[i].square : 2);
        const float x = r[i].a * (cs < 0 ? -1 : 1) * powf(fabsf(cs), e), y = r[i].b * (sn < 0 ? -1 : 1) * powf(fabsf(sn), e);
        for (int j = 0; j < 3; j++) o->p[j] = r[i].c[j] + x * r[i].u[j] + y * r[i].w[j];
        int colour = -1;
        if (cut && i < 2) {                 /* the game's own outline */
            float U[3], W[3], d[3], c[3]; l_turn(U, A, cut->u); l_turn(W, A, cut->w);
            for (int j = 0; j < 3; j++) d[j] = cs * r[i].u[j] + sn * r[i].w[j];
            l_point(c, A, cut->c);
            float at = atan2f(l_dot(d, W), l_dot(d, U)) / 6.2831853f * LIMB_DIRS; if (at < 0) at += LIMB_DIRS;
            const int q = (int)at % LIMB_DIRS; const float f = at - (int)at, R = cut->r[q] * (1 - f) + cut->r[(q + 1) % LIMB_DIRS] * f + (i ? 0.0008f : 0.0004f);
            float t[3]; for (int j = 0; j < 3; j++) t[j] = c[j] + R * (cosf(at * 6.2831853f / LIMB_DIRS) * U[j] + sinf(at * 6.2831853f / LIMB_DIRS) * W[j]);
            const float k_ = i ? 0.5f : 1; for (int j = 0; j < 3; j++) o->p[j] = (1 - k_) * o->p[j] + k_ * t[j];
            colour = (int)(at + 0.5f) % LIMB_DIRS;
        }
        (void)colour;
        if (strip >= 0) {
            float U[3], W[3], d[3]; l_turn(U, A, cut->u); l_turn(W, A, cut->w);
            for (int j = 0; j < 3; j++) d[j] = cs * r[0].u[j] + sn * r[0].w[j];
            float at = atan2f(l_dot(d, W), l_dot(d, U)) / 6.2831853f; if (at < 0) at += 1;
            o->u = at; o->v = strip + 0.5f + 11.0f * i / (n - 1);
        } else if (ink >= SKIN_FINGER) { o->u = -2 - (ink - SKIN_FINGER) - 0.98f * k / seg - 0.01f; o->v = along[i]; }
        else { o->u = -1; o->v = (float)ink; }
        (void)row;
    }
    if (strip >= 0) {                       /* round the seam of the picture */
        for (int i = 0; i < n; i++) for (int k = 1; k <= seg; k++) {
            LimbVert *o = &g_lv[first + i * wide + k], *b = o - 1;
            if (o->u - b->u > 0.5f) o->u -= 1; else if (o->u - b->u < -0.5f) o->u += 1;
        }
    }
    const int tri = g_nli;
    for (int i = 0; i + 1 < n; i++) for (int k = 0; k < seg; k++) {
        const int a = first + i * wide + k, b = a + 1, c = a + wide, d = c + 1;
        const int q[6] = { a, b, c, b, d, c }; for (int j = 0; j < 6; j++) g_li[g_nli++] = (GLushort)q[j];
    }
    for (int e = 0; e < 2; e++) if (lids >> e & 1) {
        const int i = e ? n - 1 : 0, m = g_nlv++;
        g_lv[m] = g_lv[first + i * wide]; memcpy(g_lv[m].p, r[i].c, 12);
        for (int k = 0; k < seg; k++) { const int a = first + i * wide + k; g_li[g_nli++] = (GLushort)m; g_li[g_nli++] = (GLushort)(e ? a : a + 1); g_li[g_nli++] = (GLushort)(e ? a + 1 : a); }
    }
    for (int i = first; i < g_nlv; i++) memset(g_lv[i].n, 0, 12);
    float in[3] = { 0 }; (void)in;
    for (int t = tri; t < g_nli; t += 3) {
        const float *p0 = g_lv[g_li[t]].p, *p1 = g_lv[g_li[t + 1]].p, *p2 = g_lv[g_li[t + 2]].p;
        float a[3], b[3], c[3]; l_at(a, p1, -1, p0); l_at(b, p2, -1, p0); l_cross(c, a, b);
        for (int j = 0; j < 3; j++) l_at(g_lv[g_li[t + j]].n, g_lv[g_li[t + j]].n, 1, c);
    }
    for (int i = 0; i < n; i++) {           /* the two edges of the seam are one */
        LimbVert *a = &g_lv[first + i * wide], *b = a + seg; float s[3]; l_at(s, a->n, 1, b->n); memcpy(a->n, s, 12); memcpy(b->n, s, 12);
    }
    float side = 0;                         /* outwards, whichever way the rings run */
    for (int i = 0; i < n; i++) for (int k = 0; k < seg; k++) { const LimbVert *o = &g_lv[first + i * wide + k]; float d[3]; l_at(d, o->p, -1, r[i].c); side += l_dot(d, o->n); }
    for (int i = first; i < g_nlv; i++) { l_unit(g_lv[i].n); if (side < 0) for (int j = 0; j < 3; j++) g_lv[i].n[j] = -g_lv[i].n[j]; }
    if (side < 0) for (int t = tri; t < g_nli; t += 3) { const GLushort x = g_li[t + 1]; g_li[t + 1] = g_li[t + 2]; g_li[t + 2] = x; }
}

static void limb_ring(LimbRing *r, const float *c, const float *u, const float *w, float a, float b, float square)
{
    memcpy(r->c, c, 12); memcpy(r->u, u, 12); memcpy(r->w, w, 12); r->a = a; r->b = b; r->square = square;
}

/* cut: where the forearm stops. F: the way the hand points; K: out of its
 * back; both square. side: 1 a right hand. big: 1 a man's. grip: how closed. */
static void limb_hand(const struct LimbCut *cut, const float *A, const float *wrist, const float *F, const float *K, int side, float big, float grip, int nails, int cuff, int strip)
{
    float U[3], P[3], a[3], c[3], ax[3], q[3];
    l_cross(U, K, F); for (int i = 0; i < 3; i++) { U[i] *= side; P[i] = -K[i]; }       /* towards the thumb; out of the palm */
    l_unit(U);
    l_point(c, A, cut->c); l_turn(ax, A, cut->a); l_unit(ax);
    const float gap = l_far(wrist, c);
    LimbRing r[14]; int n = 0;
    float wa = 0.0285f * big, wb = 0.0205f * big;
    if (!cuff) { const float m = cut->mean; if (wa > m * 1.02f) wa = m * 1.02f; if (wb > m * 0.80f) wb = m * 0.80f; if (wa < 0.021f) wa = 0.021f; if (wb < 0.016f) wb = 0.016f; }
    else { const float m = cut->mean * 0.95f; if (wa > m) wa = m < 0.020f ? 0.020f : m; if (wb > m * 0.86f) wb = m * 0.86f < 0.016f ? 0.016f : m * 0.86f; }
    /* the wrist: a curve from the arm's end to the hand */
    const int steps = 4; const float pull = gap * 0.42f;
    float U0[3], K0[3]; memcpy(U0, U, 12); l_off(U0, ax); l_unit(U0); l_cross(K0, ax, U0); if (l_dot(K0, K) < 0) for (int i = 0; i < 3; i++) K0[i] = -K0[i];
    for (int i = 0; i < steps; i++) {
        const float t = (float)i / (steps - 1), s = 1 - t;
        float d[3], u[3], w[3];
        for (int j = 0; j < 3; j++) {
            const float p1 = c[j] + pull * ax[j], p2 = wrist[j] - pull * F[j];
            q[j] = s * s * s * c[j] + 3 * s * s * t * p1 + 3 * s * t * t * p2 + t * t * t * wrist[j];
            d[j] = s * s * (p1 - c[j]) + 2 * s * t * (p2 - p1) + t * t * (wrist[j] - p2);
            u[j] = s * U0[j] + t * U[j];
        }
        l_unit(d); l_off(u, d); l_unit(u); l_cross(w, d, u); if (l_dot(w, K) < 0) for (int j = 0; j < 3; j++) w[j] = -w[j];
        const float e = cuff ? 1 : t * t * (3 - 2 * t), m = cut->mean;
        if (cuff && !i) l_at(q, q, -0.02f, ax);
        limb_ring(&r[n++], q, u, w, m * (1 - e) + wa * e, m * (1 - e) + wb * e, 2.1f);
    }
    limb_loft(r, n, cuff ? 8 : 12, 0, INK_SKIN, cuff ? NULL : cut, A, cuff ? -1 : strip, 0);
    if (cuff) {                         /* the end of a sleeve, closed round the wrist */
        LimbRing s[4]; float p[3];
        l_at(p, c, -0.004f, ax); limb_ring(&s[0], p, U0, K0, cut->mean, cut->mean, 2);
        l_at(p, c, 0.004f, ax);  limb_ring(&s[1], p, U0, K0, cut->mean, cut->mean, 2);
        l_at(p, c, 0.005f, ax);  limb_ring(&s[2], p, U0, K0, wa * 1.12f, wb * 1.15f, 2);
        l_at(p, c, -0.015f, ax); limb_ring(&s[3], p, U0, K0, wa * 0.9f, wb * 0.9f, 2);
        limb_loft(s, 4, 12, 0, INK_CUFF, cut, A, -1, 0);
    }
    /* A hand by a hand's own measure, in few corners: a palm, four slender
     * fingers side by side, each its own length, and a thumb half as wide as
     * the wrist. What makes it one is painted on (limb_picture). */
    const float bow = grip * 0.006f, slim = nails > 1 ? 0.90f : 1;
    float hinge[3]; l_cross(hinge, P, F); l_unit(hinge); l_cross(a, F, hinge); if (l_dot(a, P) > 0) for (int i = 0; i < 3; i++) hinge[i] = -hinge[i];
    n = 0;
    static const float at_[] = { 0, 0.022f, 0.050f, 0.076f, 0.091f }, w_[] = { 0, 0.0305f, 0.0365f, 0.0392f, 0.0360f }, t_[] = { 0, 0.0185f, 0.0170f, 0.0130f, 0.0070f }, off_[] = { 0, 0.002f, 0.003f, 0.001f, 0 };
    for (int i = 0; i < 5; i++) {
        l_at(q, wrist, at_[i] * big, F); l_at(q, q, bow * sinf(at_[i] * 27), K); l_at(q, q, off_[i] * big, U); l_at(q, q, i == 1 || i == 2 ? 0.002f * big : 0, P);
        limb_ring(&r[n++], q, U, K, i ? w_[i] * big * slim : wa, i ? t_[i] * big * slim : wb, i ? 2.35f : 2.1f);
    }
    limb_loft(r, n, 10, 0, SKIN_PALM, NULL, NULL, -1, 2);
    for (int k = 0; k < 4; k++) {
        static const float x_[] = { 0.0292f, 0.0098f, -0.0096f, -0.0280f }, y_[] = { 0.0845f, 0.0885f, 0.0845f, 0.0760f }, long_[] = { 0.083f, 0.092f, 0.085f, 0.067f }, fat_[] = { 1, 1.02f, 0.97f, 0.86f };
        static const float part[] = { 0.46f, 0.30f, 0.15f, 0.09f }, fan[] = { 0.10f, 0.02f, -0.05f, -0.14f }, less[] = { 0.90f, 1, 1, 0.84f };
        const float g = grip * less[k], bend[] = { 0.07f + 0.92f * g, 0.10f + 1.18f * g, 0.08f + 0.78f * g, 0 };
        float at[3], dir[3], up[3], h[3]; n = 0;
        l_at(at, wrist, y_[k] * big, F); l_at(at, at, x_[k] * big * slim, U); l_at(at, at, bow * 0.7f + 0.0008f * big, K);
        for (int i = 0; i < 3; i++) dir[i] = F[i] + (1 - grip) * fan[k] * U[i];
        l_unit(dir); memcpy(h, hinge, 12); l_off(h, dir); l_unit(h); l_cross(up, dir, h); if (l_dot(up, K) < 0) for (int i = 0; i < 3; i++) up[i] = -up[i];
        const float f0 = 0.0097f * big * slim * fat_[k];
        l_at(q, at, -0.011f * big, dir); l_at(q, q, -0.0022f * big, up); limb_ring(&r[n++], q, h, up, f0 * 0.9f, f0 * 0.72f, 2.15f);      /* its root, inside the hand */
        for (int b = 0; b < 4; b++) {
            static const float w[] = { 1, 0.96f, 0.86f, 0.77f }, d[] = { 0.98f, 0.90f, 0.78f, 0.66f };
            const float cs = cosf(bend[b]), sn = sinf(bend[b]); float nd[3], nu[3], mu[3];
            for (int i = 0; i < 3; i++) { nd[i] = cs * dir[i] - sn * up[i]; nu[i] = cs * up[i] + sn * dir[i]; mu[i] = up[i] + nu[i]; }
            l_unit(mu); limb_ring(&r[n++], at, h, mu, f0 * w[b], f0 * d[b] / (0.5f + 0.5f * cosf(bend[b] / 2)), 2.15f);
            memcpy(dir, nd, 12); memcpy(up, nu, 12); l_at(at, at, part[b] * long_[k] * big, dir);
        }
        limb_ring(&r[n++], at, h, up, f0 * 0.44f, f0 * 0.34f, 2);
        limb_loft(r, n, 6, 0, SKIN_FINGER, NULL, NULL, -1, 2);
    }
    {   /* the thumb: from the heel of the hand, out to its side, its nail turned away from the palm */
        float T[3], back[3], side_[3], Q[3];
        for (int i = 0; i < 3; i++) { T[i] = (0.74f - 0.12f * grip) * F[i] + (0.64f - 0.34f * grip) * U[i] + (0.14f + 0.52f * grip) * P[i]; Q[i] = F[i] * (0.80f - 0.25f * grip) - U[i] * 0.45f * grip + P[i] * 0.10f; }
        l_unit(T); for (int i = 0; i < 3; i++) back[i] = 0.62f * K[i] + 0.78f * U[i];
        l_off(back, T); l_unit(back); l_cross(side_, back, T); l_unit(side_);
        static const float step_[] = { 0, 0.022f, 0.022f, 0.030f, 0.017f, 0.008f }, tw[] = { 0.0120f, 0.0135f, 0.0112f, 0.0098f, 0.0086f, 0.0046f }, tt[] = { 0.0110f, 0.0125f, 0.0102f, 0.0088f, 0.0068f, 0.0034f }, turn[] = { 0, 0.10f, 0.26f, 0.22f, 0.04f, 0 };
        l_at(q, wrist, 0.012f * big, F); l_at(q, q, 0.013f * big, U); l_at(q, q, 0.005f * big, P);
        n = 0;
        for (int i = 0; i < 6; i++) {
            l_at(q, q, step_[i] * big, T);
            limb_ring(&r[n++], q, side_, back, tw[i] * big * slim, tt[i] * big * slim, 2.15f);
            for (int k = 0; k < 3; k++) T[k] += Q[k] * turn[i] * (0.6f + 0.8f * grip);
            l_unit(T); l_off(back, T); l_unit(back); l_cross(side_, back, T); l_unit(side_);
        }
        limb_loft(r, n, 6, 0, SKIN_THUMB, NULL, NULL, -1, 3);
    }
    (void)c; (void)ax;
}

/* 0 trainers, 1 heels, 2 wedge sandals: the ankle over the ground, and ahead of the heel's back */
#define LEG_HIGH(k) ((k) == 1 ? 0.125f : (k) ? 0.134f : 0.105f)
#define LEG_AHEAD(k) ((k) == 1 ? 0.026f : (k) ? 0.030f : 0.036f)
/* A shoe standing at `heel` (the ground under it), pointing along D, U up from the sole. */
static void limb_shoe(const float *heel, const float *D, const float *up, const float *S, int kind)
{
    /* plain shapes, as OutRun 2006's own: a few rings of six or eight corners */
    LimbRing r[8]; float q[3]; int n = 0;
    if (kind == 0) {                    /* a trainer, and its sole */
        static const float x[] = { -0.012f, 0.030f, 0.085f, 0.165f, 0.230f }, w[] = { 0.024f, 0.034f, 0.035f, 0.043f, 0.018f }, h[] = { 0.070f, 0.092f, 0.084f, 0.052f, 0.030f };
        for (int i = 0; i < 5; i++) { l_at(q, heel, x[i], D); l_at(q, q, 0.016f + (h[i] - 0.016f) / 2, up); limb_ring(&r[n++], q, S, up, w[i], (h[i] - 0.012f) / 2, 2.6f); }
        limb_loft(r, n, 8, 0, INK_WHITE, NULL, NULL, -1, 3);
        n = 0; for (int i = 0; i < 5; i++) { l_at(q, heel, x[i] * 1.02f, D); l_at(q, q, 0.011f + (i == 4 ? 0.006f : 0), up); limb_ring(&r[n++], q, S, up, w[i] + 0.004f, 0.012f, 8); }
        limb_loft(r, n, 8, 0, INK_SOLE, NULL, NULL, -1, 3);
        return;
    }
    /* hers: a foot, and under it a wedge or a court shoe */
    static const float x[] = { 0.000f, 0.040f, 0.105f, 0.165f, 0.212f }, w[] = { 0.022f, 0.029f, 0.033f, 0.039f, 0.019f };
    static const float top[2][5] = { { 0.066f, 0.058f, 0.018f, 0.004f, 0.006f }, { 0.0745f, 0.066f, 0.038f, 0.022f, 0.021f } }, h[] = { 0.058f, 0.082f, 0.050f, 0.027f, 0.013f };
    const int k = kind == 2;
    for (int i = 0; i < 5; i++) { l_at(q, heel, x[i], D); l_at(q, q, top[k][i] + h[i] / 2, up); limb_ring(&r[n++], q, S, up, w[i], h[i] / 2, 2.4f); }
    limb_loft(r, n, 8, 0, INK_SKIN, NULL, NULL, -1, 3);
    if (k) {
        static const float lo[] = { 0.006f, 0, 0, 0, 0.006f };
        n = 0; for (int i = 0; i < 5; i++) { l_at(q, heel, x[i] + (i == 4 ? 0.006f : i ? 0 : -0.006f), D); l_at(q, q, (lo[i] + top[1][i] + 0.002f) / 2, up); limb_ring(&r[n++], q, S, up, w[i] + 0.005f, (top[1][i] + 0.002f - lo[i]) / 2, 8); }
        limb_loft(r, n, 8, 0, INK_CORK, NULL, NULL, -1, 3);
        n = 0; for (int i = 0; i < 2; i++) { const float f = i ? 0.9f : 0.15f, H = h[2] + f * (h[3] - h[2]), T = top[1][2] + f * (top[1][3] - top[1][2]); l_at(q, heel, x[2] + f * (x[3] - x[2]), D); l_at(q, q, T + H / 2, up); limb_ring(&r[n++], q, S, up, w[2] + f * (w[3] - w[2]) + 0.004f, H / 2 + 0.004f, 2.4f); }
        limb_loft(r, n, 8, 0, INK_BAND, NULL, NULL, -1, 0);
    } else {
        n = 0; for (int i = 0; i < 5; i++) { const float H = i == 0 ? 0.050f : i == 1 ? 0.038f : i == 4 ? 0.016f : 0.030f; l_at(q, heel, x[i], D); l_at(q, q, top[0][i] - 0.002f + H / 2, up); limb_ring(&r[n++], q, S, up, w[i] + 0.0025f, H / 2, 3); }
        limb_loft(r, n, 8, 0, INK_WHITE, NULL, NULL, -1, 3);
        n = 0; for (int i = 0; i < 2; i++) { l_at(q, heel, 0.010f + 0.006f * i, D); l_at(q, q, 0.068f * i, up); limb_ring(&r[n++], q, S, D, i ? 0.018f : 0.007f, i ? 0.018f : 0.007f, 3); }
        limb_loft(r, n, 5, 0, INK_WHITE, NULL, NULL, -1, 3);
    }
}

/* From the knee down: K0 where the thigh stops, going along ax. */
static void limb_leg(const struct LimbCut *cut, const float *A, const float *heel, const float *D, const float *up, int kind, int strip)
{
    float c[3], ax[3], S[3], q[3], knee[3], ankle[3], shin[3];
    l_point(c, A, cut->c); l_turn(ax, A, cut->a); l_unit(ax);
    l_cross(S, D, up); l_unit(S);
    const float m = cut->mean, high = LEG_HIGH(kind);
    l_at(knee, c, 0.035f, ax);
    l_at(ankle, heel, LEG_AHEAD(kind), D); l_at(ankle, ankle, high, up);
    l_at(shin, ankle, -1, knee); const float L = l_unit(shin);
    LimbRing r[20]; int n = 0;
    float s0[3]; memcpy(s0, S, 12); l_off(s0, ax); l_unit(s0);
    /* bent at the knee, then down a calf to the ankle: a curve's middles, and widths by place */
    enum { N = 8 };
    for (int i = 0; i < N; i++) {
        static const float t_[N] = { 0, 0.06f, 0.15f, 0.27f, 0.48f, 0.68f, 0.86f, 1 };
        static const float a_[N] = { 1, 1, 0.97f, 0.89f, 0.88f, 0.74f, 0.54f, 0.50f };
        static const float b_[N] = { 1, 1, 1.02f, 0.94f, 0.99f, 0.80f, 0.58f, 0.54f };
        const float t = t_[i], k = 0.24f; float d[3], u[3], w[3];
        if (t < k) {                    /* thigh to shin through the knee */
            const float s = t / k; float e[3]; l_at(e, knee, L * 0.17f, shin);
            for (int j = 0; j < 3; j++) { const float mid = knee[j] + 0.020f * ax[j]; q[j] = (1 - s) * (1 - s) * c[j] + 2 * s * (1 - s) * mid + s * s * e[j]; d[j] = (1 - s) * (mid - c[j]) + s * (e[j] - mid); }
        } else {
            const float s = 0.17f + 0.83f * (t - k) / (1 - k); l_at(q, knee, L * s, shin); memcpy(d, shin, 12);
            const float calf = 0.010f * sinf(3.14159f * (s - 0.1f) / 0.75f); float back[3]; memcpy(back, D, 12); l_off(back, shin); l_unit(back);
            if (s < 0.85f) l_at(q, q, -calf, back);
        }
        l_unit(d); memcpy(u, s0, 12); if (t >= k) memcpy(u, S, 12); l_off(u, d); l_unit(u); l_cross(w, u, d); l_unit(w);
        limb_ring(&r[n++], q, u, w, m * a_[i], m * b_[i], 2);
    }
    if (kind) {                         /* on into the foot */
        float w[3], u[3]; static const float x[] = { 0.012f, 0.026f, 0.040f }, y[] = { 0.004f, 0.006f, 0.004f }, k[] = { 0.95f, 0.84f, 0.60f };
        memcpy(u, S, 12); l_off(u, shin); l_unit(u); l_cross(w, u, shin); l_unit(w);
        for (int i = 0; i < 3; i++) { l_at(q, ankle, x[i], shin); l_at(q, q, y[i] * 0.5f, D); limb_ring(&r[n++], q, u, w, m * 0.50f * k[i], m * 0.56f * k[i], 2); }
    }
    limb_loft(r, n, 12, 0, INK_SKIN, cut, A, strip, 2);
    if (!kind) {                        /* a short sock */
        n = 0; for (int i = 0; i < 4; i++) { l_at(q, ankle, 0.022f - 0.020f * i, shin); float w[3], u[3]; memcpy(u, S, 12); l_off(u, shin); l_unit(u); l_cross(w, u, shin); limb_ring(&r[n++], q, u, w, m * 0.50f + 0.003f + (i == 3 ? -0.001f : 0.001f * i), m * 0.54f + 0.003f, 2); }
        limb_loft(r, n, 12, 0, INK_SOCK, NULL, NULL, -1, 0);
    }
    limb_shoe(heel, D, up, S, kind);
}

/* ---- the picture on them ---- */
static GLuint g_limb_skin[LIMB_PIECES]; static uint32_t g_limb_skin_for[LIMB_PIECES];
static GLuint limb_picture(const Limb *l)
{
    const int at = (int)(l - g_limb);
    uint32_t k = 2166136261u;
    for (int c = 0; c < 2; c++) for (int i = 0; i < LIMB_DIRS * 3; i++) k = (k ^ ((const unsigned char *)l->cut[c].rgb)[i]) * 16777619u;
    k = (k ^ (uint32_t)l->role) * 16777619u ^ (uint32_t)l->person;
    if (g_limb_skin[at] && g_limb_skin_for[at] == k) return g_limb_skin[at];
    static unsigned char px[SKIN_H][SKIN_W][4];
    memset(px, 255, sizeof px);
    float skin[2][3] = { { 0 } };
    const int cuff = l->role == LIMB_HAND && LIMB_SLEEVE(l);
    for (int c = 0; c < 2; c++) for (int b = 0; b < 3; b++) for (int i = 0; i < LIMB_DIRS; i++) skin[c][b] += l->cut[c].rgb[i][b] / (float)LIMB_DIRS;
    float base[3] = { skin[0][0], skin[0][1], skin[0][2] };
    if (l->role == LIMB_LEGS) for (int b = 0; b < 3; b++) base[b] = (skin[0][b] + skin[1][b]) / 2;
    if (cuff) {                         /* a sleeve says nothing of the skin: tanned, after hers */
        float o[3] = { 205, 150, 118 };
        const Limb *hers = NULL;
        for (int i = 0; i < g_nlimb; i++) if (g_limb[i].person == 1 && g_limb[i].seen + 2 > g_frame && (g_limb[i].role == LIMB_LEGS || (g_limb[i].role == LIMB_HAND && !LIMB_SLEEVE(&g_limb[i]) && !hers))) hers = &g_limb[i];
        if (hers) for (int b = 0; b < 3; b++) {
            o[b] = 0; for (int d = 0; d < LIMB_DIRS; d++) o[b] += hers->cut[0].rgb[d][b] / (float)LIMB_DIRS;
            if (l->person == 0) o[b] *= b == 0 ? 0.93f : b == 1 ? 0.86f : 0.80f;
        }
        memcpy(base, o, 12);
    }
    float ink[INKS][3];
    for (int b = 0; b < 3; b++) {
        static const float nail[] = { 236, 190, 182 };
        const float lit = base[0] > 1 ? base[0] / 215 : 1;         /* the game's own colours are deeper than paper white */
        ink[INK_SKIN][b] = base[b]; ink[INK_PALM][b] = base[b];
        ink[INK_NAIL][b] = cuff ? base[b] * 1.05f + 6 : (base[b] * 0.55f + nail[b] * lit * 0.5f);
        ink[INK_CUFF][b] = skin[0][b] * 0.8f;
        ink[INK_WHITE][b] = 226 - b * 1.0f; ink[INK_SOCK][b] = 214; ink[INK_SOLE][b] = 188 - b * 2;
        ink[INK_ACCENT][b] = b == 0 ? 44 : b == 1 ? 62 : 128;
        static const float cork[] = { 190, 124, 56 }, band[] = { 52, 78, 178 }, stripe[] = { 142, 176, 232 }, ribbon[] = { 56, 56, 132 };
        ink[INK_CORK][b] = cork[b]; ink[INK_BAND][b] = band[b]; ink[INK_STRIPE][b] = stripe[b]; ink[INK_RIBBON][b] = ribbon[b];
    }
    for (int y = 0; y < 128; y++) for (int x = 0; x < SKIN_W; x++) {
        const int c = y / 64; if (c && l->role != LIMB_LEGS) break;
        const float t = (y % 64) / 63.0f, g = t * 1.8f > 1 ? 1 : t * 1.8f, s = g * g * (3 - 2 * g), at = (float)x / SKIN_W * LIMB_DIRS;
        const int i = (int)at % LIMB_DIRS, j = (i + 1) % LIMB_DIRS; const float f = at - (int)at;
        for (int b = 0; b < 3; b++) { const float v = (l->cut[c].rgb[i][b] * (1 - f) + l->cut[c].rgb[j][b] * f) * (1 - s) + base[b] * s; px[y][x][b] = (unsigned char)(v > 255 ? 255 : v); }
    }
    for (int i = 0; i < INKS; i++) for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) for (int b = 0; b < 3; b++) { const float v = ink[i][b]; px[128 + i / 8 * 32 + y][i % 8 * 32 + x][b] = (unsigned char)(v > 255 ? 255 : v < 0 ? 0 : v); }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 255; x++) {
        const int m = x / 85; const float g = 6.2831853f * (x % 85 - 1) / 83.0f, side = cosf(g), up = sinf(g), v = y < 1 ? 0 : (y - 1) / 61.0f;
#define PAINT_AT(a, b, w) expf(-((a) - (b)) * ((a) - (b)) / (2 * (w) * (w)))
        float dark = 0, red = 0, nail_ = 0;
        if (m != 1) {                   /* a finger: dusk down its sides, creases at the joints, a nail */
            const float j1 = m ? 0.52f : 0.46f, j2 = m ? 0.78f : 0.76f;
            dark = 0.34f * side * side * side * side * (m ? 0.55f : 1) + (up < 0 ? 0.05f : 0);
            if (up > 0) dark += up * (0.08f * (PAINT_AT(v, j1 - 0.020f, 0.008f) + PAINT_AT(v, j1 + 0.020f, 0.008f)) + 0.06f * PAINT_AT(v, j2, 0.008f)) - 0.05f * up * PAINT_AT(v, j1, 0.05f);
            else dark += -up * 0.10f * (PAINT_AT(v, j1, 0.010f) + PAINT_AT(v, j2, 0.009f) + PAINT_AT(v, 0.06f, 0.010f));
            red = 0.5f * PAINT_AT(v, 1, 0.14f) + 0.35f * PAINT_AT(v, j1, 0.06f);
            const float across = side / 0.62f, top = (v - 0.88f) / 0.085f;
            if (up > 0) { const float d = across * across * across * across + top * top * top * top; nail_ = d < 0.75f ? 1 : d < 1.1f ? (1.1f - d) / 0.35f : 0; if (d > 1 && d < 1.9f) dark += 0.07f; }
        } else if (up > 0) {            /* the back: a hollow between each two knuckles, sinews up to them */
            const float across = side * 2.05f, between = cosf(3.14159265f * across); const float k = v * v;
            dark = 0.16f * k * (between > 0 ? between : 0) * (fabsf(side) < 0.8f) - 0.07f * PAINT_AT(v, 0.90f, 0.06f) * (between < 0 ? -between : 0) + 0.10f * fabsf(side * side * side);
            red = 0.45f * PAINT_AT(v, 0.92f, 0.06f) * (between < 0 ? -between : 0);
        } else {                        /* the palm: redder round its middle, and its lines */
            const float heart = 0.62f + 0.16f * side, head = 0.50f - 0.14f * side, life = 0.34f + 0.40f * (side - 0.15f) * (side - 0.15f);
            dark = 0.06f * PAINT_AT(v, heart, 0.016f) + 0.06f * PAINT_AT(v, head, 0.016f) + (side > 0 ? 0.08f * PAINT_AT(v, life, 0.014f) : 0) + 0.04f; red = 0.30f;
        }
        for (int b = 0; b < 3; b++) {
            float c = base[b] * (1 - dark) * (b ? 1 - 0.10f * red : 1 + 0.02f * red);
            c += nail_ * 0.75f * ((cuff && l->person == 0 ? base[b] * 1.10f + 5 : ink[INK_NAIL][b]) - c);
            px[192 + y][x][b] = (unsigned char)(c > 255 ? 255 : c < 0 ? 0 : c);
        }
#undef PAINT_AT
    }
#ifdef OR2_ES_TEST
    if (getenv("LIMBDUMP")) { char n[64]; snprintf(n, sizeof n, "/tmp/limb_skin_%d.raw", l->role * 10 + l->person); FILE *f = fopen(n, "wb"); fwrite(px, sizeof px, 1, f); fclose(f); }
#endif
    GLint unit = 0, bound = 0, fmt = 0, buf = 0, row = 0, align = 4, sp = 0, sr = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit); if (unit != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glBindTexture(GL_TEXTURE_2D, l->tex); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &fmt);
    const int srgb = fmt == GL_SRGB || fmt == GL_SRGB8 || fmt == GL_SRGB_ALPHA || fmt == GL_SRGB8_ALPHA8 || (fmt >= 0x8C48 && fmt <= 0x8C4F) || fmt == 0x8E8D;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buf); glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row); glGetIntegerv(GL_UNPACK_ALIGNMENT, &align); glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &sp); glGetIntegerv(GL_UNPACK_SKIP_ROWS, &sr);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0); glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    if (!g_limb_skin[at]) glGenTextures(1, &g_limb_skin[at]);
    glBindTexture(GL_TEXTURE_2D, g_limb_skin[at]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, SKIN_W, SKIN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)buf); glPixelStorei(GL_UNPACK_ROW_LENGTH, row); glPixelStorei(GL_UNPACK_ALIGNMENT, align); glPixelStorei(GL_UNPACK_SKIP_PIXELS, sp); glPixelStorei(GL_UNPACK_SKIP_ROWS, sr);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound); if (unit != GL_TEXTURE0) glActiveTexture((GLenum)unit);
    g_limb_skin_for[at] = k;
    return g_limb_skin[at];
}

/* ---- where the game would have the hands ----
 * A wrist's skin bends between forearm and hand, and its program is given
 * both, hand or no hand: c[8] places it, c[28] takes the hand's side there.
 * It is modelled with the arms held out sideways, palms down, thumbs ahead. */
typedef struct { GLuint vbo, ibo; const void *at; uint32_t offset; int count, side; float mid[3]; } LimbWristPiece;
static LimbWristPiece g_wrist_piece[96]; static int g_nwrist_piece;
static struct { float H[16], W[3]; int side; unsigned frame; } g_wrist[8]; static int g_nwrist;      /* as the camera has them */
static int limb_view(const float *P, const float *t, float *m)
{
    if (fabsf(P[0]) < 1e-6f || fabsf(P[5]) < 1e-6f || !(fabsf(t[11] + P[10] * t[15] - P[14]) < 0.02f)) return 0;
    memset(m, 0, 64); m[15] = 1;
    for (int c = 0; c < 4; c++) { m[c * 4] = t[c] / P[0]; m[c * 4 + 1] = t[4 + c] / P[5]; m[c * 4 + 2] = -t[12 + c]; }
    for (int c = 0; c < 3; c++) { const float n = l_dot(m + c * 4, m + c * 4); if (!(fabsf(n - 1) < 0.03f)) return 0; }
    return 1;
}
static void limb_key(GLuint *vbo, GLuint *ibo, const void **at)
{
    GLint v = 0, i = 0, on = 0; GLvoid *p = NULL;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &i);
    if (glGetVertexAttribiv) glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on);
    if (on) { glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &v); glGetVertexAttribPointerv(0, GL_VERTEX_ATTRIB_ARRAY_POINTER, &p); }
    else { glGetIntegerv(GL_VERTEX_ARRAY_BUFFER_BINDING, &v); glGetPointerv(GL_VERTEX_ARRAY_POINTER, &p); }
    *vbo = (GLuint)v; *ibo = (GLuint)i; *at = p;
}
static void limb_wrist(const float *P, GLenum mode, int count, GLenum type, uint32_t offset)
{
    LimbWristPiece k = { 0 }; int i = 0;
    if (count > 70) return;
    limb_key(&k.vbo, &k.ibo, &k.at); k.offset = offset; k.count = count;
    while (i < g_nwrist_piece && !(g_wrist_piece[i].count == count && g_wrist_piece[i].offset == offset && g_wrist_piece[i].vbo == k.vbo && g_wrist_piece[i].ibo == k.ibo && g_wrist_piece[i].at == k.at)) i++;
    if (i == g_nwrist_piece) {
        static int round;
        if (g_nwrist_piece < 96) g_nwrist_piece++; else i = round++ % 96;
        float (*v)[3], (*uv)[2]; int (*t)[3], nv, nt; uint32_t sum;
        if (limb_read(mode, count, type, offset, &v, &uv, &t, &nv, &nt, &sum)) {
            float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
            for (int a = 0; a < nt; a++) for (int c = 0; c < 3; c++) for (int b = 0; b < 3; b++) { const float x = v[t[a][c]][b]; if (x < lo[b]) lo[b] = x; if (x > hi[b]) hi[b] = x; }
            const int s = lo[0] > 0 ? 1 : -1; const float in = s > 0 ? lo[0] : -hi[0], out = s > 0 ? hi[0] : -lo[0];
            if (nt > 0 && in > 0.60f && out < 0.83f && out - in < 0.12f && lo[1] > 1.2f && hi[1] < 1.65f && lo[2] > -0.13f && hi[2] < 0.13f) { k.side = s; for (int b = 0; b < 3; b++) k.mid[b] = (lo[b] + hi[b]) / 2; k.mid[0] = s * out; }
            free(v); free(uv); free(t);
        }
        g_wrist_piece[i] = k;
    }
    if (!g_wrist_piece[i].side) return;
    float m[16], h[16] = { 0 }; const float *b = or2_nv_pose + (28 - 8) * 4;
    if (!limb_view(P, or2_nv_pose, m)) return;
    for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) h[c * 4 + j] = b[j * 4 + c];
    for (int c = 0; c < 3; c++) { const float n = l_dot(h + c * 4, h + c * 4); if (!(fabsf(n - 1) < 0.05f)) return; }
    if (fabsf(h[15] - 1) > 0.01f) return;
    int at = 0; while (at < g_nwrist && g_wrist[at].frame == g_frame) at++;
    if (at == 8) return;
    if (at == g_nwrist) g_nwrist++;
    mat_mul(g_wrist[at].H, m, h); l_point(g_wrist[at].W, g_wrist[at].H, g_wrist_piece[i].mid);
    g_wrist[at].side = g_wrist_piece[i].side; g_wrist[at].frame = g_frame;
}
static int limb_wrist_near(const float *cam, const float *p, float far_)     /* cam: the camera's space to p's; NULL: the same */
{
    int best = -1;
    for (int i = 0; i < g_nwrist; i++) if (g_wrist[i].frame == g_frame) {
        float w[3]; if (cam) l_point(w, cam, g_wrist[i].W); else memcpy(w, g_wrist[i].W, 12);
        const float d = l_far(w, p); if (d < far_) { far_ = d; best = i; }
    }
    return best;
}

/* Every piece with a program. */
static void limb_watch(const float *P, GLenum mode, int count, GLenum type, uint32_t offset)
{
    GLint bends = 0;
    if (!g_limbs_on || count < 3 || count > 70 || !glGetVertexAttribiv) return;
    const float *t = or2_nv_pose;       /* the scenery is no business of this */
    if (!(t[15] > -3 && t[15] < 14 && fabsf(t[3]) < 6 && fabsf(t[7]) < 6)) return;
    glGetVertexAttribiv(1, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &bends);
    if (bends) limb_wrist(P, mode, count, type, offset);
}

/* ---- posing ---- */
/* The rim's nearest place to p. 0: out of reach. */
static int limb_reach(const float *p, float far_, float *C, float *R, float *N)
{
    if (!g_limb_wheel_of || g_frame - g_limb_wheel_at > 1) return 0;
    const Limb *w = g_limb_wheel_of; float c[3], d[3];
    l_turn(N, g_limb_wheel, w->rim_n); l_unit(N);
    if (N[2] < 0) for (int i = 0; i < 3; i++) N[i] = -N[i];             /* towards the driver */
    float o[3]; for (int i = 0; i < 3; i++) o[i] = w->rim_n[i] * w->rim_off; l_point(c, g_limb_wheel, o);
    l_at(d, p, -1, c); l_off(d, N); if (l_unit(d) < 0.02f) return 0;
    memcpy(R, d, 12); l_at(C, c, w->rim, d);
    return l_far(C, p) < far_;
}

static void limb_pose_hand(const Limb *l)
{
    const struct LimbCut *cut = &l->cut[0];
    float c[3], ax[3], F[3], K[3], W[3], C[3], R[3], N[3], end[3];
    l_point(c, l->A, cut->c); l_turn(ax, l->A, cut->a); l_unit(ax); l_point(end, l->A, l->end);
    const int cuff = LIMB_SLEEVE(l); const float big = l->person ? 0.92f : 1.06f;
    const int side = l->side;
    /* the way the game holds it, or at ease: palm down on a lap, turned inwards as the arm comes up */
    const float reach = cuff ? 0.030f : 0.036f; float grip = 0.16f;
    const int own = limb_wrist_near(g_limb_cam, end, 0.09f); int led = 0;
    if (own >= 0) {
        float H[16]; mat_mul(H, g_limb_cam, g_wrist[own].H);
        const float x[3] = { (float)g_wrist[own].side, 0, 0 }, y[3] = { 0, 1, 0 };
        l_turn(F, H, x); l_turn(K, H, y); l_unit(F); l_off(K, F); l_unit(K);
        if (l_dot(F, ax) > -0.1f) {
            float way[3]; for (int i = 0; i < 3; i++) way[i] = ax[i] + F[i];
            l_unit(way); l_at(W, l_far(end, c) > 0.045f ? c : end, reach, way); led = 1; grip = 0.24f;
        }
    }
    if (!led) {
        float down[3] = { -0.55f * side, -0.85f, 0.05f };
        l_off(down, ax); if (l_unit(down) < 0.1f) { down[0] = (float)-side; down[1] = down[2] = 0; l_off(down, ax); l_unit(down); }
        for (int i = 0; i < 3; i++) { F[i] = ax[i] * 0.985f + down[i] * 0.14f; K[i] = -down[i]; }
        l_unit(F); l_off(K, F); l_unit(K);
        l_at(W, l_far(end, c) > 0.045f ? c : end, reach, ax);
    }
    int on = 0; float F2[3], K2[3], W2[3];
    if (!l->person && limb_reach(end, 0.17f, C, R, N)) {
        const float rr = g_limb_wheel_of->rim_thick, hold = rr + 0.0155f * big;
        /* the palm on the outside of the rim, the hand straight on from the arm
         * as far as that goes, fingers round the front of it */
        float P[3], T[3], lean; l_cross(T, N, R); lean = l_dot(ax, T); if (lean > 0.5f) lean = 0.5f; if (lean < -0.5f) lean = -0.5f;
        const float in = l_dot(ax, R) > 0.3f ? 0.3f : l_dot(ax, R) < -0.45f ? -0.45f : l_dot(ax, R);
        for (int i = 0; i < 3; i++) { F2[i] = -0.55f * N[i] + 0.45f * in * R[i] + 0.4f * lean * T[i] + 0.65f * ax[i];      /* much as the arm goes: no kink at the wrist */ P[i] = -R[i] - 0.55f * N[i]; }
        l_unit(F2); l_off(P, F2); l_unit(P);
        for (int i = 0; i < 3; i++) K2[i] = -P[i];
        l_at(W2, C, -hold, P); l_at(W2, W2, -0.084f * big, F2);
        on = l_far(W2, c) < 0.16f;
    }
    /* taking hold and letting go take a moment */
    if (!g_replaying && l->held != g_frame) {
        Limb *w = (Limb *)l;
        if (g_frame - l->held > 20) w->hold = (float)on; else w->hold += on ? 0.12f : -0.12f;
        if (w->hold > 1) w->hold = 1; if (w->hold < 0) w->hold = 0;
        w->held = g_frame;
    }
    if (l->hold > 0 && !on) {           /* the rim is out of reach: from where the hand was */
        for (int i = 0; i < 3; i++) W2[i] = W[i]; memcpy(F2, F, 12); memcpy(K2, K, 12);
    }
    const float h = l->hold * l->hold * (3 - 2 * l->hold);
    if (h > 0) {
        for (int i = 0; i < 3; i++) { F[i] += h * (F2[i] - F[i]); K[i] += h * (K2[i] - K[i]); W[i] += h * (W2[i] - W[i]); }
        if (l_unit(F) < 0.05f) memcpy(F, F2, 12);
        l_off(K, F); if (l_unit(K) < 0.05f) { memcpy(K, K2, 12); l_off(K, F); l_unit(K); }
        grip += h * (0.86f - grip);
    }
    limb_hand(cut, l->A, W, F, K, side, big, grip, l->person ? 2 : 1, cuff, 0);
}

static float limb_floor(int s, float z)
{
    const float at = (g_limb_knee[s][2] - z) / 0.05f; int i = at < 0 ? 0 : at > 15 ? 15 : (int)(at + 0.5f);
    const float f = g_limb_floor_state == 2 ? g_limb_floor[s][i] : -1;
    return f > 0.02f && f < g_limb_knee[s][1] - 0.18f ? f : 0.17f;
}

static void limb_pose_legs(const Limb *l)
{
    int kind = g_limb_shoes ? g_limb_shoes - 1 : fx_texture(l->tex)->hash == 0xfdf1903au || l->count == 146 ? 2 : 1;
    for (int s = 0; s < 2; s++) {
        const struct LimbCut *cut = &l->cut[s];
        float c[3], ax[3], knee[3], best[3] = { 0 }, off = 1e9f, D[3], up[3];
        l_point(c, l->A, cut->c); l_turn(ax, l->A, cut->a); l_unit(ax); l_at(knee, c, 0.035f, ax);
        if (g_limb_floor_state == 0) memcpy(g_limb_knee[s], knee, 12);
        const float high = LEG_HIGH(kind), shin = 0.385f;
        const float x = knee[0] + 0.010f * (s ? 1 : -1);
        /* the heel on the floor, a shin's length away; the foot no straighter
         * than an ankle goes - low in a car that is on the heel, toes up */
        const float ahead = LEG_AHEAD(kind), bent = kind ? 1.22f : 1.36f; float tip = 0;
        for (float f = -0.10f; f < 0.46f; f += 0.01f) {
            const float z = g_limb_knee[s][2] - f, y = limb_floor(s, z), toe = limb_floor(s, z - 0.20f);
            float least = toe > y ? asinf(toe - y > 0.14f ? 0.7f : (toe - y) / 0.2f) : 0, p = least, dy = 0, dz = 0;
            for (int turn = 0; turn < 4; turn++) {
                dy = knee[1] - (y + ahead * sinf(p) + high * cosf(p)); dz = knee[2] - (z - ahead * cosf(p) + high * sinf(p));
                p = bent - atan2f(dy, dz); if (p < least) p = least; if (p > 1.0f) p = 1.0f;
            }
            dy = knee[1] - (y + ahead * sinf(p) + high * cosf(p)); dz = knee[2] - (z - ahead * cosf(p) + high * sinf(p));
            const float e = fabsf(sqrtf(dy * dy + dz * dz) - shin) + (dz < 0 ? -dz : 0) * 0.3f;
            if (e < off - 0.0005f) { off = e; best[0] = x; best[1] = y; best[2] = z; tip = p; }
        }
        D[0] = 0.10f * (s ? 1 : -1); D[1] = tanf(tip); D[2] = -1; l_unit(D);
        up[0] = 0; up[1] = 1; up[2] = 0; l_off(up, D); l_unit(up);
        limb_leg(cut, l->A, best, D, up, kind, s * 64);
    }
    if (g_limb_floor_state == 0) g_limb_floor_state = 1;
}

/* The floor under her: what of the car lies below her knees, further and further forward. */
static void limb_floor_from(const float *A, GLenum mode, int count, GLenum type, uint32_t offset)
{
    float (*v)[3], (*uv)[2]; int (*t)[3], nv, nt; uint32_t sum;
    if (!limb_read(mode, count, type, offset, &v, &uv, &t, &nv, &nt, &sum)) return;
    for (int i = 0; i < nv; i++) l_point(v[i], A, v[i]);
    for (int i = 0; i < nt; i++) {
        const float *a = v[t[i][0]], *b = v[t[i][1]], *c = v[t[i][2]];
        const float det = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]); if (fabsf(det) < 1e-9f) continue;
        for (int s = 0; s < 2; s++) for (int k = 0; k < 16; k++) {
            const float x = g_limb_knee[s][0], z = g_limb_knee[s][2] - 0.05f * k;
            const float p = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / det, q = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / det;
            if (p < 0 || q < 0 || p + q > 1) continue;
            const float y = p * a[1] + q * b[1] + (1 - p - q) * c[1];
            if (y > 0.02f && y < g_limb_knee[s][1] - 0.20f && y > g_limb_floor[s][k]) g_limb_floor[s][k] = y;
        }
    }
    free(v); free(uv); free(t);
}

/* ---- with the game's draws ---- */
static int seat_pose_of(const float *P, float *m)       /* the draw's own space to the camera's, one that bends by its first joint */
{
    const float *t = or2_nv_pose;
    if (!(t[15] > -4 && t[15] < 16) || fabsf(P[0]) < 1e-6f || fabsf(P[5]) < 1e-6f) {
        /* a bending one's first matrix may be the whole world's */
        GLint bends = 0;
        if (!glGetVertexAttribiv || fabsf(P[0]) < 1e-6f || fabsf(P[5]) < 1e-6f) return 0;
        glGetVertexAttribiv(1, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &bends);
        if (!bends) return 0;
    }
    if (!(fabsf(t[11] + P[10] * t[15] - P[14]) < 0.02f + 2e-5f * fabsf(t[15]))) return 0;
    for (int i = 0; i < 3; i++) if (!(fabsf(t[8 + i] + P[10] * t[12 + i]) < 0.005f)) return 0;
    for (int c = 0; c < 4; c++) { m[c * 4] = t[c] / P[0]; m[c * 4 + 1] = t[4 + c] / P[5]; m[c * 4 + 2] = -t[12 + c]; m[c * 4 + 3] = c == 3; }
    for (int c = 0; c < 3; c++) { const float n = l_dot(m + c * 4, m + c * 4); if (!(fabsf(n - 1) < 0.03f)) return 0; }
    if (m[12] * m[12] + m[13] * m[13] + m[14] * m[14] > 256 && glGetVertexAttribiv) {
        const float *b = or2_nv_pose + (28 - 8) * 4; float h[16], r[16];
        for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) h[c * 4 + j] = b[j * 4 + c];
        if (fabsf(h[15] - 1) > 0.01f) return 0;
        for (int c = 0; c < 3; c++) { const float n = l_dot(h + c * 4, h + c * 4); if (!(fabsf(n - 1) < 0.05f)) return 0; }
        mat_mul(r, m, h); memcpy(m, r, sizeof r);
        /* by the middle of a person rather than her feet's */
        for (int k = 0; k < 3; k++) m[12 + k] += m[4 + k];
    }
    return 1;
}
static int limb_space(const float *P, float *A)          /* the draw's own space to the car's; 0: not a plain one */
{
    const float *t = or2_nv_pose;                       /* c[8]: the whole transform, by rows */
    if (fabsf(P[0]) < 1e-6f || fabsf(P[5]) < 1e-6f || g_limb_cam_at != g_frame) return 0;
    if (!(fabsf(t[11] + P[10] * t[15] - P[14]) < 0.02f)) return 0;
    for (int i = 0; i < 3; i++) if (!(fabsf(t[8 + i] + P[10] * t[12 + i]) < 0.005f)) return 0;
    float m[16] = { 0 };
    for (int c = 0; c < 4; c++) { m[c * 4] = t[c] / P[0]; m[c * 4 + 1] = t[4 + c] / P[5]; m[c * 4 + 2] = -t[12 + c]; }
    m[15] = 1;
    for (int c = 0; c < 3; c++) { const float n = l_dot(m + c * 4, m + c * 4); if (!(fabsf(n - 1) < 0.03f)) return 0; }
    if (g_seat_is_own) memcpy(A, g_seat_at, 64);       /* without the body's quiver, as it is drawn */
    else mat_mul(A, g_limb_cam, m);
    return 1;
}

/* The car's own glass, looked through from inside: it must not hide what the
 * game draws after it. Its depth is left out. */
static int g_glass; static float g_glass_had[4];
static void glass_before(const float *P)
{
    GLint from = 0, to = 0; GLboolean writes = 0; float A[16];
    if (!glIsEnabled(GL_BLEND)) return;
    glGetIntegerv(GL_BLEND_SRC, &from); glGetIntegerv(GL_BLEND_DST, &to);
    if (from != GL_ONE || to != GL_ONE_MINUS_SRC_ALPHA) return;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &writes);
    if (!limb_space(P, A) || fabsf(A[12]) > 0.02f || fabsf(A[13]) > 0.06f || fabsf(A[14]) > 0.06f) return;
    if (writes) glDepthMask(GL_FALSE);
    g_glass = writes ? 2 : 1;
    /* its tint and the sky it mirrors are for who looks at the car: from
     * behind it they are a haze over the road. A trace of both stays */
    glGetFloatv(GL_BLEND_COLOR, g_glass_had);
    glBlendColor(0.20f, 0.20f, 0.20f, 0.94f); glBlendFunc(GL_CONSTANT_COLOR, GL_CONSTANT_ALPHA);
    static int told; if (!told++) fprintf(stderr, "[seat] frame %u: glass drawn clear, without its depth\n", g_frame);
}
static void glass_after(void)
{
    if (!g_glass) return;
    if (g_glass == 2) glDepthMask(GL_TRUE);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBlendColor(g_glass_had[0], g_glass_had[1], g_glass_had[2], g_glass_had[3]);
    g_glass = 0;
}

/* Before a piece of the world is drawn: 1 leaves it out. */
static int limb_before(CPU *c, const float *P)
{
    float A[16];
    g_limb_next = -1;
    if (!g_limbs_on || !g_tex2d_bound || !limb_space(P, A)) return 0;
    const int count = AI32(1); const GLenum mode = A32(0), type = A32(2); const uint32_t offset = A32(3);
    if (g_limb_floor_state == 1 && !g_replaying && fabsf(A[12]) < 0.02f && fabsf(A[13]) < 0.06f && fabsf(A[14]) < 0.06f && A[0] > 0.98f && A[5] > 0.98f) {
        static unsigned since; static int n;
        if (n == 0 || g_frame - since > 200) { since = g_frame; n = 1; memset(g_limb_floor, 0, sizeof g_limb_floor); }
        if (g_frame == since) limb_floor_from(A, mode, count, type, offset);
        else {
            n = 0; g_limb_floor_state = 2;
            fprintf(stderr, "[limbs] knees %.2f %.2f %.2f and %.2f %.2f %.2f; floor ahead of them", g_limb_knee[0][0], g_limb_knee[0][1], g_limb_knee[0][2], g_limb_knee[1][0], g_limb_knee[1][1], g_limb_knee[1][2]);
            for (int i = 0; i < 16; i++) fprintf(stderr, " %.2f", g_limb_floor[1][i]);
            fprintf(stderr, "\n");
        }
    }
    if (!g_limbs_on || count > 3000 || A[12] < -1.02f || A[12] > 1.02f || A[13] < 0.25f || A[13] > 1.35f || A[14] < -0.9f || A[14] > 0.75f) return 0;
    GLint vbo = 0, ibo = 0; GLvoid *at = NULL; GLint on = 0;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo);
    if (glGetVertexAttribiv) glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on);
    if (on) { glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &vbo); glGetVertexAttribPointerv(0, GL_VERTEX_ATTRIB_ARRAY_POINTER, &at); }
    else { glGetIntegerv(GL_VERTEX_ARRAY_BUFFER_BINDING, &vbo); glGetPointerv(GL_VERTEX_ARRAY_POINTER, &at); }
    /* one that bends with several joints has no place of its own to go by */
    if (glGetVertexAttribiv) { GLint bends = 0; glGetVertexAttribiv(1, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &bends); if (bends) return 0; }
    int i = 0;
    while (i < g_nlimb && !(g_limb[i].count == count && g_limb[i].offset == offset && g_limb[i].vbo == (GLuint)vbo && g_limb[i].ibo == (GLuint)ibo &&
                            g_limb[i].at == at && (g_limb[i].tex == g_tex2d_bound || g_limb[i].role == LIMB_WHEEL) && g_limb[i].mode == mode)) i++;
    if (i == g_nlimb) {
        if (g_replaying) return 0;
        if (g_nlimb == LIMB_PIECES) {               /* the one longest gone makes room */
            i = 0; for (int k = 1; k < g_nlimb; k++) if ((g_limb[k].role == LIMB_NONE) > (g_limb[i].role == LIMB_NONE) || ((g_limb[k].role == LIMB_NONE) == (g_limb[i].role == LIMB_NONE) && g_frame - g_limb[k].seen > g_frame - g_limb[i].seen)) i = k;
            if (g_frame - g_limb[i].seen < 60) return 0;
            if (&g_limb[i] == g_limb_wheel_of) g_limb_wheel_of = NULL;
            free(g_limb[i].v); free(g_limb[i].uv); free(g_limb[i].t);
        } else g_nlimb++;
        Limb *l = &g_limb[i]; memset(l, 0, sizeof *l);
        l->count = count; l->offset = offset; l->vbo = (GLuint)vbo; l->ibo = (GLuint)ibo; l->at = at; l->tex = g_tex2d_bound; l->mode = mode; l->read = g_frame;
        if (!limb_read(mode, count, type, offset, &l->v, &l->uv, &l->t, &l->nv, &l->nt, &l->sum)) { l->nt = 0; l->bad = 1; }
    }
    Limb *l = &g_limb[i];
    l->seen = g_frame; memcpy(l->A, A, 64);
    if (l->role == LIMB_WHEEL && g_limb_wheel_of == l) { memcpy(g_limb_wheel, A, 64); if (g_limb_wheel_at != g_frame) g_limb_wheel_seen++; g_limb_wheel_at = g_frame; if (!g_seat_is_own) g_limb_wheel_loose++; }
    if (l->role && !g_replaying && g_frame - l->read > 150 + (unsigned)i * 7) {  /* another car's piece in the same place? */
        float (*v)[3], (*uv)[2]; int (*t)[3], nv, nt; uint32_t sum = 0;
        l->read = g_frame;
        if (limb_read(mode, count, type, offset, &v, &uv, &t, &nv, &nt, &sum)) { free(v); free(uv); free(t); }
        if (sum != l->sum) { fprintf(stderr, "[limbs] frame %u: other people in the car\n", g_frame); limb_forget(); return 0; }
    }
    if (l->role == LIMB_HEAD) return g_limb_head && g_seat_live == SEAT_INSIDE;
    if (l->role == LIMB_HAND || l->role == LIMB_LEGS) g_limb_next = i;
    return 0;
}

/* After it: the rest of the limb, by the same programs. */
/* The game's shadows are marked in the stencil and then laid over the picture
 * in one go. It knows nothing of her legs from the knee down, and the end of
 * each thigh throws a hard shadow on them. Before that sheet is drawn, they
 * are taken out of it. */
static struct { unsigned frame; int eye, nv, ni; GLint program; float (*v)[3]; GLushort *t; float at[4][4], eyes[4][4]; } g_shade;
static void limb_keep(const float *inv)
{
    static int room, irom;
    g_shade.frame = ~0u;
    if (g_nlv > room) { void *m = realloc(g_shade.v, (size_t)g_nlv * 12); if (!m) return; g_shade.v = (float (*)[3])m; room = g_nlv; }
    if (g_nli > irom) { void *m = realloc(g_shade.t, (size_t)g_nli * 2); if (!m) return; g_shade.t = (GLushort *)m; irom = g_nli; }
    for (int i = 0; i < g_nlv; i++) l_point(g_shade.v[i], inv, g_lv[i].p);
    memcpy(g_shade.t, g_li, (size_t)g_nli * 2); g_shade.nv = g_nlv; g_shade.ni = g_nli;
    glGetProgramivARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_BINDING_ARB, &g_shade.program);
    for (int i = 0; i < 4; i++) { glGetProgramEnvParameterfvARB(GL_VERTEX_PROGRAM_ARB, 8 + i, g_shade.at[i]); glGetProgramEnvParameterfvARB(GL_VERTEX_PROGRAM_ARB, EYE_REG + i, g_shade.eyes[i]); }
    g_shade.eye = g_replaying; g_shade.frame = g_frame;
}
static void limb_unshade(void)
{
    if (g_shade.frame != g_frame || g_shade.eye != g_replaying || !g_shade.program || !glIsEnabled(GL_STENCIL_TEST)) return;
    GLint func = 0, ref = 0, mask = 0, had = 0; int spare = -1;
    glGetIntegerv(GL_STENCIL_FUNC, &func); glGetIntegerv(GL_STENCIL_REF, &ref); glGetIntegerv(GL_STENCIL_VALUE_MASK, &mask);
    const int m = mask & 255, r = ref & m;
    for (int v = 0; v < 256 && spare < 0; v++) {        /* what the sheet passes over */
        const int s = v & m;
        const int pass = func == GL_NEVER ? 0 : func == GL_LESS ? r < s : func == GL_LEQUAL ? r <= s : func == GL_GREATER ? r > s : func == GL_GEQUAL ? r >= s : func == GL_EQUAL ? r == s : func == GL_NOTEQUAL ? r != s : 1;
        if (!pass) spare = v;
    }
    static int told; if (told < 2) { told++; fprintf(stderr, "[limbs] frame %u: shadows laid on by stencil %#x %d/%#x, her legs left out as %d\n", g_frame, (unsigned)func, ref, (unsigned)mask, spare); }
    if (spare < 0) return;
    float at[4][4], eyes[4][4]; const int vp = glIsEnabled(GL_VERTEX_PROGRAM_ARB), fa = glIsEnabled(GL_FRAGMENT_PROGRAM_ARB), fn = glProgramNamedParameter4fNV && glIsEnabled(GL_FRAGMENT_PROGRAM_NV);
    const int two = glActiveStencilFaceEXT && glIsEnabled(GL_STENCIL_TEST_TWO_SIDE_EXT);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT | GL_POLYGON_BIT | GL_CURRENT_BIT);
    glGetProgramivARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_BINDING_ARB, &had);
    for (int i = 0; i < 4; i++) { glGetProgramEnvParameterfvARB(GL_VERTEX_PROGRAM_ARB, 8 + i, at[i]); glGetProgramEnvParameterfvARB(GL_VERTEX_PROGRAM_ARB, EYE_REG + i, eyes[i]); }
    if (!vp) glEnable(GL_VERTEX_PROGRAM_ARB);
    if (fa) glDisable(GL_FRAGMENT_PROGRAM_ARB);
    if (fn) glDisable(GL_FRAGMENT_PROGRAM_NV);
    if (two) glDisable(GL_STENCIL_TEST_TWO_SIDE_EXT);
    if (had != g_shade.program) glBindProgramARB(GL_VERTEX_PROGRAM_ARB, (GLuint)g_shade.program);
    for (int i = 0; i < 4; i++) { glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, 8 + i, g_shade.at[i]); glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, EYE_REG + i, g_shade.eyes[i]); }
    glColorMask(0, 0, 0, 0); glDepthMask(0); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDisable(GL_ALPHA_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glStencilMask(255); glStencilFunc(GL_ALWAYS, spare, 255); glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glBegin(GL_TRIANGLES); for (int i = 0; i < g_shade.ni; i++) glVertex3fv(g_shade.v[g_shade.t[i]]); glEnd();
    for (int i = 0; i < 4; i++) { glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, 8 + i, at[i]); glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, EYE_REG + i, eyes[i]); }
    if (had != g_shade.program) glBindProgramARB(GL_VERTEX_PROGRAM_ARB, (GLuint)had);
    if (two) glEnable(GL_STENCIL_TEST_TWO_SIDE_EXT);
    if (fn) glEnable(GL_FRAGMENT_PROGRAM_NV);
    if (fa) glEnable(GL_FRAGMENT_PROGRAM_ARB);
    if (!vp) glDisable(GL_VERTEX_PROGRAM_ARB);
    glPopAttrib();
}

static void limb_after(void)
{
    if (g_limb_next < 0) return;
    if (!g_limb_show) { g_limb_next = -1; return; }
    Limb *l = &g_limb[g_limb_next]; g_limb_next = -1;
    g_nlv = g_nli = 0;
    if (l->role == LIMB_HAND) limb_pose_hand(l); else limb_pose_legs(l);
    if (!g_nli) return;
#ifdef OR2_ES_TEST
    if (getenv("LIMBDUMP") && g_frame == 100) { char n[64]; snprintf(n, sizeof n, "/tmp/limb_%d_%d.bin", l->role * 10 + l->person, l->side); FILE *f = fopen(n, "wb"); fwrite(&g_nlv, 4, 1, f); fwrite(&g_nli, 4, 1, f); fwrite(g_lv, sizeof *g_lv, g_nlv, f); fwrite(g_li, 2, g_nli, f); fclose(f);
        if (g_limb_wheel_of) { const Limb *w = g_limb_wheel_of; f = fopen("/tmp/limb_wheel.bin", "wb"); int nv = w->nv, ni = w->nt * 3; fwrite(&nv, 4, 1, f); fwrite(&ni, 4, 1, f); for (int i = 0; i < nv; i++) { float o[8] = { 0 }; l_point(o, w->A, w->v[i]); o[3] = 0.3f; o[4] = 0.8f; o[6] = -1; o[7] = 5; fwrite(o, 32, 1, f); } for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { unsigned short q = (unsigned short)w->t[i][k]; fwrite(&q, 2, 1, f); } fclose(f); } }
#endif
    LimbArr a[16]; const int numbered = limb_arrays(a);
    if (!a[0].on || a[0].size < 3 || !a[8].on || a[8].size < 2) {
        static int told; if (!told++) fprintf(stderr, "[limbs] no place or picture among what the piece is drawn from\n");
        return;
    }
    float inv[16]; seat_unturn(l->A, inv);
    static char *mem; static size_t room;
    size_t need = 0; int elem[16];
    for (int i = 0; i < 16; i++) if (a[i].on) { elem[i] = (a[i].size * limb_bytes((GLenum)a[i].type) + 3) & ~3; need += (size_t)elem[i] * g_nlv; }
    if (need > room) { char *m = (char *)realloc(mem, need * 2); if (!m) return; mem = m; room = need * 2; }
    const GLuint skin = limb_picture(l);
    GLint vbo = 0, ibo = 0, unit = 0, tex = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &vbo); glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ibo); glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    char *at = mem; int first = 0; { float d = 1e9f; for (int i = 0; i < l->nv; i++) { const float f = l_far(l->v[i], l->cut[0].c); if (f < d) { d = f; first = i; } } }
    if (vbo) glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (ibo) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int i = 0; i < 16; i++) if (a[i].on) {
        char one[32] = { 0 };               /* whatever else it carries, as the skin next to it does */
        const int bytes = a[i].size * limb_bytes((GLenum)a[i].type);
        if (i != 0 && i != 8 && !(i == 2 && a[2].size >= 3) && bytes <= 32) limb_fetch(&a[i], (size_t)first * (a[i].stride ? a[i].stride : bytes), (size_t)bytes, one);
        for (int k = 0; k < g_nlv; k++) {
            char *p = at + (size_t)k * elem[i]; const LimbVert *o = &g_lv[k];
            memcpy(p, one, (size_t)bytes);
            if (i == 0) { float q[3]; l_point(q, inv, o->p); for (int j = 0; j < 3; j++) limb_put(&a[i], p, j, q[j]); if (a[i].size > 3) limb_put(&a[i], p, 3, 1); }
            else if (i == 2 && a[i].size >= 3) { float q[3]; l_turn(q, inv, o->n); l_unit(q); for (int j = 0; j < 3; j++) limb_put(&a[i], p, j, q[j]); if (a[i].size > 3) limb_put(&a[i], p, 3, 0); }
            else if (i == 8) {
                if (o->u < -1.5f) {     /* a painted skin: three side by side under the plain colours */
                    const float f = -o->u - 2; const int m = (int)f;
                    limb_put(&a[i], p, 0, (m * 85 + 1 + (f - m) * 83) / SKIN_W); limb_put(&a[i], p, 1, (193 + o->v * 61) / SKIN_H);
                    for (int j = 2; j < a[i].size; j++) limb_put(&a[i], p, j, j == 3);
                    continue;
                }
                const float u = o->u < -0.9f && o->v < INKS && o->v == (int)o->v ? ((int)o->v % 8 * 32 + 16.0f) / SKIN_W : o->u;
                const float v = o->u < -0.9f && o->v < INKS && o->v == (int)o->v ? (144.0f + (int)o->v / 8 * 32) / SKIN_H : ((int)(o->v / 64) * 64 + 0.5f + fmodf(o->v, 64) / 11.5f * 63) / SKIN_H;
                limb_put(&a[i], p, 0, u); limb_put(&a[i], p, 1, v); for (int j = 2; j < a[i].size; j++) limb_put(&a[i], p, j, j == 3);
            }
        }
        limb_point(numbered, i, &a[i], elem[i], at);
        at += (size_t)elem[i] * g_nlv;
    }
    if (unit != GL_TEXTURE0) glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex); glBindTexture(GL_TEXTURE_2D, skin);
    const int cull = glIsEnabled(GL_CULL_FACE); if (cull) glDisable(GL_CULL_FACE);
    glDrawElements(GL_TRIANGLES, g_nli, GL_UNSIGNED_SHORT, g_li);
    if (l->role == LIMB_LEGS) limb_keep(inv);
    if (cull) glEnable(GL_CULL_FACE);
    glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    if (unit != GL_TEXTURE0) glActiveTexture((GLenum)unit);
    for (int i = 0; i < 16; i++) if (a[i].on) { glBindBuffer(GL_ARRAY_BUFFER, (GLuint)a[i].buf); limb_point(numbered, i, &a[i], a[i].stride, a[i].at); }
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)vbo);
    if (ibo) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)ibo);
    static int told;
    if (told < 5 && !g_replaying) {
        told++; fprintf(stderr, "[limbs] frame %u: drew %d points, %d triangles; carries", g_frame, g_nlv, g_nli / 3);
        for (int i = 0; i < 16; i++) if (a[i].on) fprintf(stderr, " %d:%dx%x/%d", i, a[i].size, (unsigned)a[i].type, a[i].stride);
        fprintf(stderr, ", GL %x\n", glGetError());
    }
}

static int limb_head_off(void) { return g_limbs_on && g_limb_head; }

/* A new picture: where the car is in it, and who was in the last one. */
static void limb_turn(void)
{
    if (!g_vr_world || g_seat_raw_frame != g_frame) return;
    if (g_nlimb && g_frame - g_limb_cam_at > 30) limb_forget();      /* back from a menu: anyone may be in the car */
    seat_unturn(g_seat_pose, g_limb_cam); g_limb_cam_at = g_frame;
    limb_sort();
    if (g_frame % 600 == 0) { fprintf(stderr, "[limbs] frame %u: the steering wheel was drawn in %u of 600, apart from the cabin in %u\n", g_frame, g_limb_wheel_seen, g_limb_wheel_loose); g_limb_wheel_seen = g_limb_wheel_loose = 0; }
}
