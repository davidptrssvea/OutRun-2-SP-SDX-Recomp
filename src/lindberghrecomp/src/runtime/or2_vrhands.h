/* The headset's controllers, read on its own thread. Included by or2_xr.h.
 *
 * Every step is allowed to fail: without them the game is played with the pad,
 * the wheel or the keyboard as before. What they do in the game is the host's
 * business (or2_vrpad.h). */
#define XR_HAND_FUNCS(X) \
    X(xrStringToPath) X(xrCreateActionSet) X(xrCreateAction) X(xrSuggestInteractionProfileBindings) X(xrAttachSessionActionSets) \
    X(xrCreateActionSpace) X(xrLocateSpace) X(xrSyncActions) X(xrGetActionStateBoolean) X(xrGetActionStateFloat) \
    X(xrGetActionStateVector2f) X(xrGetActionStatePose) X(xrApplyHapticFeedback)
#define X(f) static PFN_##f p_##f;
XR_HAND_FUNCS(X)
#undef X

enum { VA_STICK, VA_TRIGGER, VA_GRIP, VA_A, VA_B, VA_X, VA_Y, VA_MENU, VA_CLICK, VA_CENTRE, VA_POSE, VA_SHAKE, VA_COUNT };
static struct {
    int loaded, on;
    XrActionSet set; XrAction act[VA_COUNT]; XrPath side[2]; XrSpace space[2];
    unsigned was; int stick;
    /* under vr.lock */
    LgVrPad pad; float shake[2];
} vh;

static void vh_load(PFN_xrGetInstanceProcAddr get)
{
    vh.loaded = 1;
#define X(f) if (XR_FAILED(get(vr.instance, #f, (PFN_xrVoidFunction *)&p_##f)) || !p_##f) vh.loaded = 0;
    XR_HAND_FUNCS(X)
#undef X
    if (!vh.loaded) VR_LOG("controllers: the runtime lacks something they need\n");
}

typedef struct { int act; const char *path; } VhBind;
static void vh_suggest(const char *profile, const VhBind *b, uint32_t n)
{
    XrActionSuggestedBinding s[32]; XrPath prof;
    if (n > 32 || XR_FAILED(p_xrStringToPath(vr.instance, profile, &prof))) return;
    for (uint32_t i = 0; i < n; i++) { s[i].action = vh.act[b[i].act]; if (XR_FAILED(p_xrStringToPath(vr.instance, b[i].path, &s[i].binding))) return; }
    XrInteractionProfileSuggestedBinding sb = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING, NULL, prof, n, s };
    XrResult r = p_xrSuggestInteractionProfileBindings(vr.instance, &sb);
    if (XR_FAILED(r)) VR_LOG("controllers: %s not taken (%d)\n", profile, (int)r);
}

#define VH_L "/user/hand/left/"
#define VH_R "/user/hand/right/"
#define VH_BOTH(act, path) { act, VH_L path }, { act, VH_R path }
/* Once the session is there and before it begins. */
static void vh_start(void)
{
    static const struct { const char *name; XrActionType type; int both; } what[VA_COUNT] = {
        { "stick", XR_ACTION_TYPE_VECTOR2F_INPUT, 1 }, { "pedal", XR_ACTION_TYPE_FLOAT_INPUT, 1 }, { "grip", XR_ACTION_TYPE_FLOAT_INPUT, 1 },
        { "view", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 }, { "start", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 }, { "coin", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 },
        { "pit_stop", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 }, { "menu", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 }, { "wheel_on_off", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 }, { "recentre", XR_ACTION_TYPE_BOOLEAN_INPUT, 0 },
        { "hand", XR_ACTION_TYPE_POSE_INPUT, 1 }, { "shake", XR_ACTION_TYPE_VIBRATION_OUTPUT, 1 } };
    static const VhBind touch[] = {
        VH_BOTH(VA_STICK, "input/thumbstick"), VH_BOTH(VA_TRIGGER, "input/trigger/value"), VH_BOTH(VA_GRIP, "input/squeeze/value"),
        { VA_A, VH_R "input/a/click" }, { VA_B, VH_R "input/b/click" }, { VA_X, VH_L "input/x/click" }, { VA_Y, VH_L "input/y/click" },
        { VA_MENU, VH_L "input/menu/click" }, { VA_CLICK, VH_L "input/thumbstick/click" }, { VA_CENTRE, VH_R "input/thumbstick/click" },
        VH_BOTH(VA_POSE, "input/grip/pose"), VH_BOTH(VA_SHAKE, "output/haptic") };
    static const VhBind index[] = {
        VH_BOTH(VA_STICK, "input/thumbstick"), VH_BOTH(VA_TRIGGER, "input/trigger/value"), VH_BOTH(VA_GRIP, "input/squeeze/value"),
        { VA_A, VH_R "input/a/click" }, { VA_B, VH_R "input/b/click" }, { VA_X, VH_L "input/a/click" }, { VA_Y, VH_L "input/b/click" },
        { VA_CLICK, VH_L "input/thumbstick/click" }, { VA_CENTRE, VH_R "input/thumbstick/click" }, VH_BOTH(VA_POSE, "input/grip/pose"), VH_BOTH(VA_SHAKE, "output/haptic") };
    static const VhBind motion[] = {
        VH_BOTH(VA_STICK, "input/thumbstick"), VH_BOTH(VA_TRIGGER, "input/trigger/value"), VH_BOTH(VA_GRIP, "input/squeeze/click"),
        { VA_A, VH_R "input/trackpad/click" }, { VA_B, VH_R "input/menu/click" }, { VA_X, VH_L "input/trackpad/click" },
        { VA_MENU, VH_L "input/menu/click" }, { VA_CLICK, VH_L "input/thumbstick/click" }, { VA_CENTRE, VH_R "input/thumbstick/click" },
        VH_BOTH(VA_POSE, "input/grip/pose"), VH_BOTH(VA_SHAKE, "output/haptic") };
    if (!vh.loaded) return;
    XrActionSetCreateInfo si = { XR_TYPE_ACTION_SET_CREATE_INFO };
    strcpy(si.actionSetName, "drive"); strcpy(si.localizedActionSetName, "Driving");
    XrResult r = p_xrCreateActionSet(vr.instance, &si, &vh.set);
    if (XR_FAILED(r)) { vr_fail("xrCreateActionSet", r); return; }
    p_xrStringToPath(vr.instance, "/user/hand/left", &vh.side[0]); p_xrStringToPath(vr.instance, "/user/hand/right", &vh.side[1]);
    for (int i = 0; i < VA_COUNT; i++) {
        XrActionCreateInfo ci = { XR_TYPE_ACTION_CREATE_INFO };
        strcpy(ci.actionName, what[i].name); strcpy(ci.localizedActionName, what[i].name); ci.actionType = what[i].type;
        if (what[i].both) { ci.countSubactionPaths = 2; ci.subactionPaths = vh.side; }
        if (XR_FAILED(r = p_xrCreateAction(vh.set, &ci, &vh.act[i]))) { vr_fail("xrCreateAction", r); return; }
    }
    vh_suggest("/interaction_profiles/oculus/touch_controller", touch, sizeof touch / sizeof *touch);
    vh_suggest("/interaction_profiles/valve/index_controller", index, sizeof index / sizeof *index);
    vh_suggest("/interaction_profiles/microsoft/motion_controller", motion, sizeof motion / sizeof *motion);
    for (int h = 0; h < 2; h++) {
        XrActionSpaceCreateInfo ai = { XR_TYPE_ACTION_SPACE_CREATE_INFO, NULL, vh.act[VA_POSE], vh.side[h], { { 0, 0, 0, 1 }, { 0, 0, 0 } } };
        if (XR_FAILED(r = p_xrCreateActionSpace(vr.session, &ai, &vh.space[h]))) { vr_fail("xrCreateActionSpace", r); return; }
    }
    XrSessionActionSetsAttachInfo at = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO, NULL, 1, &vh.set };
    if (XR_FAILED(r = p_xrAttachSessionActionSets(vr.session, &at))) { vr_fail("xrAttachSessionActionSets", r); return; }
    vh.on = 1;
}

static int vh_down(int act)
{
    XrActionStateGetInfo gi = { XR_TYPE_ACTION_STATE_GET_INFO, NULL, vh.act[act], XR_NULL_PATH };
    XrActionStateBoolean s = { XR_TYPE_ACTION_STATE_BOOLEAN };
    return XR_SUCCEEDED(p_xrGetActionStateBoolean(vr.session, &gi, &s)) && s.isActive && s.currentState;
}
static float vh_pull(int act, int h, int *live)
{
    XrActionStateGetInfo gi = { XR_TYPE_ACTION_STATE_GET_INFO, NULL, vh.act[act], vh.side[h] };
    XrActionStateFloat s = { XR_TYPE_ACTION_STATE_FLOAT };
    if (XR_FAILED(p_xrGetActionStateFloat(vr.session, &gi, &s)) || !s.isActive) return 0;
    *live = 1;
    return s.currentState;
}

/* Every refresh of the headset. right: the head's right, level with the floor. */
static void vh_poll(XrTime at, const float right[2])
{
    LgVrPad p; memset(&p, 0, sizeof p);
    if (!vh.on) return;
    XrActiveActionSet active = { vh.set, XR_NULL_PATH };
    XrActionsSyncInfo sy = { XR_TYPE_ACTIONS_SYNC_INFO, NULL, 1, &active };
    if (p_xrSyncActions(vr.session, &sy) == XR_SUCCESS) {
        p.gas = vh_pull(VA_TRIGGER, 1, &p.live); p.brake = vh_pull(VA_TRIGGER, 0, &p.live);
        p.grip[0] = vh_pull(VA_GRIP, 0, &p.live); p.grip[1] = vh_pull(VA_GRIP, 1, &p.live);
        for (int h = 0; h < 2; h++) {
            XrActionStateGetInfo gi = { XR_TYPE_ACTION_STATE_GET_INFO, NULL, vh.act[VA_STICK], vh.side[h] };
            XrActionStateVector2f s = { XR_TYPE_ACTION_STATE_VECTOR2F };
            if (XR_SUCCEEDED(p_xrGetActionStateVector2f(vr.session, &gi, &s)) && s.isActive) { p.stick[h][0] = s.currentState.x; p.stick[h][1] = s.currentState.y; }
        }
        for (int i = 0; i < 7; i++) if (vh_down(VA_A + i)) p.buttons |= 1u << i;
        int there = 0;
        for (int h = 0; h < 2; h++) {
            XrSpaceLocation l = { XR_TYPE_SPACE_LOCATION };
            if (XR_FAILED(p_xrLocateSpace(vh.space[h], vr.space, at, &l)) || !(l.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) continue;
            p.hand[h][0] = l.pose.position.x; p.hand[h][1] = l.pose.position.y; p.hand[h][2] = l.pose.position.z;
            there++;
        }
        p.hands = there == 2;
        p.right[0] = right[0]; p.right[1] = right[1];
    }
    float shake[2];
    EnterCriticalSection(&vr.lock);
    vh.pad = p; memcpy(shake, vh.shake, sizeof shake);
    LeaveCriticalSection(&vr.lock);
    static int told;
    if (p.live && !told) { told = 1; VR_LOG("controllers found\n"); }
    /* what a pad would say to the menus */
    int way = p.stick[0][1] > 0.6f ? 1 : p.stick[0][1] < -0.6f ? 2 : p.stick[0][0] < -0.6f ? 3 : p.stick[0][0] > 0.6f ? 4 : 0;
    if (!way && (fabsf(p.stick[0][0]) > 0.35f || fabsf(p.stick[0][1]) > 0.35f)) way = vh.stick;
    host_vr_pressed(p.buttons & ~vh.was, way != vh.stick ? way : 0);
    vh.was = p.buttons; vh.stick = way;
    static DWORD last[2]; const DWORD now = GetTickCount();
    for (int h = 0; h < 2 && p.live; h++) {
        if (shake[h] < 0.04f || now - last[h] < 30) continue;
        last[h] = now;
        XrHapticVibration v = { XR_TYPE_HAPTIC_VIBRATION, NULL, 50000000, XR_FREQUENCY_UNSPECIFIED, shake[h] > 1 ? 1 : shake[h] };
        XrHapticActionInfo hi = { XR_TYPE_HAPTIC_ACTION_INFO, NULL, vh.act[VA_SHAKE], vh.side[h] };
        p_xrApplyHapticFeedback(vr.session, &hi, (const XrHapticBaseHeader *)&v);
    }
}

/* ---- the game's side ---- */
int stereo_vr_pad(LgVrPad *out)
{
    memset(out, 0, sizeof *out);
    if (!vr.wanted || !vr.thread || !vr.running) return 0;
    EnterCriticalSection(&vr.lock);
    *out = vh.pad;
    LeaveCriticalSection(&vr.lock);
    return out->live;
}
void stereo_vr_shake(float left, float right)
{
    if (!vr.wanted || !vr.thread) return;
    EnterCriticalSection(&vr.lock);
    vh.shake[0] = left; vh.shake[1] = right;
    LeaveCriticalSection(&vr.lock);
}
