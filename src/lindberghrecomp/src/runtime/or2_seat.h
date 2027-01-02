/* Views fixed to the car, for the headset: the driver's seat, the dashboard
 * and the front bumper. Included by stereo.c.
 *
 * The rear view hangs on the game's chase camera, which rises, lags and
 * swings. The seat hangs on the car: its place and angles are where the ghost
 * car's (or2_ghost.h) are read from, x to the right, y up, z to the rear, the
 * ground at 0. The chase camera goes on deciding what the game draws.
 *
 * The game's view button (or End) goes to the next one: behind the car, inside,
 * dashboard, front. The game itself stays behind the car, the only view in
 * which it draws all of it; a click of the right stick is its own view button,
 * should it ever be elsewhere. The numpad moves the view (4 6, 8 2, 9 3), and Pit stop does so with the race
 * held still (or2_seat_menu.h); each car keeps its own places, in
 * Local\vr-seat.txt. */
#define SEAT_CARS 16
enum { SEAT_REAR, SEAT_INSIDE, SEAT_DASH, SEAT_FRONT, SEAT_VIEWS };
static int   g_seat_on, g_seat_live;        /* the view asked for; and the one in this picture, 0 behind the car */
static float g_seats[SEAT_VIEWS][SEAT_CARS][3], g_seat_near = 0.2f;
static float g_seat_pose[16];               /* the car in camera space, for a marked picture's log */
static const float seat_usual[SEAT_VIEWS][3] = { { 0 }, { -0.36f, 1.05f, 0.20f }, { 0, 1.02f, -0.55f }, { 0, 0.60f, -2.25f } };
static const char *const seat_name[] = { "behind the car", "inside", "dashboard", "front of the car" };
static const char seat_file[] = "../../../vr-seat.txt", seat_parts[] = "../../../car-parts.bin";

static void seat_load(void)
{
    for (int k = 0; k < SEAT_VIEWS; k++) for (int i = 0; i < SEAT_CARS; i++) memcpy(g_seats[k][i], seat_usual[k], sizeof seat_usual[k]);
    FILE *f = fopen(seat_file, "r");
    if (!f) return;
    char line[128]; int car, k; float v[3];
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "car %d %f %f %f", &car, &v[0], &v[1], &v[2]) == 4 && car >= 0 && car < SEAT_CARS &&
            fabsf(v[0]) < 2 && fabsf(v[1]) < 3 && fabsf(v[2]) < 4) memcpy(g_seats[SEAT_INSIDE][car], v, sizeof v);
        else if (sscanf(line, "place %d %d %f %f %f", &k, &car, &v[0], &v[1], &v[2]) == 5 && k >= 0 && k < SEAT_VIEWS && car >= 0 && car < SEAT_CARS &&
            fabsf(v[0]) < 3 && fabsf(v[1]) < 3 && fabsf(v[2]) < 7) memcpy(g_seats[k][car], v, sizeof v);
        else if (sscanf(line, "cockpit %d", &car) == 1) g_seat_on = car != 0;      /* as the first version wrote it */
        else if (sscanf(line, "view %d", &k) == 1 && k >= 0 && k < SEAT_VIEWS) g_seat_on = k;
        else if (sscanf(line, "near %f", &v[0]) == 1 && v[0] >= 0.05f && v[0] <= 0.5f) g_seat_near = v[0];
    }
    fclose(f);
}

static void seat_save(void)
{
    FILE *f = fopen(seat_file, "w");
    if (!f) return;
    fprintf(f, "view %d\nnear %.2f\n", g_seat_on, g_seat_near);
    for (int k = 0; k < SEAT_VIEWS; k++) for (int i = 0; i < SEAT_CARS; i++) {
        const float *s = g_seats[k][i];
        if (memcmp(s, seat_usual[k], sizeof seat_usual[k])) fprintf(f, "place %d %d %.3f %.3f %.3f\n", k, i, s[0], s[1], s[2]);
    }
    fclose(f);
}

static float *seat_now(void)
{
    uint32_t car = rd32(GVA(0x8304048));
    return g_seats[g_seat_on][car < SEAT_CARS ? car : 0];
}

/* The car's axes and place in the world: T Ry Rx Rz. */
static void seat_car(const float pos[3], const int16_t turn[3], float *m)
{
    const float k = 6.283185307f / 65536;
    const float sx = sinf(turn[0] * k), cx = cosf(turn[0] * k), sy = sinf(turn[1] * k), cy = cosf(turn[1] * k), sz = sinf(turn[2] * k), cz = cosf(turn[2] * k);
    m[0] = cy * cz + sy * sx * sz;  m[1] = cx * sz;  m[2] = -sy * cz + cy * sx * sz;  m[3] = 0;
    m[4] = -cy * sz + sy * sx * cz; m[5] = cx * cz;  m[6] = sy * sz + cy * sx * cz;   m[7] = 0;
    m[8] = sy * cx;                 m[9] = -sx;      m[10] = cy * cx;                 m[11] = 0;
    m[12] = pos[0]; m[13] = pos[1]; m[14] = pos[2]; m[15] = 1;
}

static int g_seat_again;                /* a picture drawn once more: the car stays where it was drawn, not where it has got to */
/* Where the car is. Its place in memory (raw) is the picture's own and runs
 * smoothly along the road. The game draws the car about it: the shell shakes
 * by millimetres with the engine, leans by centimetres in a bend, and in a big
 * crash tumbles right over, while raw goes on level. All that is the car's -
 * doors, dashboard, people - is fixed to the shell exactly, whatever that does
 * (measured: to 0.06 mm). So everything of the car is drawn in the axes of its
 * shell (g_seat_body, in raw's), as the game has it, nothing smoothed. The
 * people are drawn before the shell is: all of the car is shown where it was in
 * the shell one picture ago, every piece alike, so it stays one thing.
 * The world goes by raw and the shell's slow lean (g_seat_slow). */
static float g_seat_slow[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static float g_seat_body[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static float g_seat_raw[16], g_seat_back[16];       /* this picture's place, in camera space; and its inverse */
static float g_seat_sat[16];            /* camera space to the seat's, for the world */
static float g_seat_own[16];            /* camera space to the seat's, for the piece being drawn */
static float g_seat_at[16];             /* where that piece is, in the car's axes */
static unsigned g_seat_raw_frame = ~0u;
static const float *seat_here;          /* the seat, in the car */
static int g_seat_tumble;               /* pictures left outside: the car has gone over */
static struct { unsigned pictures, parts, lost, other; float quiver, off, left; } g_seat_sum;     /* for the log */

static void seat_unturn(const float *a, float *out)     /* the inverse of a rigid one */
{
    float r[16] = { 0 };
    for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) r[c * 4 + k] = a[k * 4 + c];
    for (int k = 0; k < 3; k++) r[12 + k] = -(a[k * 4] * a[12] + a[k * 4 + 1] * a[13] + a[k * 4 + 2] * a[14]);
    r[15] = 1;
    memcpy(out, r, sizeof r);
}
static void seat_square(float *m)       /* rigid again after a blend */
{
    float *x = m, *y = m + 4, *z = m + 8, n;
    n = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]); for (int k = 0; k < 3; k++) z[k] /= n;
    n = y[0] * z[0] + y[1] * z[1] + y[2] * z[2]; for (int k = 0; k < 3; k++) y[k] -= n * z[k];
    n = sqrtf(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]); for (int k = 0; k < 3; k++) y[k] /= n;
    x[0] = y[1] * z[2] - y[2] * z[1]; x[1] = y[2] * z[0] - y[0] * z[2]; x[2] = y[0] * z[1] - y[1] * z[0];
}
static const float seat_same[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static int seat_small(const float *f, float far_, float turn)   /* a lean, not something else's place */
{
    return fabsf(f[12]) < far_ && fabsf(f[13]) < far_ && fabsf(f[14]) < far_ && f[0] > 1 - turn && f[5] > 1 - turn && f[10] > 1 - turn;
}
static void seat_sit(const float *body, float *out)     /* camera space to the seat of a car that is there */
{
    float s[16]; memcpy(s, body, sizeof s);
    for (int r = 0; r < 3; r++) s[12 + r] += s[r] * seat_here[0] + s[4 + r] * seat_here[1] + s[8 + r] * seat_here[2];
    seat_unturn(s, out);
}

/* ---- the car's own pieces ----
 * Something drawn is the car's when it keeps its place in it from picture to
 * picture; what lies along the road goes by. Both eyes use what the first
 * one found. */
typedef struct {
    uint32_t key; float at[3]; unsigned frame; int kept, own;
    int count, blend; uint32_t offset, tex;     /* what it is, for the record */
    int trust;                  /* pictures it has kept still in the shell */
    float R[16];                /* where it is in this picture, in raw's axes */
    float was[16];              /* where it was in the last one, in the shell's */
    float X[16], T[16];         /* as drawn: its place in the car; camera space to the seat's */
} SeatPiece;
#define SEAT_ROWS 128
#define SEAT_ROW 24     /* many are as long as each other, from the start of a buffer of their own */
static SeatPiece g_seat_piece[SEAT_ROWS][SEAT_ROW];
static float g_seat_ahead[16];           /* in a tumble: where the body should be next */
static int g_seat_is_own;               /* the piece being drawn */
#define SEAT_SEEN 400
static SeatPiece *g_seat_seen[SEAT_SEEN]; static int g_seat_nseen;
static int seat_pose_of(const float *P, float *m);      /* or2_limbs.h: the draw's own space to the camera's */
static float seat_bend(const float *a, const float *b)  /* the largest difference of two turns */
{
    float most = 0;
    for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) { const float d = fabsf(a[c * 4 + k] - b[c * 4 + k]); if (d > most) most = d; }
    return most;
}
static float seat_gap(const float *a, const float *b) { const float x = a[12] - b[12], y = a[13] - b[13], z = a[14] - b[14]; return sqrtf(x * x + y * y + z * z); }
static float seat_apart(const float *a, const float *b) { const float g = seat_gap(a, b), t = seat_bend(a, b); return g > t ? g : t; }

static void seat_place(SeatPiece *p)
{
    float inv[16];
    memcpy(p->X, p->was, sizeof p->X);
    seat_unturn(p->R, inv); mat_mul(p->T, inv, g_seat_back); mat_mul(p->T, p->X, p->T);
    for (int i = 0; i < 3; i++) p->T[12 + i] -= seat_here[i];
}

/* The shell: of the pieces that share one place, those with the most to draw.
 * One of them, the largest, is followed from then on. Its axes are the car's,
 * wherever that stands: at a start it is a metre and a half turn off raw. */
static uint32_t g_seat_shell;           /* its key */
static float g_seat_now[16]; static unsigned g_seat_now_at = ~0u;       /* this picture's shell, as soon as one of its parts tells: raw's axes to its own */
static const SeatPiece *seat_find_shell(int anew)
{
    const SeatPiece *best = NULL; long most = 0;
    if (!anew && g_seat_shell) for (int i = 0; i < g_seat_nseen; i++) {
        const SeatPiece *p = g_seat_seen[i];
        if (p->key == g_seat_shell && p->kept && (!best || p->kept > best->kept)) best = p;
    }
    if (best) return best;
    for (int i = 0; i < g_seat_nseen; i++) {
        const SeatPiece *p = g_seat_seen[i]; long sum = 0; const SeatPiece *big = p;
        if (p->blend || (!anew && seat_apart(p->R, g_seat_body) > 0.1f)) continue;
        for (int j = 0; j < g_seat_nseen; j++) { const SeatPiece *q = g_seat_seen[j]; if (seat_apart(p->R, q->R) < 0.0002f) { sum += q->count; if (q->count > big->count) big = q; } }
        if (seat_small(p->R, 0.15f, 0.03f)) sum *= 10;      /* the shell's middle is the car's; a head is up where heads are */
        if (fabsf(p->R[13]) > 0.4f) sum /= 4;
        if (sum > most) { most = sum; best = big; }
    }
    if (most < 1500) return NULL;       /* not all of the car is drawn */
    g_seat_shell = best->key;
    return best;
}

/* Ten seconds of every part's place, once a run, from inside at speed: what to
 * try this against. Numbers only. */
static float g_seat_truth[6];
static void seat_head(float *out);       /* stereo.c: place, turn and time of an eye */
static void seat_record(void)
{
#if !defined(SEAT_NO_RECORD)
    static FILE *f; static int done, left;
    const int kmh = (int)rd32(GVA(0x8279da0) + 0x3ac);
    if (done || g_seat_live != SEAT_INSIDE) return;
    if (!f) {
        if (kmh < 120 || g_frame < 600) return;
        f = fopen(seat_parts, "wb"); if (!f) { done = 1; return; }
        left = 600; fwrite("SEAT3", 1, 6, f); fprintf(stderr, "[seat] frame %u: writing down the car's parts\n", g_frame);
    }
    const int head[4] = { (int)g_frame, g_seat_nseen, kmh, 0 }; fwrite(head, sizeof head, 1, f);
    fwrite(g_seat_body, 64, 1, f);
    float more[16] = { 0 }; memcpy(more, g_seat_truth, sizeof g_seat_truth); seat_head(more + 6); fwrite(more, sizeof more, 1, f);     /* the car on the road, and the head as it was drawn for */
    for (int i = 0; i < g_seat_nseen; i++) {
        const SeatPiece *p = g_seat_seen[i]; const int id[6] = { p->count, (int)p->offset, (int)p->tex, p->blend, p->kept, p->trust };
        fwrite(id, sizeof id, 1, f); fwrite(p->R, 64, 1, f);
    }
    if (!--left) { fclose(f); done = 1; fprintf(stderr, "[seat] frame %u: the car's parts are written down\n", g_frame); }
#endif
}

/* A picture is over: where the shell was in it, and everything else in the shell. */
static void seat_settle(int fresh)
{
    static float was[16]; static int still, over, known, absent;
    if (fresh) { memcpy(g_seat_body, seat_same, sizeof seat_same); memcpy(g_seat_slow, seat_same, sizeof seat_same); g_seat_tumble = 0; known = 0; g_seat_shell = 0; absent = 0; }
    const SeatPiece *shell = seat_find_shell(fresh || known < 60 || absent > 10);
    float inv[16];
    if (shell) { absent = 0; memcpy(g_seat_body, shell->R, sizeof g_seat_body); }
    else { absent++; if (g_seat_nseen) g_seat_sum.lost++; }
    seat_unturn(g_seat_body, inv);
    for (int i = 0; i < g_seat_nseen; i++) {
        SeatPiece *p = g_seat_seen[i]; float rel[16]; mat_mul(rel, inv, p->R);
        if (p->kept) {
            const float d = seat_apart(rel, p->was);
            if (d < 0.0008f) { if (p->trust < 1000) p->trust++; } else p->trust = 0;
            if (p->trust > 30) { g_seat_sum.parts++; if (d > g_seat_sum.left) g_seat_sum.left = d; } else g_seat_sum.other++;
        }
        memcpy(p->was, rel, sizeof rel);
    }
    {   /* how it goes on, and whether it lies still */
        float back[16]; seat_unturn(was, back); mat_mul(back, back, g_seat_body); mat_mul(g_seat_ahead, g_seat_body, back); seat_square(g_seat_ahead);
        still = seat_apart(was, g_seat_body) < 0.03f ? still + 1 : 0; memcpy(was, g_seat_body, sizeof was);
    }
    over = g_seat_tumble ? over + 1 : 0;
    if (over > 90 && (still > 150 || over > 600)) {      /* lost count of its parts on the way: it stands on its wheels again, begin anew */
        fprintf(stderr, "[seat] frame %u: back in the car, its parts found again\n", g_frame);
        memset(g_seat_piece, 0, sizeof g_seat_piece); memcpy(g_seat_body, seat_same, sizeof seat_same); memcpy(g_seat_slow, seat_same, sizeof seat_same); g_seat_tumble = over = still = known = 0; g_seat_shell = 0;
    }
    { const float q = seat_apart(g_seat_body, g_seat_slow), o = seat_gap(g_seat_body, seat_same); if (q > g_seat_sum.quiver) g_seat_sum.quiver = q; if (o > g_seat_sum.off) g_seat_sum.off = o; }
    if (known < 60 && seat_apart(g_seat_body, g_seat_slow) > 0.05f) memcpy(g_seat_slow, g_seat_body, sizeof g_seat_slow);      /* still being put in its place: the player with it */
    else if (!g_seat_tumble) { for (int i = 0; i < 16; i++) g_seat_slow[i] += (g_seat_body[i] - g_seat_slow[i]) * 0.04f; seat_square(g_seat_slow); }
    {   /* gone over? outside, until it has stood upright for a while */
        const float *B = g_seat_body, far_ = seat_gap(B, seat_same);
        const int home = B[5] > 0.985f && B[0] > 0.95f && far_ < 0.25f;
        if (known < 60) known = home && shell ? known + 1 : 0;          /* a race begins: the car is only just put down */
        else if (B[5] < 0.95f || B[0] < 0.5f || far_ > 0.35f) {
            if (!g_seat_tumble) fprintf(stderr, "[seat] frame %u: the car goes over (upright %.2f, ahead %.2f, %.2f m off): outside\n", g_frame, B[5], B[0], far_);
            g_seat_tumble = 75;
        } else if (g_seat_tumble && home && !--g_seat_tumble) {
            memcpy(g_seat_slow, g_seat_body, sizeof g_seat_slow);
            fprintf(stderr, "[seat] frame %u: back in the car\n", g_frame);
        }
    }
    seat_record();
    g_seat_nseen = 0;
}

static int seat_is_own(const float *P, int count, uint32_t offset, GLuint tex)
{
    float m[16], R[16];
    /* not told by its picture: one that has none wears the last thing's */
    if (g_seat_raw_frame != g_frame || !seat_pose_of(P, m)) return 0;
    mat_mul(R, g_seat_back, m);
    const float *a = R + 12;
    if (!(fabsf(a[0]) < 4 && fabsf(a[1]) < 4 && fabsf(a[2]) < 5)) return 0;
    const int inside = fabsf(a[0]) < 1.6f && a[1] > -1.2f && a[1] < 2.2f && fabsf(a[2]) < 3.2f;
    const uint32_t key = ((uint32_t)count * 2654435761u) ^ (offset * 40503u);
    SeatPiece *row = g_seat_piece[key >> 25], *p = NULL, *old = row;
    float near_ = 1e9f;
    for (int i = 0; i < SEAT_ROW; i++) {
        SeatPiece *q = &row[i];
        if (g_frame - q->frame > g_frame - old->frame) old = q;
        if (q->key != key || g_frame - q->frame > (q->kept > 60 ? 30u : 3u) || (!g_replaying && !g_seat_again && q->frame == g_frame)) continue;
        float was[3] = { q->at[0], q->at[1], q->at[2] };
        if (g_seat_tumble && q->kept > 60) for (int k = 0; k < 3; k++) was[k] = g_seat_ahead[k] * q->was[12] + g_seat_ahead[4 + k] * q->was[13] + g_seat_ahead[8 + k] * q->was[14] + g_seat_ahead[12 + k];
        const float far_ = fabsf(was[0] - a[0]) + fabsf(was[1] - a[1]) + fabsf(was[2] - a[2]);
        if (far_ < near_ && far_ < (q->kept > 60 ? 0.9f : 0.10f)) { near_ = far_; p = q; }     /* long the car's: in a crash it may leap */
    }
    if (g_replaying || g_seat_again) { if (!p || !p->own || !g_seat_live) return 0; memcpy(g_seat_own, p->T, sizeof g_seat_own); memcpy(g_seat_at, p->X, sizeof g_seat_at); return 1; }
    if (!p) {
        if (!inside) return 0;
        p = old; memset(p, 0, sizeof *p); p->key = key;
        if (g_seat_now_at == g_frame) {         /* new, but on the shell to a hair: a display of the car's that is longer or shorter than it was */
            float rel[16]; mat_mul(rel, g_seat_now, R);
            if (seat_apart(rel, seat_same) < 0.002f) { p->kept = 4; memcpy(p->was, seat_same, sizeof p->was); }
        }
    }
    else if (p->kept < 1000) p->kept++;
    memcpy(p->at, a, sizeof p->at); memcpy(p->R, R, sizeof R); p->frame = g_frame;
    p->count = count; p->offset = offset; p->tex = tex; p->blend = glIsEnabled(GL_BLEND) != 0;
    p->own = p->kept >= 4;
    if (g_seat_nseen < SEAT_SEEN) g_seat_seen[g_seat_nseen++] = p;
    if (p->trust > 30 && g_seat_now_at != g_frame) { float inv[16]; seat_unturn(R, inv); mat_mul(g_seat_now, p->was, inv); g_seat_now_at = g_frame; }  /* fixed to the shell: that is where the shell is */
    if (!p->own || !g_seat_live) return 0;
    seat_place(p); memcpy(g_seat_at, p->X, sizeof g_seat_at);
    memcpy(g_seat_own, p->T, sizeof g_seat_own);
    return 1;
}
static void seat_drawn(const float *mv) { (void)mv; }

/* The car's own nod, roll and rise over the road, less what of it only
 * trembles: from inside it is the whole world that would. What the level one
 * is off the real one by (raw's axes to it). */
static float g_seat_calm[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static float g_seat_truth[6];           /* this picture's place and turns, for the record */
static void seat_steady(const float pos[3], const int16_t turn[3], const float *car, int fresh)
{
    static float at[3], by[3]; static int16_t was[3]; static float now[3], height;
    const float unit = 6.283185307f / 65536;
    for (int i = 0; i < 3; i++) { g_seat_truth[i] = pos[i]; g_seat_truth[3 + i] = turn[i] * unit; }
    if (fresh) { now[0] = turn[0] * unit; now[1] = turn[2] * unit; }
    else { now[0] += (int16_t)(turn[0] - was[0]) * unit; now[1] += (int16_t)(turn[2] - was[2]) * unit; }
    memcpy(was, turn, sizeof was); now[2] = pos[1];
    if (fresh || fabsf(now[2] - height) > 1) { memcpy(at, now, sizeof at); memset(by, 0, sizeof by); }
    height = now[2];
    static const float most[3] = { 0.03f, 0.03f, 0.05f };
    for (int i = 0; i < 3; i++) {
        const float guess = at[i] + by[i], off = now[i] - guess;
        at[i] = guess + off * 0.2f; by[i] += off * 0.03f;
        if (at[i] > now[i] + most[i]) { at[i] = now[i] + most[i]; }
        if (at[i] < now[i] - most[i]) { at[i] = now[i] - most[i]; }
    }
    float p[3] = { pos[0], at[2], pos[2] }, a[3] = { at[0], turn[1] * unit, at[1] }, m[16], inv[16], c[16];
    const float sx = sinf(a[0]), cx = cosf(a[0]), sy = sinf(a[1]), cy = cosf(a[1]), sz = sinf(a[2]), cz = cosf(a[2]);
    m[0] = cy * cz + sy * sx * sz;  m[1] = cx * sz;  m[2] = -sy * cz + cy * sx * sz;  m[3] = 0;
    m[4] = -cy * sz + sy * sx * cz; m[5] = cx * cz;  m[6] = sy * sz + cy * sx * cz;   m[7] = 0;
    m[8] = sy * cx;                 m[9] = -sx;      m[10] = cy * cx;                 m[11] = 0;
    for (int i = 0; i < 3; i++) m[12 + i] = p[i] - pos[i]; m[15] = 1;
    memcpy(c, car, sizeof c); c[12] = c[13] = c[14] = 0;
    seat_unturn(c, inv); mat_mul(g_seat_calm, inv, m);
}

/* Camera space to the seat's. 0: not now - the camera is off somewhere on its
 * own, or the car is on its side, where nobody wants to be inside it. */
static int seat_level(const float *view, const float *seat, const float pos[3], const int16_t turn[3], int again, float *out)
{
    static unsigned last = ~0u - 99;
    float car[16], s[16]; double eye_car[16];
    for (int i = 0; i < 3; i++) if (!(fabsf(pos[i]) < 1e7f)) return 0;
    seat_car(pos, turn, car);
    if (car[5] < 0.7f) g_seat_tumble = 75;
    /* in doubles: kilometres from the course's start, a float's last bit is half a millimetre */
    for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) eye_car[c * 4 + k] = (double)view[k] * car[c * 4] + (double)view[4 + k] * car[c * 4 + 1] + (double)view[8 + k] * car[c * 4 + 2] + (double)view[12 + k] * car[c * 4 + 3];
    for (int i = 0; i < 16; i++) g_seat_raw[i] = (float)eye_car[i];
    seat_unturn(g_seat_raw, g_seat_back);
    g_seat_raw_frame = g_frame; seat_here = seat;
    if (!again) {
        seat_settle(g_frame - last > 30);
        seat_steady(pos, turn, car, g_frame - last > 30);
        if (++g_seat_sum.pictures == 600) {
            fprintf(stderr, "[seat] frame %u: %.1f parts fixed to the shell a picture, to %.2f mm, %.1f others; the shell shook by up to %.1f mm, was up to %.1f mm off; not seen in %u\n",
                    g_frame, g_seat_sum.parts / 600.f, g_seat_sum.left * 1000, g_seat_sum.other / 600.f, g_seat_sum.quiver * 1000, g_seat_sum.off * 1000, g_seat_sum.lost);
            memset(&g_seat_sum, 0, sizeof g_seat_sum);
        }
        last = g_frame;
    }
    mat_mul(s, g_seat_raw, g_seat_calm); mat_mul(s, s, g_seat_slow); memcpy(g_seat_pose, s, sizeof s);
    seat_sit(s, g_seat_sat); memcpy(g_seat_own, g_seat_sat, sizeof g_seat_own);
    if (g_seat_tumble) return 0;
    if (s[12] * s[12] + s[13] * s[13] + s[14] * s[14] > 144) return 0;
    memcpy(out, g_seat_sat, sizeof g_seat_sat);
    return 1;
}

static int seat_try(const float *view, float *out)
{
    static float pos[3]; static int16_t turn[3];
    const uint32_t car = GVA(0x8279da0);
    if (!g_seat_again) for (int i = 0; i < 3; i++) { pos[i] = rdss(car + 24 + 4 * i); turn[i] = (int16_t)rd16(car + 48 + 2 * i); }
    int ok = seat_level(view, seat_now(), pos, turn, g_seat_again, out);
    static int told;
    if (ok && !told) { told = 1; fprintf(stderr, "[seat] frame %u: car %u at %.2f %.2f %.2f from the camera\n", g_frame, rd32(GVA(0x8304048)), g_seat_pose[12], g_seat_pose[13], g_seat_pose[14]); }
    return ok;
}

/* A nearer cut than the game's, so the driver's own head is not in the way:
 * the same far end, another near one. */
static int limb_head_off(void);
static void seat_clip(float *p10, float *p14)
{
    if (*p10 >= -1 || *p14 >= 0) return;
    /* Four times as far as the game's: its lens ends at a flat wall, which a
     * turned head sees from aside, and the farthest hills went in and out of it */
    const float f = 4 * *p14 / (*p10 + 1), n = !g_seat_live ? 0.2f : g_seat_live == SEAT_INSIDE && limb_head_off() && g_seat_near > 0.10f ? 0.10f : g_seat_near;   /* no head to cut away */
    if (!(f > 10)) return;
    *p10 = -(f + n) / (f - n); *p14 = -2 * f * n / (f - n);
}

static int g_seat_next, g_seat_pass;       /* the view button was pressed; pictures left of the game's own */

/* A press that began in a race is ours to its end, one from a menu the game's. */
static int g_view_was, g_view_ours;
int stereo_vr_view(int down)
{
#define was g_view_was
#define ours g_view_ours
    if (down && !was) { ours = g_vr_world; if (ours) g_seat_next = 1; }
    was = down;
    if (down && ours) down = 0;
#undef was
#undef ours
    return down || (g_seat_pass > 0 && g_vr_world);
}

/* A menu is closing: a view button still held was pressed in there. */
void stereo_vr_view_spent(void) { g_view_was = g_view_ours = 1; g_seat_next = 0; }

/* ---- for Pit stop ---- */
static float g_seats_before[SEAT_VIEWS][SEAT_CARS][3];
static int g_seat_on_before;
int  stereo_vr_menu(void) { return g_or2 && vr.wanted; }
void stereo_seat_begin(void) { memcpy(g_seats_before, g_seats, sizeof g_seats); g_seat_on_before = g_seat_on; }
void stereo_seat_end(int keep)
{
    if (!keep) { memcpy(g_seats, g_seats_before, sizeof g_seats); g_seat_on = g_seat_on_before; }
    seat_save();
}
void stereo_seat_view(int d) { g_seat_on = (g_seat_on + SEAT_VIEWS + d) % SEAT_VIEWS; }
void stereo_seat_keep(void) { seat_save(); }
void stereo_seat_reset(void) { memcpy(seat_now(), seat_usual[g_seat_on], sizeof seat_usual[0]); }
/* Where the view is, in metres from where it starts out. */
void stereo_seat_get(int *view, float at[3])
{
    const float *s = seat_now();
    *view = g_seat_on;
    for (int i = 0; i < 3; i++) at[i] = s[i] - seat_usual[g_seat_on][i];
}
void stereo_seat_move(const float d[3])
{
    static const float low[2][3] = { { -2, -1.5f, -6 }, { -1.2f, 0.2f, -3 } }, high[2][3] = { { 2, 2, 3 }, { 1.2f, 2.2f, 2 } };
    float *s = seat_now();
    const int k = g_seat_on != SEAT_REAR;
    for (int i = 0; i < 3; i++) { s[i] += d[i]; if (s[i] < low[k][i]) s[i] = low[k][i]; if (s[i] > high[k][i]) s[i] = high[k][i]; }
}

static void seat_poll(void)
{
    typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } Pad;
    typedef DWORD (WINAPI *GetState)(DWORD, void *);
    static GetState get; static int looked, was, key, spoiled, moved; static unsigned since;
    if (!looked) {
        looked = 1;
        HMODULE m = LoadLibraryW(L"xinput1_4.dll");
        if (m) get = (GetState)(void *)GetProcAddress(m, "XInputGetState");
    }
    Pad p = { 0 };
    for (DWORD i = 0; get && i < 2; i++) { Pad q = { 0 }; if (!get(i, &q) && (q.buttons || !i)) p = q; if (p.buttons & 0x80) break; }
    const int down = (p.buttons & 0x80) != 0, end = (GetAsyncKeyState(VK_END) & 0x8000) != 0;
    int flip = (end && !key) || g_seat_next;
    key = end; g_seat_next = 0;
    if (g_seat_pass > 0) g_seat_pass--;
    float d[3] = { 0 };
    if (down && !was) { since = g_frame; spoiled = 0; }
    if (down && (p.buttons & 0x40)) spoiled = 1;            /* both sticks: a marked picture */
    if (!down && was && !spoiled && g_frame - since <= 20) g_seat_pass = 5;
    was = down;
    if (g_vr_world) {
#define KEY(k) ((GetAsyncKeyState(k) & 0x8000) != 0)
        d[0] += KEY(VK_NUMPAD6) - KEY(VK_NUMPAD4); d[2] += KEY(VK_NUMPAD2) - KEY(VK_NUMPAD8); d[1] += KEY(VK_NUMPAD9) - KEY(VK_NUMPAD3);
#undef KEY
        if (flip) { g_seat_on = (g_seat_on + 1) % SEAT_VIEWS; vr.recentre = 1; seat_save(); fprintf(stderr, "[seat] frame %u: %s\n", g_frame, seat_name[g_seat_on]); }
    }
    if (g_vr_world && (d[0] || d[1] || d[2])) {
        for (int i = 0; i < 3; i++) d[i] *= 0.004f;
        stereo_seat_move(d);
        moved = 1;
    } else if (moved) {
        moved = 0; seat_save();
        const float *s = seat_now();
        fprintf(stderr, "[seat] %s, car %u: %.3f %.3f %.3f\n", seat_name[g_seat_on], rd32(GVA(0x8304048)), s[0], s[1], s[2]);
    }
}
