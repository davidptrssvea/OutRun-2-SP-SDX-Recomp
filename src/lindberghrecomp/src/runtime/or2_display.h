/* What Pit stop can change of the 3D picture while the game runs. Included by
 * stereo.c, kept in Local\vr-display.txt. Whether it is flat, side by side or
 * in a headset is the start menu's choice (display.h of the launcher), and
 * comes by LINDBERGH_STEREO and OR2_VR. */
static const char show_file[] = "../../../vr-display.txt";
static int g_show_depth;                /* the strength was set here */
static int g_vr_rumble = 1;
static int g_wheel, g_wheel_lock = 80;  /* the controllers held like a wheel; degrees to full lock */

static void show_load(void)
{
    char line[128]; int n; float f;
    FILE *in = fopen(show_file, "r");
    if (!in) return;
    while (fgets(line, sizeof line, in)) {
        if (sscanf(line, "strength %f", &f) == 1 && f >= 0 && f <= 0.3f) { g_or2_sep = f; g_show_depth = 1; }
        else if (sscanf(line, "rumble %d", &n) == 1) g_vr_rumble = n != 0;
        else if (sscanf(line, "wheel %d", &n) == 1) g_wheel = n != 0;
        else if (sscanf(line, "lock %d", &n) == 1 && n >= 30 && n <= 270) g_wheel_lock = n;
        else if (sscanf(line, "hands %d", &n) == 1 && n >= 0 && n <= 2) { g_limb_show = n != 0; g_limb_menu = 1; }
    }
    fclose(in);
}

static void show_save(void)
{
    FILE *f = fopen(show_file, "w");
    if (!f) { fprintf(stderr, "[3d] vr-display.txt could not be written\n"); return; }
    if (g_show_depth) fprintf(f, "strength %.3f\n", g_or2_sep);
    if (g_limb_menu) fprintf(f, "hands %d\n", g_limb_show);
    if (!g_vr_rumble) fprintf(f, "rumble 0\n");
    if (g_wheel || g_wheel_lock != 80) fprintf(f, "wheel %d\nlock %d\n", g_wheel, g_wheel_lock);
    fclose(f);
}

/* ---- for Pit stop ---- */
int  stereo_strength(void) { return g_on && g_or2 && !vr.wanted ? (int)lrintf(g_or2_sep / 0.0012f) : -1; }      /* percent; -1: not side by side */
void stereo_strength_set(int percent) { g_or2_sep = (percent < 0 ? 0 : percent > 200 ? 200 : percent) * 0.0012f; g_show_depth = 1; show_save(); }
int  stereo_hands(void) { return g_limb_show; }
int  stereo_rumble(void) { return g_vr_rumble; }
void stereo_rumble_set(int on) { g_vr_rumble = on != 0; show_save(); }
int  stereo_wheel(void) { return g_wheel; }
void stereo_wheel_set(int on) { g_wheel = on != 0; show_save(); }
int  stereo_wheel_lock(void) { return g_wheel_lock; }
void stereo_wheel_lock_set(int d) { g_wheel_lock = d < 30 ? 30 : d > 270 ? 270 : d; show_save(); }
void stereo_hands_set(int n) { g_limb_show = n != 0; g_limb_menu = 1; show_save(); }
