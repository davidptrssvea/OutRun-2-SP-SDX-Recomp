/* OutRun 2 SP SDX in a headset. Included by stereo.c.
 *
 * The game runs at 60 pictures a second and a headset at 72 to 120, so the
 * headset has a thread and a GL context of its own. The game leaves each
 * finished pair of eyes in one of a few shared slots with the head pose they
 * were drawn for; the headset thread shows the newest finished pair on every
 * refresh with that pose, and the runtime turns it to where the head is now.
 *
 * The runtime is loaded straight from the registry's active entry, so nothing
 * beyond the four Khronos headers in openxr/ is needed to build. */
#include <windows.h>
#include <unknwn.h>
#include <wchar.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_NO_PROTOTYPES
#include "openxr/openxr.h"
#include "openxr/openxr_platform.h"
#include "openxr/openxr_loader_negotiation.h"

#define XR_FUNCS(X) \
    X(xrCreateInstance) X(xrGetInstanceProperties) X(xrGetSystem) X(xrGetSystemProperties) \
    X(xrEnumerateViewConfigurationViews) X(xrGetOpenGLGraphicsRequirementsKHR) X(xrCreateSession) \
    X(xrCreateReferenceSpace) X(xrEnumerateSwapchainFormats) X(xrCreateSwapchain) X(xrEnumerateSwapchainImages) \
    X(xrAcquireSwapchainImage) X(xrWaitSwapchainImage) X(xrReleaseSwapchainImage) X(xrPollEvent) \
    X(xrDestroySession) X(xrDestroyInstance) X(xrRequestExitSession) X(xrBeginSession) X(xrEndSession) X(xrWaitFrame) X(xrBeginFrame) X(xrEndFrame) X(xrLocateViews)
#define X(f) static PFN_##f p_##f;
XR_FUNCS(X)
#undef X

enum { VR_SCREEN, VR_WORLD };           /* a picture on a screen, or the world around the head */
#define VR_SLOTS 5
typedef struct {
    GLuint tex[2], fbo[2];              /* fbo: the game's context */
    GLsync done;
    unsigned id;                        /* 0: never filled */
    int kind;
    XrPosef pose[2];
    XrFovf fov[2];
    XrPosef screen;                     /* the screen's middle */
} VrSlot;

static struct {
    int wanted, tried, ew, eh;
    HWND window; HDC dc; HGLRC gl;
    CRITICAL_SECTION lock;
    volatile LONG running;              /* a session is between begin and end */
    volatile LONG quit; HANDLE thread;
    XrInstance instance; XrSession session; XrSpace space;
    XrTime next; XrDuration period;     /* under lock */
    VrSlot slot[VR_SLOTS];
    unsigned ids, reading;
    /* the game thread's own */
    int kind, located, recentre;
    XrView view[2];
    float origin_q[4], origin_p[3];
    int seen;                           /* the head has been found at least once */
} vr = { .recentre = 1, .origin_q = { 0, 0, 0, 1 } };

#include "or2_vr_version.h"
#define VR_LOG(...) fprintf(stderr, "[vr] " __VA_ARGS__)

/* 60 pictures a second only go evenly into a headset at 120: at 72 or 90 some
 * of them are seen once and some twice, and whatever is near shivers. Asked
 * for where the runtime lets a game ask. */
static PFN_xrEnumerateDisplayRefreshRatesFB p_vr_rates;
static PFN_xrRequestDisplayRefreshRateFB p_vr_rate;
static int vr_has(PFN_xrGetInstanceProcAddr get, const char *name)
{
    PFN_xrEnumerateInstanceExtensionProperties list = NULL; uint32_t n = 0; int found = 0;
    if (XR_FAILED(get(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties", (PFN_xrVoidFunction *)&list)) || !list) return 0;
    if (XR_FAILED(list(NULL, 0, &n, NULL)) || !n || n > 512) return 0;
    XrExtensionProperties *e = (XrExtensionProperties *)calloc(n, sizeof *e);
    if (!e) return 0;
    for (uint32_t i = 0; i < n; i++) e[i].type = XR_TYPE_EXTENSION_PROPERTIES;
    if (XR_SUCCEEDED(list(NULL, n, &n, e))) for (uint32_t i = 0; i < n && !found; i++) found = !strcmp(e[i].extensionName, name);
    free(e);
    return found;
}
static void vr_ask_rate(XrSession session)
{
    float rate[32]; uint32_t n = 0; int even = 0;
    if (!p_vr_rates || !p_vr_rate || XR_FAILED(p_vr_rates(session, 32, &n, rate))) { fprintf(stderr, "[vr] the headset's rate is its own to choose: 120 Hz suits this game best\n"); return; }
    fprintf(stderr, "[vr] rates offered:"); for (uint32_t i = 0; i < n; i++) { fprintf(stderr, " %.0f", rate[i]); if (fabsf(rate[i] - 120) < 1) even = 1; }
    if (even) fprintf(stderr, "; asked for 120: %d\n", (int)p_vr_rate(session, 120)); else fprintf(stderr, "; 120 is not among them, it would suit this game best\n");
}

static int vr_fail(const char *what, XrResult r);
#include "or2_vrhands.h"

/* ---- finding the runtime ---- */
static int vr_runtime_path(wchar_t *out, size_t room)
{
    wchar_t json[1024] = L"";
    DWORD n = GetEnvironmentVariableW(L"XR_RUNTIME_JSON", json, 1024);
    if (!n || n >= 1024) {
        DWORD size = sizeof json - sizeof *json;
        memset(json, 0, sizeof json);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime", RRF_RT_REG_SZ, NULL, json, &size)) {
            VR_LOG("no active OpenXR runtime is registered\n");
            return 0;
        }
    }
    VR_LOG("runtime %ls\n", json);
    FILE *f = _wfopen(json, L"rb");
    if (!f) { VR_LOG("cannot open that file\n"); return 0; }
    static char text[65536];
    size_t got = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[got] = 0;
    char lib[1024]; size_t k = 0;
    const char *p = strstr(text, "\"library_path\"");
    if (p) p = strchr(p + 14, ':');
    if (p) p = strchr(p, '"');
    if (!p) { VR_LOG("that file names no library\n"); return 0; }
    for (p++; *p && *p != '"' && k + 1 < sizeof lib; p++) {
        if (*p == '\\' && p[1]) p++;
        lib[k++] = *p == '/' ? '\\' : *p;
    }
    lib[k] = 0;
    wchar_t wide[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, lib, -1, wide, 1024)) return 0;
    if (wide[0] && (wide[1] == L':' || (wide[0] == L'\\' && wide[1] == L'\\'))) { if (wcslen(wide) >= room) return 0; wcscpy(out, wide); return 1; }
    wchar_t *slash = wcsrchr(json, L'\\');
    if (!wcschr(wide, L'\\') || !slash) { if (wcslen(wide) >= room) return 0; wcscpy(out, wide); return 1; }
    slash[1] = 0;
    if (wcslen(json) + wcslen(wide) >= room) return 0;
    wcscpy(out, json); wcscat(out, wide);
    return 1;
}

static int vr_fail(const char *what, XrResult r) { VR_LOG("%s failed (%d)\n", what, (int)r); return 0; }

static int vr_load(void)
{
    wchar_t path[2048];
    if (!vr_runtime_path(path, 2048)) return 0;
    HMODULE lib = LoadLibraryExW(path, NULL, wcschr(path, L'\\') ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
    if (!lib) { VR_LOG("cannot load %ls (%lu)\n", path, GetLastError()); return 0; }
    PFN_xrNegotiateLoaderRuntimeInterface negotiate = (PFN_xrNegotiateLoaderRuntimeInterface)(void *)GetProcAddress(lib, "xrNegotiateLoaderRuntimeInterface");
    if (!negotiate) { VR_LOG("the runtime has no loader entry\n"); return 0; }
    XrNegotiateLoaderInfo info = { XR_LOADER_INTERFACE_STRUCT_LOADER_INFO, XR_LOADER_INFO_STRUCT_VERSION, sizeof info,
        1, XR_CURRENT_LOADER_RUNTIME_VERSION, XR_MAKE_VERSION(1, 0, 0), XR_MAKE_VERSION(1, 0x3ff, 0xfff) };
    XrNegotiateRuntimeRequest req = { XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST, XR_RUNTIME_INFO_STRUCT_VERSION, sizeof req, 0, 0, NULL };
    XrResult r = negotiate(&info, &req);
    if (XR_FAILED(r) || !req.getInstanceProcAddr) return vr_fail("negotiation", r);
    PFN_xrGetInstanceProcAddr get = req.getInstanceProcAddr;
    r = get(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction *)&p_xrCreateInstance);
    if (XR_FAILED(r)) return vr_fail("xrCreateInstance lookup", r);
    const char *ext[] = { XR_KHR_OPENGL_ENABLE_EXTENSION_NAME, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME };
    const int rates = vr_has(get, ext[1]);
    XrInstanceCreateInfo ci = { XR_TYPE_INSTANCE_CREATE_INFO };
    strcpy(ci.applicationInfo.applicationName, "OutRun 2 SP SDX VR v" OR2_VR_VERSION); VR_LOG("OutRun 2 SP SDX VR v%s\n", OR2_VR_VERSION);
    strcpy(ci.applicationInfo.engineName, "lindberghrecomp");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    ci.enabledExtensionCount = rates ? 2 : 1; ci.enabledExtensionNames = ext;
    r = p_xrCreateInstance(&ci, &vr.instance);
    if (XR_FAILED(r)) return vr_fail(r == XR_ERROR_EXTENSION_NOT_PRESENT ? "xrCreateInstance (this runtime has no OpenGL support)" : "xrCreateInstance", r);
#define X(f) if (XR_FAILED(r = get(vr.instance, #f, (PFN_xrVoidFunction *)&p_##f))) return vr_fail(#f " lookup", r);
    XR_FUNCS(X)
#undef X
    vh_load(get);
    if (rates) {
        get(vr.instance, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction *)&p_vr_rates);
        get(vr.instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction *)&p_vr_rate);
    }
    XrInstanceProperties ip = { XR_TYPE_INSTANCE_PROPERTIES };
    if (XR_SUCCEEDED(p_xrGetInstanceProperties(vr.instance, &ip)))
        VR_LOG("%s %u.%u.%u\n", ip.runtimeName, (unsigned)XR_VERSION_MAJOR(ip.runtimeVersion), (unsigned)XR_VERSION_MINOR(ip.runtimeVersion), (unsigned)XR_VERSION_PATCH(ip.runtimeVersion));
    return 1;
}

/* ---- the headset's thread ---- */
typedef struct { XrSwapchain chain; XrSwapchainImageOpenGLKHR *image; uint32_t images; int w, h; } VrChain;

static int vr_session(VrChain chain[3])
{
    XrSystemId sys = 0;
    XrSystemGetInfo gi = { XR_TYPE_SYSTEM_GET_INFO }; gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrResult r = XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    for (int i = 0; i < 60 && r == XR_ERROR_FORM_FACTOR_UNAVAILABLE; i++) {
        r = p_xrGetSystem(vr.instance, &gi, &sys);
        if (r == XR_ERROR_FORM_FACTOR_UNAVAILABLE) { if (!i) VR_LOG("waiting for the headset\n"); Sleep(500); }
    }
    if (XR_FAILED(r)) return vr_fail("xrGetSystem", r);
    XrSystemProperties sp = { XR_TYPE_SYSTEM_PROPERTIES };
    p_xrGetSystemProperties(vr.instance, sys, &sp);
    XrGraphicsRequirementsOpenGLKHR need = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
    r = p_xrGetOpenGLGraphicsRequirementsKHR(vr.instance, sys, &need);
    if (XR_FAILED(r)) return vr_fail("xrGetOpenGLGraphicsRequirementsKHR", r);
    XrViewConfigurationView cv[2] = { { XR_TYPE_VIEW_CONFIGURATION_VIEW }, { XR_TYPE_VIEW_CONFIGURATION_VIEW } };
    uint32_t n = 0;
    r = p_xrEnumerateViewConfigurationViews(vr.instance, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, cv);
    if (XR_FAILED(r) || n != 2) return vr_fail("xrEnumerateViewConfigurationViews", r);
    XrGraphicsBindingOpenGLWin32KHR bind = { XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR, NULL, vr.dc, vr.gl };
    XrSessionCreateInfo si = { XR_TYPE_SESSION_CREATE_INFO, &bind, 0, sys };
    r = p_xrCreateSession(vr.instance, &si, &vr.session);
    if (XR_FAILED(r)) return vr_fail("xrCreateSession", r);
    wglMakeCurrent(vr.dc, vr.gl);       /* some runtimes leave another current */
    XrReferenceSpaceCreateInfo rs = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO, NULL, XR_REFERENCE_SPACE_TYPE_LOCAL, { { 0, 0, 0, 1 }, { 0, 0, 0 } } };
    r = p_xrCreateReferenceSpace(vr.session, &rs, &vr.space);
    if (XR_FAILED(r)) return vr_fail("xrCreateReferenceSpace", r);
    vh_start();
    int64_t formats[256]; n = 0;
    r = p_xrEnumerateSwapchainFormats(vr.session, 256, &n, formats);
    if (XR_FAILED(r) || !n) return vr_fail("xrEnumerateSwapchainFormats", r);
    int64_t format = 0;
    static const int64_t like[] = { GL_SRGB8_ALPHA8, GL_RGBA8 };
    for (int i = 0; i < 2 && !format; i++) for (uint32_t k = 0; k < n; k++) if (formats[k] == like[i]) { format = like[i]; break; }
    if (!format) { VR_LOG("no 8-bit swapchain format\n"); return 0; }
    for (int e = 0; e < 3; e++) {
        chain[e].w = e < 2 ? vr.ew : 64; chain[e].h = e < 2 ? vr.eh : 64;
        int mw = (int)cv[e & 1].maxImageRectWidth, mh = (int)cv[e & 1].maxImageRectHeight;
        if (mw > 0 && chain[e].w > mw) chain[e].w = mw;
        if (mh > 0 && chain[e].h > mh) chain[e].h = mh;
        XrSwapchainCreateInfo sc = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
        sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        sc.format = format; sc.sampleCount = 1; sc.faceCount = 1; sc.arraySize = 1; sc.mipCount = 1;
        sc.width = (uint32_t)chain[e].w; sc.height = (uint32_t)chain[e].h;
        r = p_xrCreateSwapchain(vr.session, &sc, &chain[e].chain);
        if (XR_FAILED(r)) return vr_fail("xrCreateSwapchain", r);
        p_xrEnumerateSwapchainImages(chain[e].chain, 0, &chain[e].images, NULL);
        chain[e].image = (XrSwapchainImageOpenGLKHR *)calloc(chain[e].images ? chain[e].images : 1, sizeof *chain[e].image);
        if (!chain[e].image) return 0;
        for (uint32_t i = 0; i < chain[e].images; i++) chain[e].image[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
        r = p_xrEnumerateSwapchainImages(chain[e].chain, chain[e].images, &chain[e].images, (XrSwapchainImageBaseHeader *)chain[e].image);
        if (XR_FAILED(r)) return vr_fail("xrEnumerateSwapchainImages", r);
    }
    VR_LOG("%s: eyes %dx%d (the headset asks for %ux%u), format %#llx\n", sp.systemName, chain[0].w, chain[0].h,
           cv[0].recommendedImageRectWidth, cv[0].recommendedImageRectHeight, (long long)format);
    return 1;
}

static int vr_copy(VrChain *c, GLuint tex, const GLuint fbo[2], int look)
{
    uint32_t i = 0;
    XrSwapchainImageAcquireInfo ai = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (XR_FAILED(p_xrAcquireSwapchainImage(c->chain, &ai, &i))) return 0;
    XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, NULL, XR_INFINITE_DURATION };
    int ok = XR_SUCCEEDED(p_xrWaitSwapchainImage(c->chain, &wi));
    if (ok) {
        /* 1: copied as raw texels. A blit left the headset's image black on
         * NVIDIA: the shared texture did not make a complete framebuffer. */
        static int direct = 1;
        while (glGetError() != GL_NO_ERROR) ;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c->image[i].image, 0);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_FRAMEBUFFER_SRGB);     /* the game's bytes are display values already */
        if (direct && c->w == vr.ew && c->h == vr.eh && glCopyImageSubData)
            glCopyImageSubData(tex, GL_TEXTURE_2D, 0, 0, 0, 0, c->image[i].image, GL_TEXTURE_2D, 0, 0, 0, 0, c->w, c->h, 1);
        else glBlitFramebuffer(0, 0, vr.ew, vr.eh, 0, 0, c->w, c->h, GL_COLOR_BUFFER_BIT, c->w == vr.ew && c->h == vr.eh ? GL_NEAREST : GL_LINEAR);
        GLenum copied = look ? glGetError() : 0;
        unsigned char was[5][4], now[5][4];
        if (look) for (int k = 0; k < 5; k++) glReadPixels(vr.ew * (k + 1) / 6, vr.eh / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, was[k]);
        /* The game leaves anything in alpha, and a headset may show what is
         * not opaque as nothing at all. */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        if (look) {
            GLenum a = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER), b = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[1]);
            int in = 0, out = 0;
            for (int k = 0; k < 5; k++) {
                glReadPixels(c->w * (k + 1) / 6, c->h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, now[k]);
                for (int m = 0; m < 3; m++) { in += was[k][m]; out += now[k][m]; }
            }
            VR_LOG("picture: game %d (alpha %u), headset %d (alpha %u), %s; targets %#x %#x, GL %#x then %#x\n",
                   in, was[2][3], out, now[2][3], direct ? "texels" : "blit", a, b, copied, glGetError());
            if (a == GL_FRAMEBUFFER_COMPLETE && in > 60 && out == 0) { direct = !direct; VR_LOG("the picture arrives black: copying the other way\n"); }
        }
    }
    XrSwapchainImageReleaseInfo ri = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    p_xrReleaseSwapchainImage(c->chain, &ri);
    return ok;
}

/* The room around the screen: one dark blue. */
static int vr_paint_room(VrChain *c, GLuint fbo)
{
    uint32_t i = 0;
    XrSwapchainImageAcquireInfo ai = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, NULL, XR_INFINITE_DURATION };
    XrSwapchainImageReleaseInfo ri = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    if (XR_FAILED(p_xrAcquireSwapchainImage(c->chain, &ai, &i))) return 0;
    int ok = XR_SUCCEEDED(p_xrWaitSwapchainImage(c->chain, &wi));
    if (ok) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c->image[i].image, 0);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.10f, 0.12f, 0.26f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    p_xrReleaseSwapchainImage(c->chain, &ri);
    return ok;
}

static void vr_yaw_only(const float *q, float *out);
static DWORD WINAPI vr_thread(void *arg)
{
    (void)arg;
    static VrChain chain[3];
    if (!wglMakeCurrent(vr.dc, vr.gl)) { VR_LOG("cannot use the shared GL context (%lu)\n", GetLastError()); return 0; }
    if (!vr_load() || !vr_session(chain)) { VR_LOG("off: the game goes on without the headset\n"); return 0; }
    GLuint fbo[2]; glGenFramebuffers(2, fbo);
    VrSlot shown; memset(&shown, 0, sizeof shown);
    int have = 0;
    unsigned frames = 0, fresh = 0, hidden = 0;
    int look = 1, room = 0;
    DWORD mark = GetTickCount();
    DWORD leaving = 0;
    for (;;) {
        if (vr.quit) {      /* ask to leave, and give the runtime a moment to say goodbye */
            if (!leaving) { leaving = GetTickCount() | 1; if (!vr.running || XR_FAILED(p_xrRequestExitSession(vr.session))) break; }
            else if (GetTickCount() - leaving > 700) break;
        }
        XrEventDataBuffer ev = { XR_TYPE_EVENT_DATA_BUFFER };
        while (p_xrPollEvent(vr.instance, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                XrSessionState s = ((XrEventDataSessionStateChanged *)&ev)->state;
                VR_LOG("session state %d\n", (int)s);
                if (s == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi = { XR_TYPE_SESSION_BEGIN_INFO, NULL, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO };
                    XrResult r = p_xrBeginSession(vr.session, &bi);
                    if (XR_FAILED(r)) vr_fail("xrBeginSession", r); else { vr_ask_rate(vr.session); InterlockedExchange(&vr.running, 1); }
                } else if (s == XR_SESSION_STATE_STOPPING) {
                    InterlockedExchange(&vr.running, 0);
                    p_xrEndSession(vr.session);
                } else if (s == XR_SESSION_STATE_EXITING || s == XR_SESSION_STATE_LOSS_PENDING) {
                    InterlockedExchange(&vr.running, 0);
                    VR_LOG("the headset ended the session\n");
                    goto done;
                }
            } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                InterlockedExchange(&vr.running, 0);
                goto done;
            }
            memset(&ev, 0, sizeof ev); ev.type = XR_TYPE_EVENT_DATA_BUFFER;
        }
        if (!vr.running) { Sleep(10); continue; }
        XrFrameState fs = { XR_TYPE_FRAME_STATE };
        XrResult r = p_xrWaitFrame(vr.session, NULL, &fs);
        if (XR_FAILED(r)) { Sleep(10); continue; }
        EnterCriticalSection(&vr.lock);
        vr.next = fs.predictedDisplayTime; vr.period = fs.predictedDisplayPeriod;
        LeaveCriticalSection(&vr.lock);
        if (XR_FAILED(p_xrBeginFrame(vr.session, NULL))) { Sleep(5); continue; }
        /* the newest pair the GPU has finished */
        int pick = -1;
        VrSlot s;
        EnterCriticalSection(&vr.lock);
        for (int i = 0; i < VR_SLOTS; i++) {
            VrSlot *k = &vr.slot[i];
            if (!k->id || k->id <= shown.id || (pick >= 0 && k->id < vr.slot[pick].id) || !k->done) continue;
            GLenum w = glClientWaitSync(k->done, 0, 0);
            if (w == GL_ALREADY_SIGNALED || w == GL_CONDITION_SATISFIED) pick = i;
        }
        if (pick >= 0) { s = vr.slot[pick]; vr.reading = s.id; }
        LeaveCriticalSection(&vr.lock);
        if (pick >= 0) {
            if (vr_copy(&chain[0], s.tex[0], fbo, look) && vr_copy(&chain[1], s.tex[1], fbo, 0)) { have = 1; fresh++; look = 0; }
            glFlush();
            shown = s;
        }
        XrCompositionLayerProjectionView pv[2];
        XrCompositionLayerProjection world = { XR_TYPE_COMPOSITION_LAYER_PROJECTION, NULL, 0, vr.space, 2, pv };
        XrCompositionLayerQuad quad[2];
        const XrCompositionLayerBaseHeader *layers[3];
        uint32_t count = 0;
        /* the room goes where the head is now */
        XrCompositionLayerProjectionView rv[2];
        XrCompositionLayerProjection around = { XR_TYPE_COMPOSITION_LAYER_PROJECTION, NULL, 0, vr.space, 2, rv };
        if (!room) { room = vr_paint_room(&chain[2], fbo[1]); glFlush(); }
        XrViewLocateInfo li = { XR_TYPE_VIEW_LOCATE_INFO, NULL, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, fs.predictedDisplayTime, vr.space };
        XrViewState vs = { XR_TYPE_VIEW_STATE };
        XrView here[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
        uint32_t nv = 0;
        int around_ok = room && XR_SUCCEEDED(p_xrLocateViews(vr.session, &li, &vs, 2, &nv, here)) && nv == 2 &&
                        (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT);
        {
            const XrQuaternionf *q = &here[0].pose.orientation;
            float full[4] = { q->x, q->y, q->z, q->w }, y[4];
            vr_yaw_only(full, y);
            const float right[2] = { 1 - 2 * y[1] * y[1], -2 * y[1] * y[3] };       /* x and z */
            vh_poll(fs.predictedDisplayTime, right);
        }
        for (int e = 0; e < 2; e++) {
            XrSwapchainSubImage im = { chain[2].chain, { { 0, 0 }, { chain[2].w, chain[2].h } }, 0 };
            memset(&rv[e], 0, sizeof rv[e]);
            rv[e].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
            rv[e].pose = here[e].pose; rv[e].fov = here[e].fov; rv[e].subImage = im;
        }
        for (int e = 0; e < 2; e++) {
            XrSwapchainSubImage im = { chain[e].chain, { { 0, 0 }, { chain[e].w, chain[e].h } }, 0 };
            memset(&pv[e], 0, sizeof pv[e]); memset(&quad[e], 0, sizeof quad[e]);
            pv[e].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
            pv[e].pose = shown.pose[e]; pv[e].fov = shown.fov[e]; pv[e].subImage = im;
            quad[e].type = XR_TYPE_COMPOSITION_LAYER_QUAD;
            quad[e].space = vr.space; quad[e].eyeVisibility = e ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
            quad[e].subImage = im; quad[e].pose = shown.screen;
            quad[e].size.width = 3.6f; quad[e].size.height = 3.6f * vr.eh / vr.ew;
        }
        if (!fs.shouldRender) hidden++;
        if (fs.shouldRender && around_ok && !(have && shown.kind == VR_WORLD)) layers[count++] = (XrCompositionLayerBaseHeader *)&around;
        if (have && fs.shouldRender) {
            if (shown.kind == VR_WORLD) layers[count++] = (XrCompositionLayerBaseHeader *)&world;
            else { layers[count++] = (XrCompositionLayerBaseHeader *)&quad[0]; layers[count++] = (XrCompositionLayerBaseHeader *)&quad[1]; }
        }
        XrFrameEndInfo ei = { XR_TYPE_FRAME_END_INFO, NULL, fs.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, count, count ? layers : NULL };
        r = p_xrEndFrame(vr.session, &ei);
        if (XR_FAILED(r)) { static int told; if (told++ < 5) vr_fail("xrEndFrame", r); }
        frames++;
        DWORD now = GetTickCount();
        if (now - mark >= 10000) {
            VR_LOG("headset %.1f Hz (%u hidden), new pictures %.1f a second, %s; head %.2f %.2f %.2f turned %.0f, screen %.2f %.2f %.2f\n",
                   frames * 1000.0 / (now - mark), hidden, fresh * 1000.0 / (now - mark), shown.kind == VR_WORLD ? "world" : "screen",
                   here[0].pose.position.x, here[0].pose.position.y, here[0].pose.position.z,
                   114.59f * atan2f(here[0].pose.orientation.y, here[0].pose.orientation.w),
                   shown.screen.position.x, shown.screen.position.y, shown.screen.position.z);
            frames = fresh = hidden = 0; mark = now; look = 1;
        }
    }
done:
    InterlockedExchange(&vr.running, 0);
    glFinish();
    if (vr.quit) {
        p_xrDestroySession(vr.session);
        p_xrDestroyInstance(vr.instance);
    }
    wglMakeCurrent(NULL, NULL);
    return 0;
}

static void vr_end(void)
{
    if (!vr.thread) return;
    InterlockedExchange(&vr.quit, 1);
    DWORD r = WaitForSingleObject(vr.thread, 2500);
    VR_LOG("%s\n", r == WAIT_OBJECT_0 ? "headset closed" : "the headset did not close in time");
}

/* ---- the game's side ---- */
/* Once the game's GL context is current on its own thread. */
static void vr_begin(int ew, int eh)
{
    if (!vr.wanted || vr.tried) return;
    vr.tried = 1;
    vr.ew = ew; vr.eh = eh;
    HDC main_dc = wglGetCurrentDC(); HGLRC main_gl = wglGetCurrentContext();
    if (!main_dc || !main_gl) { VR_LOG("no GL context to share\n"); return; }
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    wc.style = CS_OWNDC; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"OutRun2VR";
    RegisterClassW(&wc);
    vr.window = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 16, 16, NULL, NULL, wc.hInstance, NULL);
    vr.dc = vr.window ? GetDC(vr.window) : NULL;
    int pf = GetPixelFormat(main_dc);
    PIXELFORMATDESCRIPTOR pd; memset(&pd, 0, sizeof pd);
    if (!vr.dc || !DescribePixelFormat(main_dc, pf, sizeof pd, &pd) || !SetPixelFormat(vr.dc, pf, &pd)) { VR_LOG("no window for the headset's context (%lu)\n", GetLastError()); return; }
    typedef HGLRC (WINAPI *CreateFn)(HDC, HGLRC, const int *);
    CreateFn create = (CreateFn)(void *)wglGetProcAddress("wglCreateContextAttribsARB");
    static const int attribs[] = { 0 };
    vr.gl = create ? create(vr.dc, main_gl, attribs) : NULL;
    if (!vr.gl) { VR_LOG("no shared GL context (%lu)\n", GetLastError()); return; }
    InitializeCriticalSection(&vr.lock);
    GLint fb = 0, tex = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb); glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    for (int i = 0; i < VR_SLOTS; i++) for (int e = 0; e < 2; e++) {
        VrSlot *s = &vr.slot[i];
        glGenTextures(1, &s->tex[e]); glBindTexture(GL_TEXTURE_2D, s->tex[e]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ew, eh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenFramebuffers(1, &s->fbo[e]); glBindFramebuffer(GL_FRAMEBUFFER, s->fbo[e]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex[e], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb); glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    glFinish();
    vr.thread = CreateThread(NULL, 0, vr_thread, NULL, 0, NULL);
    if (vr.thread) SetThreadPriority(vr.thread, THREAD_PRIORITY_ABOVE_NORMAL);
}

static void vr_yaw_only(const float *q, float *out)
{
    float n = sqrtf(q[1] * q[1] + q[3] * q[3]);
    out[0] = out[2] = 0; out[1] = n > 1e-4f ? q[1] / n : 0; out[3] = n > 1e-4f ? q[3] / n : 1;
}

/* Where the eyes will be when this picture is seen. */
static void vr_locate(int world)
{
    vr.located = 0;
    if (!vr.running) return;
    EnterCriticalSection(&vr.lock);
    XrTime at = vr.next + vr.period;
    LeaveCriticalSection(&vr.lock);
    if (at <= 0) return;
    XrViewLocateInfo li = { XR_TYPE_VIEW_LOCATE_INFO, NULL, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, at, vr.space };
    XrViewState vs = { XR_TYPE_VIEW_STATE };
    XrView v[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
    uint32_t n = 0;
    if (XR_FAILED(p_xrLocateViews(vr.session, &li, &vs, 2, &n, v)) || n != 2) return;
    if (!(vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) || !(vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT)) return;
    memcpy(vr.view, v, sizeof v);
    vr.located = vr.seen = 1;
    static int held;
    int home = (GetAsyncKeyState(VK_HOME) & 0x8000) != 0;
    if (home && !held) vr.recentre = 1;
    held = home;
    {   /* The headset is often put on after the game starts, and facing any
         * way: a screen out of sight for a second comes round to the front. */
        static int away;
        const XrQuaternionf *q = &v[0].pose.orientation;
        float full[4] = { q->x, q->y, q->z, q->w }, yaw[4];
        vr_yaw_only(full, yaw);
        float same = fabsf(yaw[1] * vr.origin_q[1] + yaw[3] * vr.origin_q[3]);     /* cosine of half the turn */
        float dx = v[0].pose.position.x - vr.origin_p[0], dy = v[0].pose.position.y - vr.origin_p[1], dz = v[0].pose.position.z - vr.origin_p[2];
        away = !world && (same < 0.93f || fabsf(dy) > 0.35f || dx * dx + dz * dz > 0.6f) ? away + 1 : 0;
        if (away > 50) { away = 0; vr.recentre = 1; }
    }
    if (vr.recentre) {
        vr.recentre = 0;
        const XrQuaternionf *q = &v[0].pose.orientation;
        float full[4] = { q->x, q->y, q->z, q->w };
        vr_yaw_only(full, vr.origin_q);
        vr.origin_p[0] = (v[0].pose.position.x + v[1].pose.position.x) / 2;
        vr.origin_p[1] = (v[0].pose.position.y + v[1].pose.position.y) / 2;
        vr.origin_p[2] = (v[0].pose.position.z + v[1].pose.position.z) / 2;
        VR_LOG("recentred at %.2f %.2f %.2f\n", vr.origin_p[0], vr.origin_p[1], vr.origin_p[2]);
    }
}

/* a = conj(o) * q: the pose q seen from the origin's turn */
static void vr_quat_from(const float *o, const float *q, float *a)
{
    const float x = -o[0], y = -o[1], z = -o[2], w = o[3];
    a[0] = w * q[0] + x * q[3] + y * q[2] - z * q[1];
    a[1] = w * q[1] - x * q[2] + y * q[3] + z * q[0];
    a[2] = w * q[2] + x * q[1] - y * q[0] + z * q[3];
    a[3] = w * q[3] - x * q[0] - y * q[1] - z * q[2];
}

/* The recentred space to an eye, column-major, and its frustum's tangents. */
static void vr_eye(int e, float scale, int turn_only, float view[16], float tans[4])
{
    const XrPosef *p = &vr.view[e].pose;
    float q[4] = { p->orientation.x, p->orientation.y, p->orientation.z, p->orientation.w }, rel[4];
    float d[3] = { p->position.x - vr.origin_p[0], p->position.y - vr.origin_p[1], p->position.z - vr.origin_p[2] }, pos[3];
    float back[4] = { -vr.origin_q[0], -vr.origin_q[1], -vr.origin_q[2], vr.origin_q[3] };
    vr_quat_from(vr.origin_q, q, rel);
    lg_stereo_rotate(back, d, pos);
    if (turn_only) pos[0] = pos[1] = pos[2] = 0;
    lg_stereo_pose_view(rel, pos, scale, view);
    tans[0] = tanf(-vr.view[e].fov.angleLeft); tans[1] = tanf(vr.view[e].fov.angleRight);
    tans[2] = tanf(-vr.view[e].fov.angleDown); tans[3] = tanf(vr.view[e].fov.angleUp);
}

/* The port's own edge smoothing, which otherwise only reaches the window. */
static GLuint vr_smoother(void)
{
    static GLuint p; static int tried;
    if (tried) return p;
    tried = 1;
    const char *src[2] = {
        "#version 120\nvarying vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*.5+.5;}",
        "#version 120\nuniform sampler2D img;uniform vec2 px;varying vec2 uv;"
        "float lum(vec2 v){return dot(texture2D(img,v).rgb,vec3(.299,.587,.114));}"
        "void main(){vec4 c=texture2D(img,uv);float m=dot(c.rgb,vec3(.299,.587,.114));"
        "float a=lum(uv-px),b=lum(uv+vec2(px.x,-px.y)),d=lum(uv+vec2(-px.x,px.y)),e=lum(uv+px);"
        "float lo=min(m,min(min(a,b),min(d,e))),hi=max(m,max(max(a,b),max(d,e)));"
        "if(hi-lo<max(.04,hi*.12)){gl_FragColor=c;return;}"
        "vec2 dir=vec2(d+e-a-b,a+d-b-e);float r=max((a+b+d+e)*.03125,.0078125);"
        "dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+r),vec2(-8.),vec2(8.))*px;"
        "vec3 i=.5*(texture2D(img,uv-dir/6.).rgb+texture2D(img,uv+dir/6.).rgb);"
        "vec3 o=.5*i+.25*(texture2D(img,uv-.5*dir).rgb+texture2D(img,uv+.5*dir).rgb);"
        "float y=dot(o,vec3(.299,.587,.114));gl_FragColor=vec4((y<lo||y>hi)?i:o,1.);}" };
    GLuint made = glCreateProgram(); GLint ok = 1;
    for (int i = 0; i < 2 && ok; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &src[i], NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        glAttachShader(made, s); glDeleteShader(s);
    }
    if (ok) { glLinkProgram(made); glGetProgramiv(made, GL_LINK_STATUS, &ok); }
    if (ok) p = made; else { glDeleteProgram(made); VR_LOG("no edge smoothing: the shader did not build\n"); }
    return p;
}

static void vr_smooth(const GLuint tex[2], const GLuint to[2])
{
    GLuint p = vr_smoother();
    GLint old = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &old);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST); glDisable(GL_COLOR_LOGIC_OP); glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_VERTEX_PROGRAM_ARB); glDisable(GL_FRAGMENT_PROGRAM_ARB);
    glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "img"), 0);
    glUniform2f(glGetUniformLocation(p, "px"), 1.0f / vr.ew, 1.0f / vr.eh);
    glActiveTexture(GL_TEXTURE0);
    glViewport(0, 0, vr.ew, vr.eh);
    for (int e = 0; e < 2; e++) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to[e]);
        glBindTexture(GL_TEXTURE_2D, tex[e]);
        glBegin(GL_QUADS); glVertex2f(-1, -1); glVertex2f(1, -1); glVertex2f(1, 1); glVertex2f(-1, 1); glEnd();
    }
    glUseProgram((GLuint)old);
    glPopAttrib();
}

/* Hands a finished pair over: the two framebuffers, w x h, and their textures
 * when their edges are to be smoothed on the way. */
static void vr_publish(const GLuint from[2], const GLuint tex[2], int w, int h, int kind)
{
    if (!vr.running || !vr.seen) return;
    int k = -1;
    EnterCriticalSection(&vr.lock);
    unsigned newest = vr.ids;
    for (int i = 0; i < VR_SLOTS; i++) {
        unsigned id = vr.slot[i].id;
        if (id && (id == newest || id == vr.reading)) continue;
        if (k < 0 || id < vr.slot[k].id) k = i;
    }
    VrSlot *s = &vr.slot[k];
    s->id = 0;
    if (s->done) { glDeleteSync(s->done); s->done = NULL; }
    LeaveCriticalSection(&vr.lock);
    GLint rd = 0, dr = 0, buf = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rd); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dr);
    glPushAttrib(GL_SCISSOR_BIT | GL_COLOR_BUFFER_BIT | GL_PIXEL_MODE_BIT);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    int smooth = tex && w == vr.ew && h == vr.eh && vr_smoother();
    if (smooth) vr_smooth(tex, s->fbo);
    else for (int e = 0; e < 2; e++) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, from[e]);
        glGetIntegerv(GL_READ_BUFFER, &buf);
        glReadBuffer(from[e] ? GL_COLOR_ATTACHMENT0 : GL_BACK);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s->fbo[e]);
        glBlitFramebuffer(0, 0, w, h, 0, 0, vr.ew, vr.eh, GL_COLOR_BUFFER_BIT, w == vr.ew && h == vr.eh ? GL_NEAREST : GL_LINEAR);
        glReadBuffer((GLenum)buf);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)rd); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)dr);
    glPopAttrib();
    GLsync done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    const float ahead[3] = { 0, 0, -2.8f }; float at[3];
    lg_stereo_rotate(vr.origin_q, ahead, at);
    EnterCriticalSection(&vr.lock);
    s->kind = kind;
    for (int e = 0; e < 2; e++) { s->pose[e] = vr.view[e].pose; s->fov[e] = vr.view[e].fov; }
    s->screen.orientation.x = vr.origin_q[0]; s->screen.orientation.y = vr.origin_q[1];
    s->screen.orientation.z = vr.origin_q[2]; s->screen.orientation.w = vr.origin_q[3];
    s->screen.position.x = vr.origin_p[0] + at[0]; s->screen.position.y = vr.origin_p[1] + at[1]; s->screen.position.z = vr.origin_p[2] + at[2];
    s->done = done;
    s->id = ++vr.ids;
    LeaveCriticalSection(&vr.lock);
}
