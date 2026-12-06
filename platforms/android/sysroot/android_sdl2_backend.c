#define _GNU_SOURCE
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <jni.h>
#include <android/native_window_jni.h>
#include <aaudio/AAudio.h>

/* libc compatibility shims */
extern int *__errno(void);
int *__errno_location(void) { return __errno(); }
long __isoc23_strtol(const char *nptr, char **endptr, int base) { return strtol(nptr, endptr, base); }

#define MAX_BUF_W 1920
#define MAX_BUF_H 1280
#define MAX_SRC_H 512

static char g_android_data_dir[512] = "/data/data/com.demoteam.hgengine/files";
static JavaVM   *g_jvm            = NULL;
static jclass    g_sdl_cls        = NULL;
static jmethodID g_mid_vibrate    = NULL;
static jmethodID g_mid_textinput  = NULL;
static jmethodID g_mid_openpicker = NULL;
static jmethodID g_mid_openfolder = NULL;
static jmethodID g_mid_clearstage = NULL;
static pthread_mutex_t g_win_mutex = PTHREAD_MUTEX_INITIALIZER;
static ANativeWindow  *g_native_win = NULL;
static int             g_view_w = 1280;
static int             g_view_h = 800;
static int             g_buf_w  = 1280;
static int             g_buf_h  = 800;

static uint32_t *g_canvas_fb   = NULL; /* MAX_BUF_W * MAX_BUF_H ABGR8888 */
static uint32_t *g_row_scratch = NULL; /* MAX_SRC_H * MAX_BUF_W ABGR8888 */
static int       g_logical_w   = 0;
static int       g_logical_h   = 0;
static Uint8     g_draw_r = 0, g_draw_g = 0, g_draw_b = 0, g_draw_a = 255;

#define MAX_EV_QUEUE 1024
static SDL_Event g_ev_queue[MAX_EV_QUEUE];
static int       g_ev_head = 0;
static int       g_ev_tail = 0;
static pthread_mutex_t g_ev_mutex = PTHREAD_MUTEX_INITIALIZER;
static Uint8     g_key_state[SDL_NUM_SCANCODES];

struct SDL_Texture {
    int       w;
    int       h;
    uint32_t *pixels;
};

static void compute_native_buf_size(int vw, int vh, int *out_bw, int *out_bh) {
    if (vw <= 0 || vh <= 0) {
        *out_bw = 1280;
        *out_bh = 800;
        return;
    }
    int bw = vw;
    int bh = vh;
    if (bw > MAX_BUF_W) {
        bh = (bh * MAX_BUF_W + bw / 2) / bw;
        bw = MAX_BUF_W;
    }
    if (bh > MAX_BUF_H) {
        bw = (bw * MAX_BUF_H + bh / 2) / bh;
        bh = MAX_BUF_H;
    }
    bw = (bw + 1) & ~1;
    bh = (bh + 1) & ~1;
    if (bw < 640) bw = 640;
    if (bh < 512) bh = 512;
    if (bw > MAX_BUF_W) bw = MAX_BUF_W;
    if (bh > MAX_BUF_H) bh = MAX_BUF_H;
    *out_bw = bw;
    *out_bh = bh;
}

static void compute_5_4_viewport(int cw, int ch, int *out_x, int *out_y, int *out_w, int *out_h) {
    if (cw <= 0) cw = 640;
    if (ch <= 0) ch = 512;
    if ((int64_t)cw * 512 >= (int64_t)ch * 640) {
        int vw = (int)(((int64_t)ch * 640 + 256) / 512);
        *out_x = (cw - vw) / 2;
        *out_y = 0;
        *out_w = (vw > 0) ? vw : 1;
        *out_h = ch;
    } else {
        int vh = (int)(((int64_t)cw * 512 + 320) / 640);
        *out_x = 0;
        *out_y = (ch - vh) / 2;
        *out_w = cw;
        *out_h = (vh > 0) ? vh : 1;
    }
}

static inline uint32_t argb_to_abgr(uint32_t argb) {
    uint32_t r = (argb >> 16) & 0xFFU;
    uint32_t g = (argb >> 8)  & 0xFFU;
    uint32_t b =  argb        & 0xFFU;
    return 0xFF000000U | (b << 16) | (g << 8) | r;
}

static inline uint32_t blend_px_256(uint32_t p0, uint32_t p1, uint32_t w) {
    uint32_t iw = 256U - w;
    uint32_t rb = (((p0 & 0x00FF00FFU) * iw + (p1 & 0x00FF00FFU) * w) >> 8) & 0x00FF00FFU;
    uint32_t g  = (((p0 & 0x0000FF00U) * iw + (p1 & 0x0000FF00U) * w) >> 8) & 0x0000FF00U;
    return 0xFF000000U | rb | g;
}

static void map_android_key_to_sdl(int keyCode, SDL_Keycode *out_sym, SDL_Scancode *out_sc) {
    *out_sym = SDLK_UNKNOWN;
    *out_sc  = SDL_SCANCODE_UNKNOWN;
    if (keyCode >= 29 && keyCode <= 54) { /* KEYCODE_A .. KEYCODE_Z */
        *out_sym = (SDL_Keycode)(SDLK_a + (keyCode - 29));
        *out_sc  = (SDL_Scancode)(SDL_SCANCODE_A + (keyCode - 29));
        return;
    }
    if (keyCode >= 7 && keyCode <= 16) { /* KEYCODE_0 .. KEYCODE_9 */
        int d = keyCode - 7;
        *out_sym = (SDL_Keycode)(SDLK_0 + d);
        *out_sc  = (d == 0) ? SDL_SCANCODE_0 : (SDL_Scancode)(SDL_SCANCODE_1 + (d - 1));
        return;
    }
    if (keyCode >= 131 && keyCode <= 142) { /* KEYCODE_F1 .. KEYCODE_F12 */
        *out_sym = (SDL_Keycode)(SDLK_F1 + (keyCode - 131));
        *out_sc  = (SDL_Scancode)(SDL_SCANCODE_F1 + (keyCode - 131));
        return;
    }
    if (keyCode >= 144 && keyCode <= 153) { /* KEYCODE_NUMPAD_0 .. KEYCODE_NUMPAD_9 */
        int d = keyCode - 144;
        static const SDL_Keycode kp_syms[10] = {
            SDLK_KP_0, SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_4,
            SDLK_KP_5, SDLK_KP_6, SDLK_KP_7, SDLK_KP_8, SDLK_KP_9
        };
        static const SDL_Scancode kp_scs[10] = {
            SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4,
            SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9
        };
        *out_sym = kp_syms[d];
        *out_sc  = kp_scs[d];
        return;
    }
    switch (keyCode) {
        case 4:   /* KEYCODE_BACK */
        case 111: /* KEYCODE_ESCAPE */
            *out_sym = SDLK_ESCAPE;    *out_sc = SDL_SCANCODE_ESCAPE;    break;
        case 19:  *out_sym = SDLK_UP;        *out_sc = SDL_SCANCODE_UP;        break;
        case 20:  *out_sym = SDLK_DOWN;      *out_sc = SDL_SCANCODE_DOWN;      break;
        case 21:  *out_sym = SDLK_LEFT;      *out_sc = SDL_SCANCODE_LEFT;      break;
        case 22:  *out_sym = SDLK_RIGHT;     *out_sc = SDL_SCANCODE_RIGHT;     break;
        case 23:  /* KEYCODE_DPAD_CENTER */
        case 66:  /* KEYCODE_ENTER */
            *out_sym = SDLK_RETURN;    *out_sc = SDL_SCANCODE_RETURN;    break;
        case 61:  *out_sym = SDLK_TAB;       *out_sc = SDL_SCANCODE_TAB;       break;
        case 62:  *out_sym = SDLK_SPACE;     *out_sc = SDL_SCANCODE_SPACE;     break;
        case 67:  *out_sym = SDLK_BACKSPACE; *out_sc = SDL_SCANCODE_BACKSPACE; break;
        case 59:  *out_sym = SDLK_LSHIFT;    *out_sc = SDL_SCANCODE_LSHIFT;    break;
        case 60:  *out_sym = SDLK_RSHIFT;    *out_sc = SDL_SCANCODE_RSHIFT;    break;
        case 57:  *out_sym = SDLK_LALT;      *out_sc = SDL_SCANCODE_LALT;      break;
        case 58:  *out_sym = SDLK_RALT;      *out_sc = SDL_SCANCODE_RALT;      break;
        case 113: *out_sym = SDLK_LCTRL;     *out_sc = SDL_SCANCODE_LCTRL;     break;
        case 114: *out_sym = SDLK_RCTRL;     *out_sc = SDL_SCANCODE_RCTRL;     break;
        case 55:  *out_sym = SDLK_COMMA;     *out_sc = SDL_SCANCODE_COMMA;     break;
        case 56:  *out_sym = SDLK_PERIOD;    *out_sc = SDL_SCANCODE_PERIOD;    break;
        case 69:  *out_sym = SDLK_MINUS;     *out_sc = SDL_SCANCODE_MINUS;     break;
        case 70:  *out_sym = SDLK_EQUALS;    *out_sc = SDL_SCANCODE_EQUALS;    break;
        case 71:  *out_sym = SDLK_LEFTBRACKET;  *out_sc = SDL_SCANCODE_LEFTBRACKET;  break;
        case 72:  *out_sym = SDLK_RIGHTBRACKET; *out_sc = SDL_SCANCODE_RIGHTBRACKET; break;
        case 73:  *out_sym = SDLK_BACKSLASH; *out_sc = SDL_SCANCODE_BACKSLASH; break;
        case 74:  *out_sym = SDLK_SEMICOLON; *out_sc = SDL_SCANCODE_SEMICOLON; break;
        case 75:  *out_sym = SDLK_QUOTE;     *out_sc = SDL_SCANCODE_APOSTROPHE;break;
        case 76:  *out_sym = SDLK_SLASH;     *out_sc = SDL_SCANCODE_SLASH;     break;
        case 154: *out_sym = SDLK_KP_DIVIDE;   *out_sc = SDL_SCANCODE_KP_DIVIDE;   break;
        case 155: *out_sym = SDLK_KP_MULTIPLY; *out_sc = SDL_SCANCODE_KP_MULTIPLY; break;
        case 156: *out_sym = SDLK_KP_MINUS;    *out_sc = SDL_SCANCODE_KP_MINUS;    break;
        case 157: *out_sym = SDLK_KP_PLUS;     *out_sc = SDL_SCANCODE_KP_PLUS;     break;
        case 158: *out_sym = SDLK_KP_PERIOD;   *out_sc = SDL_SCANCODE_KP_PERIOD;   break;
        case 160: *out_sym = SDLK_KP_ENTER;    *out_sc = SDL_SCANCODE_KP_ENTER;    break;
        default: break;
    }
}

#undef main
extern int main(int argc, char **argv);

__attribute__((visibility("default")))
int SDL_main(int argc, char **argv) {
    return main(argc, argv);
}

__attribute__((visibility("default")))
jint Java_org_libsdl_app_SDLActivity_nativeInit(JNIEnv *env, jclass cls, jstring jpath) {
    if (env && *env) {
        (*env)->GetJavaVM(env, &g_jvm);
        if (cls && !g_sdl_cls) {
            g_sdl_cls = (jclass)(*env)->NewGlobalRef(env, cls);
            if (g_sdl_cls) {
                g_mid_vibrate    = (*env)->GetStaticMethodID(env, g_sdl_cls, "vibrateGamepad", "(III)V");
                g_mid_textinput  = (*env)->GetStaticMethodID(env, g_sdl_cls, "setTextInputActive", "(I)V");
                g_mid_openpicker = (*env)->GetStaticMethodID(env, g_sdl_cls, "openDocumentPicker", "()V");
                g_mid_openfolder = (*env)->GetStaticMethodID(env, g_sdl_cls, "openFolderPicker", "()V");
                g_mid_clearstage = (*env)->GetStaticMethodID(env, g_sdl_cls, "clearStagingCache", "()V");
            }
        }
        if (jpath) {
            const char *utf = (*env)->GetStringUTFChars(env, jpath, NULL);
            if (utf) {
                snprintf(g_android_data_dir, sizeof(g_android_data_dir), "%s", utf);
                (*env)->ReleaseStringUTFChars(env, jpath, utf);
            }
        }
    }
    chdir(g_android_data_dir);
    char *argv[2] = { "hg_engine", NULL };
    return main(1, argv);
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeSetSurface(JNIEnv *env, jclass cls, jobject surface, jint w, jint h) {
    (void)cls;
    pthread_mutex_lock(&g_win_mutex);
    if (!surface) {
        if (g_native_win) {
            ANativeWindow_release(g_native_win);
            g_native_win = NULL;
        }
        pthread_mutex_unlock(&g_win_mutex);
        return;
    }

    int nw = (w > 0) ? (int)w : g_view_w;
    int nh = (h > 0) ? (int)h : g_view_h;
    if (nw <= 0) nw = 1280;
    if (nh <= 0) nh = 800;

    if (g_native_win && nw == g_view_w && nh == g_view_h) {
        pthread_mutex_unlock(&g_win_mutex);
        return;
    }

    if (g_native_win) {
        ANativeWindow_release(g_native_win);
        g_native_win = NULL;
    }
    g_native_win = ANativeWindow_fromSurface(env, surface);
    if (g_native_win) {
        g_view_w = nw;
        g_view_h = nh;
        compute_native_buf_size(g_view_w, g_view_h, &g_buf_w, &g_buf_h);
        ANativeWindow_setBuffersGeometry(g_native_win, g_buf_w, g_buf_h, WINDOW_FORMAT_RGBA_8888);
        if (g_canvas_fb) {
            ANativeWindow_Buffer buf;
            if (ANativeWindow_lock(g_native_win, &buf, NULL) == 0 && buf.bits) {
                uint32_t *dst = (uint32_t *)buf.bits;
                int cw = (buf.width < g_buf_w) ? buf.width : g_buf_w;
                int ch = (buf.height < g_buf_h) ? buf.height : g_buf_h;
                for (int y = 0; y < ch; y++) {
                    memcpy(dst + (size_t)y * buf.stride, g_canvas_fb + (size_t)y * g_buf_w, (size_t)cw * sizeof(uint32_t));
                }
                ANativeWindow_unlockAndPost(g_native_win);
            }
        }
    }
    pthread_mutex_unlock(&g_win_mutex);
}

bool hg_android_has_surface(void) {
    pthread_mutex_lock(&g_win_mutex);
    bool has = (g_native_win != NULL);
    pthread_mutex_unlock(&g_win_mutex);
    return has;
}

/* kind: 0 = motion, 1 = button down, 2 = button up, 3 = wheel */
__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnMouse(JNIEnv *env, jclass cls, jint kind, jint sdlButton,
                                                    jfloat x, jfloat y, jfloat vw, jfloat vh, jint wheelY, jint isMouse) {
    (void)env; (void)cls;
    if (vw <= 0.0f) vw = (float)((g_view_w > 0) ? g_view_w : 1280);
    if (vh <= 0.0f) vh = (float)((g_view_h > 0) ? g_view_h : 800);

    int lx = 0, ly = 0;
    if (g_logical_w <= 0 || g_logical_h <= 0) {
        int rw = (g_view_w > 0) ? g_view_w : 1280;
        int rh = (g_view_h > 0) ? g_view_h : 800;
        lx = (int)(x * (float)rw / vw);
        ly = (int)(y * (float)rh / vh);
        if (lx < 0) lx = 0; else if (lx >= rw) lx = rw - 1;
        if (ly < 0) ly = 0; else if (ly >= rh) ly = rh - 1;
    } else {
        int vx = 0, vy = 0, vpw = (int)vw, vph = (int)vh;
        compute_5_4_viewport((int)vw, (int)vh, &vx, &vy, &vpw, &vph);
        lx = (((int)x - vx) * 640) / vpw;
        ly = (((int)y - vy) * 512) / vph;
        if (lx < 0) lx = 0; else if (lx > 639) lx = 639;
        if (ly < 0) ly = 0; else if (ly > 511) ly = 511;
    }

    Uint32 which_id = isMouse ? 0U : SDL_TOUCH_MOUSEID;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    if (kind == 0) {
        ev.type = SDL_MOUSEMOTION;
        ev.motion.which = which_id;
        ev.motion.x = lx;
        ev.motion.y = ly;
        SDL_PushEvent(&ev);
    } else if (kind == 1 || kind == 2) {
        bool down = (kind == 1);
        ev.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        ev.button.which  = which_id;
        ev.button.button = (Uint8)((sdlButton >= 1 && sdlButton <= 3) ? sdlButton : SDL_BUTTON_LEFT);
        ev.button.state  = down ? SDL_PRESSED : SDL_RELEASED;
        ev.button.x = lx;
        ev.button.y = ly;
        SDL_PushEvent(&ev);
    } else if (kind == 3 && wheelY != 0) {
        ev.type = SDL_MOUSEWHEEL;
        ev.wheel.y = (int)wheelY;
        SDL_PushEvent(&ev);
    }
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnKey(JNIEnv *env, jclass cls, jint action, jint keyCode, jint repeatCount, jint unicodeChar) {
    (void)env; (void)cls;
    if (action != 0 && action != 1) return;

    bool down = (action == 0);
    SDL_Keycode sym = SDLK_UNKNOWN;
    SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
    map_android_key_to_sdl((int)keyCode, &sym, &sc);

    bool is_repeat = down && (repeatCount > 0);
    if (sym != SDLK_UNKNOWN) {
        bool was_down = (sc != SDL_SCANCODE_UNKNOWN && sc < SDL_NUM_SCANCODES && g_key_state[sc] != 0);
        is_repeat = down && (repeatCount > 0 || was_down);

        if (sc != SDL_SCANCODE_UNKNOWN && sc < SDL_NUM_SCANCODES) {
            g_key_state[sc] = down ? 1 : 0;
        }

        Uint16 mod = 0;
        if (g_key_state[SDL_SCANCODE_LSHIFT] || g_key_state[SDL_SCANCODE_RSHIFT]) mod |= KMOD_SHIFT;
        if (g_key_state[SDL_SCANCODE_LCTRL]  || g_key_state[SDL_SCANCODE_RCTRL])  mod |= KMOD_CTRL;
        if (g_key_state[SDL_SCANCODE_LALT]   || g_key_state[SDL_SCANCODE_RALT])   mod |= KMOD_ALT;

        SDL_Event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        ev.key.state  = down ? SDL_PRESSED : SDL_RELEASED;
        ev.key.repeat = is_repeat ? 1 : 0;
        ev.key.keysym.sym      = sym;
        ev.key.keysym.scancode = sc;
        ev.key.keysym.mod      = mod;
        SDL_PushEvent(&ev);
    }

    if (down && !is_repeat && unicodeChar >= 32 && unicodeChar < 127) {
        SDL_Event tev;
        memset(&tev, 0, sizeof(tev));
        tev.type = SDL_TEXTINPUT;
        tev.text.text[0] = (char)unicodeChar;
        tev.text.text[1] = '\0';
        SDL_PushEvent(&tev);
    }
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnText(JNIEnv *env, jclass cls, jstring jtext) {
    (void)cls;
    if (!env || !jtext) return;
    const char *utf = (*env)->GetStringUTFChars(env, jtext, NULL);
    if (!utf) return;
    for (size_t i = 0; utf[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)utf[i];
        if (ch >= 32 && ch < 127) {
            SDL_Event tev;
            memset(&tev, 0, sizeof(tev));
            tev.type = SDL_TEXTINPUT;
            tev.text.text[0] = (char)ch;
            tev.text.text[1] = '\0';
            SDL_PushEvent(&tev);
        }
    }
    (*env)->ReleaseStringUTFChars(env, jtext, utf);
}

/* SDL2 Core & Path API */
static void ensure_android_buffers(void) {
    if (!g_canvas_fb)   g_canvas_fb   = (uint32_t *)calloc((size_t)MAX_BUF_W * MAX_BUF_H, sizeof(uint32_t));
    if (!g_row_scratch) g_row_scratch = (uint32_t *)calloc((size_t)MAX_SRC_H * MAX_BUF_W, sizeof(uint32_t));
}

int SDL_Init(Uint32 flags) {
    (void)flags;
    ensure_android_buffers();
    return 0;
}
int SDL_InitSubSystem(Uint32 flags) { (void)flags; return 0; }
Uint32 SDL_WasInit(Uint32 flags) { return flags; }
void SDL_Quit(void) {}
const char *SDL_GetError(void) { return ""; }

char *SDL_GetBasePath(void) {
    size_t len = strlen(g_android_data_dir);
    char *p = (char *)malloc(len + 2);
    if (p) snprintf(p, len + 2, "%s/", g_android_data_dir);
    return p;
}
void SDL_free(void *mem) { free(mem); }
Uint8 SDL_EventState(Uint32 type, int state) { (void)type; (void)state; return 1; }

/* SDL2 High-Precision & Millisecond Timing API */
Uint64 SDL_GetPerformanceCounter(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (Uint64)ts.tv_sec * 1000000000ULL + (Uint64)ts.tv_nsec;
}
Uint64 SDL_GetPerformanceFrequency(void) {
    return 1000000000ULL;
}
Uint64 SDL_GetTicks64(void) {
    return SDL_GetPerformanceCounter() / 1000000ULL;
}
Uint32 SDL_GetTicks(void) { return (Uint32)SDL_GetTicks64(); }
void SDL_Delay(Uint32 ms) { usleep((useconds_t)ms * 1000U); }

/* SDL2 Window & Renderer API */
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags) {
    (void)title; (void)x; (void)y; (void)w; (void)h; (void)flags;
    return (SDL_Window *)0x1;
}
void SDL_DestroyWindow(SDL_Window *window) { (void)window; }
Uint32 SDL_GetWindowFlags(SDL_Window *window) { (void)window; return SDL_WINDOW_FULLSCREEN_DESKTOP; }
int SDL_SetWindowFullscreen(SDL_Window *window, Uint32 flags) { (void)window; (void)flags; return 0; }
int SDL_ShowCursor(int toggle) { (void)toggle; return 0; }
SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth, int pitch,
                                      Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask) {
    (void)pixels; (void)width; (void)height; (void)depth; (void)pitch;
    (void)Rmask; (void)Gmask; (void)Bmask; (void)Amask;
    return NULL;
}
void SDL_SetWindowIcon(SDL_Window *window, SDL_Surface *icon) { (void)window; (void)icon; }
void SDL_FreeSurface(SDL_Surface *surface) { (void)surface; }

SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, int index, Uint32 flags) {
    (void)window; (void)index; (void)flags;
    ensure_android_buffers();
    return (SDL_Renderer *)0x1;
}
void SDL_DestroyRenderer(SDL_Renderer *renderer) { (void)renderer; }
int SDL_GetRendererInfo(SDL_Renderer *renderer, SDL_RendererInfo *info) {
    (void)renderer;
    if (!info) return -1;
    memset(info, 0, sizeof(*info));
    info->name = "android_native";
    info->flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
    return 0;
}
int SDL_RenderSetLogicalSize(SDL_Renderer *renderer, int w, int h) {
    (void)renderer;
    g_logical_w = w;
    g_logical_h = h;
    return 0;
}
int SDL_GetRendererOutputSize(SDL_Renderer *renderer, int *w, int *h) {
    (void)renderer;
    if (w) *w = (g_view_w > 0) ? g_view_w : 1280;
    if (h) *h = (g_view_h > 0) ? g_view_h : 800;
    return 0;
}
int SDL_SetRenderDrawBlendMode(SDL_Renderer *renderer, SDL_BlendMode blendMode) {
    (void)renderer; (void)blendMode; return 0;
}
int SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    (void)renderer;
    g_draw_r = r; g_draw_g = g; g_draw_b = b; g_draw_a = a;
    return 0;
}
int SDL_RenderClear(SDL_Renderer *renderer) {
    (void)renderer;
    if (!g_canvas_fb) return 0;
    int bw = g_buf_w, bh = g_buf_h;
    uint32_t px = 0xFF000000U | ((uint32_t)g_draw_b << 16) | ((uint32_t)g_draw_g << 8) | (uint32_t)g_draw_r;
    size_t count = (size_t)bw * (size_t)bh;
    for (size_t i = 0; i < count; i++) g_canvas_fb[i] = px;
    return 0;
}

SDL_Texture *SDL_CreateTexture(SDL_Renderer *renderer, Uint32 format, int access, int w, int h) {
    (void)renderer; (void)format; (void)access;
    SDL_Texture *t = (SDL_Texture *)calloc(1, sizeof(SDL_Texture));
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->pixels = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    return t;
}
void SDL_DestroyTexture(SDL_Texture *texture) {
    if (texture) {
        free(texture->pixels);
        free(texture);
    }
}
int SDL_UpdateTexture(SDL_Texture *texture, const SDL_Rect *rect, const void *pixels, int pitch) {
    (void)rect;
    if (!texture || !texture->pixels || !pixels) return -1;
    const uint8_t *src = (const uint8_t *)pixels;
    for (int y = 0; y < texture->h; y++) {
        memcpy(texture->pixels + y * texture->w, src + y * pitch, (size_t)texture->w * sizeof(uint32_t));
    }
    return 0;
}

static void map_dst_to_canvas(const SDL_Rect *dstrect, int bw, int bh,
                              int *out_dx, int *out_dy, int *out_dw, int *out_dh) {
    if (g_logical_w <= 0 || g_logical_h <= 0) {
        if (!dstrect) {
            *out_dx = 0; *out_dy = 0; *out_dw = bw; *out_dh = bh;
        } else {
            int rw = (g_view_w > 0) ? g_view_w : bw;
            int rh = (g_view_h > 0) ? g_view_h : bh;
            *out_dx = (dstrect->x * bw) / rw;
            *out_dy = (dstrect->y * bh) / rh;
            *out_dw = (dstrect->w * bw + rw / 2) / rw;
            *out_dh = (dstrect->h * bh + rh / 2) / rh;
        }
    } else {
        int vx = 0, vy = 0, vw = bw, vh = bh;
        compute_5_4_viewport(bw, bh, &vx, &vy, &vw, &vh);
        if (!dstrect) {
            *out_dx = vx; *out_dy = vy; *out_dw = vw; *out_dh = vh;
        } else {
            *out_dx = vx + (dstrect->x * vw) / 640;
            *out_dy = vy + (dstrect->y * vh) / 512;
            *out_dw = (dstrect->w * vw + 320) / 640;
            *out_dh = (dstrect->h * vh + 256) / 512;
        }
    }
}

/* Single-pass Separable Exact Pixel Box-Overlap Resampler:
 * Crisp unmodified interior texels + smooth 1-physical-pixel anti-aliased boundaries (zero stair-stepping, zero blur) */
int SDL_RenderCopy(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect, const SDL_Rect *dstrect) {
    (void)renderer;
    if (!g_canvas_fb || !g_row_scratch || !texture || !texture->pixels) return -1;
    int bw = g_buf_w, bh = g_buf_h;
    int sx = srcrect ? srcrect->x : 0;
    int sy = srcrect ? srcrect->y : 0;
    int sw = srcrect ? srcrect->w : texture->w;
    int sh = srcrect ? srcrect->h : texture->h;
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx + sw > texture->w) sw = texture->w - sx;
    if (sy + sh > texture->h) sh = texture->h - sy;
    if (sh > MAX_SRC_H) sh = MAX_SRC_H;

    int dx = 0, dy = 0, dw = bw, dh = bh;
    map_dst_to_canvas(dstrect, bw, bh, &dx, &dy, &dw, &dh);
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || dw > MAX_BUF_W) return 0;

    uint16_t x_i0[MAX_BUF_W], x_i1[MAX_BUF_W], x_w[MAX_BUF_W];
    for (int x = 0; x < dw; x++) {
        if (dw > sw) {
            int a  = x * sw;
            int b  = a + sw;
            int i0 = a / dw;
            int i1 = (b - 1) / dw;
            if (i1 >= sw) i1 = sw - 1;
            x_i0[x] = (uint16_t)(sx + i0);
            x_i1[x] = (uint16_t)(sx + i1);
            x_w[x]  = (i0 != i1) ? (uint16_t)(((b - i1 * dw) * 256) / sw) : 0;
        } else {
            int i0 = (x * sw + sw / 2) / dw;
            if (i0 >= sw) i0 = sw - 1;
            x_i0[x] = (uint16_t)(sx + i0);
            x_i1[x] = (uint16_t)(sx + i0);
            x_w[x]  = 0;
        }
    }

    /* Pass 1: Horizontal resample of the sh source rows into g_row_scratch */
    for (int r = 0; r < sh; r++) {
        const uint32_t *srow = texture->pixels + (sy + r) * texture->w;
        uint32_t *trow = g_row_scratch + (size_t)r * MAX_BUF_W;
        for (int x = 0; x < dw; x++) {
            uint32_t p0 = argb_to_abgr(srow[x_i0[x]]);
            uint16_t w  = x_w[x];
            if (w == 0) {
                trow[x] = p0;
            } else {
                uint32_t p1 = argb_to_abgr(srow[x_i1[x]]);
                trow[x] = blend_px_256(p0, p1, w);
            }
        }
    }

    /* Pass 2: Vertical resample into g_canvas_fb */
    int clip_x0 = (dx < 0) ? -dx : 0;
    int clip_x1 = (dx + dw > bw) ? (bw - dx) : dw;
    if (clip_x0 >= clip_x1) return 0;
    size_t copy_bytes = (size_t)(clip_x1 - clip_x0) * sizeof(uint32_t);

    for (int y = 0; y < dh; y++) {
        int out_y = dy + y;
        if (out_y < 0 || out_y >= bh) continue;
        uint32_t *drow = g_canvas_fb + (size_t)out_y * bw + (dx + clip_x0);
        if (dh > sh) {
            int a  = y * sh;
            int b  = a + sh;
            int y0 = a / dh;
            int y1 = (b - 1) / dh;
            if (y1 >= sh) y1 = sh - 1;
            const uint32_t *r0 = g_row_scratch + (size_t)y0 * MAX_BUF_W + clip_x0;
            if (y0 == y1) {
                memcpy(drow, r0, copy_bytes);
            } else {
                uint32_t wy = (uint32_t)(((b - y1 * dh) * 256) / sh);
                const uint32_t *r1 = g_row_scratch + (size_t)y1 * MAX_BUF_W + clip_x0;
                int span = clip_x1 - clip_x0;
                for (int x = 0; x < span; x++) {
                    drow[x] = blend_px_256(r0[x], r1[x], wy);
                }
            }
        } else {
            int y0 = (y * sh + sh / 2) / dh;
            if (y0 >= sh) y0 = sh - 1;
            const uint32_t *r0 = g_row_scratch + (size_t)y0 * MAX_BUF_W + clip_x0;
            memcpy(drow, r0, copy_bytes);
        }
    }
    return 0;
}

int SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_Rect *rect) {
    (void)renderer;
    if (!g_canvas_fb || g_draw_a == 0) return 0;
    int bw = g_buf_w, bh = g_buf_h;
    int x0 = 0, y0 = 0, w = bw, h = bh;
    if (rect) {
        map_dst_to_canvas(rect, bw, bh, &x0, &y0, &w, &h);
    }
    if (x0 < 0) { w += x0; x0 = 0; }
    if (y0 < 0) { h += y0; y0 = 0; }
    if (x0 + w > bw) w = bw - x0;
    if (y0 + h > bh) h = bh - y0;
    if (w <= 0 || h <= 0) return 0;

    uint32_t src_px = 0xFF000000U | ((uint32_t)g_draw_b << 16) | ((uint32_t)g_draw_g << 8) | (uint32_t)g_draw_r;
    if (g_draw_a == 255) {
        for (int y = y0; y < y0 + h; y++) {
            uint32_t *row = g_canvas_fb + (size_t)y * bw;
            for (int x = x0; x < x0 + w; x++) row[x] = src_px;
        }
        return 0;
    }
    uint32_t w_a = ((uint32_t)g_draw_a * 256U) / 255U;
    for (int y = y0; y < y0 + h; y++) {
        uint32_t *row = g_canvas_fb + (size_t)y * bw;
        for (int x = x0; x < x0 + w; x++) {
            row[x] = blend_px_256(row[x], src_px, w_a);
        }
    }
    return 0;
}

void SDL_RenderPresent(SDL_Renderer *renderer) {
    (void)renderer;
    if (!g_canvas_fb) return;
    pthread_mutex_lock(&g_win_mutex);
    if (g_native_win) {
        ANativeWindow_Buffer buf;
        if (ANativeWindow_lock(g_native_win, &buf, NULL) == 0 && buf.bits) {
            uint32_t *dst = (uint32_t *)buf.bits;
            int cw = (buf.width < g_buf_w) ? buf.width : g_buf_w;
            int ch = (buf.height < g_buf_h) ? buf.height : g_buf_h;
            for (int y = 0; y < ch; y++) {
                memcpy(dst + (size_t)y * buf.stride, g_canvas_fb + (size_t)y * g_buf_w, (size_t)cw * sizeof(uint32_t));
            }
            ANativeWindow_unlockAndPost(g_native_win);
        }
    }
    pthread_mutex_unlock(&g_win_mutex);
}

/* SDL2 Event, Keyboard & Controller API (coalescing consecutive mouse motion events) */
int SDL_PushEvent(SDL_Event *event) {
    if (!event) return 0;
    pthread_mutex_lock(&g_ev_mutex);
    if (event->type == SDL_MOUSEMOTION && g_ev_head != g_ev_tail) {
        int prev = (g_ev_head + MAX_EV_QUEUE - 1) % MAX_EV_QUEUE;
        if (g_ev_queue[prev].type == SDL_MOUSEMOTION) {
            g_ev_queue[prev] = *event;
            pthread_mutex_unlock(&g_ev_mutex);
            return 1;
        }
    }
    int next = (g_ev_head + 1) % MAX_EV_QUEUE;
    if (next != g_ev_tail) {
        g_ev_queue[g_ev_head] = *event;
        g_ev_head = next;
    }
    pthread_mutex_unlock(&g_ev_mutex);
    return 1;
}
int SDL_PollEvent(SDL_Event *event) {
    int has = 0;
    pthread_mutex_lock(&g_ev_mutex);
    if (g_ev_tail != g_ev_head) {
        if (event) *event = g_ev_queue[g_ev_tail];
        g_ev_tail = (g_ev_tail + 1) % MAX_EV_QUEUE;
        has = 1;
    }
    pthread_mutex_unlock(&g_ev_mutex);
    return has;
}
const Uint8 *SDL_GetKeyboardState(int *numkeys) {
    if (numkeys) *numkeys = SDL_NUM_SCANCODES;
    return g_key_state;
}
SDL_Scancode SDL_GetScancodeFromKey(SDL_Keycode key) {
    if (key >= SDLK_a && key <= SDLK_z) return (SDL_Scancode)(SDL_SCANCODE_A + (key - SDLK_a));
    if (key >= SDLK_1 && key <= SDLK_9) return (SDL_Scancode)(SDL_SCANCODE_1 + (key - SDLK_1));
    if (key == SDLK_0) return SDL_SCANCODE_0;
    if (key >= SDLK_F1 && key <= SDLK_F12) return (SDL_Scancode)(SDL_SCANCODE_F1 + (key - SDLK_F1));
    switch (key) {
        case SDLK_SPACE:     return SDL_SCANCODE_SPACE;
        case SDLK_RETURN:    return SDL_SCANCODE_RETURN;
        case SDLK_ESCAPE:    return SDL_SCANCODE_ESCAPE;
        case SDLK_TAB:       return SDL_SCANCODE_TAB;
        case SDLK_BACKSPACE: return SDL_SCANCODE_BACKSPACE;
        case SDLK_UP:        return SDL_SCANCODE_UP;
        case SDLK_DOWN:      return SDL_SCANCODE_DOWN;
        case SDLK_LEFT:      return SDL_SCANCODE_LEFT;
        case SDLK_RIGHT:     return SDL_SCANCODE_RIGHT;
        case SDLK_LSHIFT:    return SDL_SCANCODE_LSHIFT;
        case SDLK_RSHIFT:    return SDL_SCANCODE_RSHIFT;
        case SDLK_LCTRL:     return SDL_SCANCODE_LCTRL;
        case SDLK_RCTRL:     return SDL_SCANCODE_RCTRL;
        case SDLK_LALT:      return SDL_SCANCODE_LALT;
        case SDLK_RALT:      return SDL_SCANCODE_RALT;
        case SDLK_COMMA:     return SDL_SCANCODE_COMMA;
        case SDLK_PERIOD:    return SDL_SCANCODE_PERIOD;
        case SDLK_MINUS:     return SDL_SCANCODE_MINUS;
        case SDLK_SLASH:     return SDL_SCANCODE_SLASH;
        case SDLK_SEMICOLON: return SDL_SCANCODE_SEMICOLON;
        case SDLK_QUOTE:     return SDL_SCANCODE_APOSTROPHE;
        case SDLK_KP_0:      return SDL_SCANCODE_KP_0;
        case SDLK_KP_1:      return SDL_SCANCODE_KP_1;
        case SDLK_KP_2:      return SDL_SCANCODE_KP_2;
        case SDLK_KP_3:      return SDL_SCANCODE_KP_3;
        case SDLK_KP_4:      return SDL_SCANCODE_KP_4;
        case SDLK_KP_5:      return SDL_SCANCODE_KP_5;
        case SDLK_KP_6:      return SDL_SCANCODE_KP_6;
        case SDLK_KP_7:      return SDL_SCANCODE_KP_7;
        case SDLK_KP_8:      return SDL_SCANCODE_KP_8;
        case SDLK_KP_9:      return SDL_SCANCODE_KP_9;
        case SDLK_KP_ENTER:  return SDL_SCANCODE_KP_ENTER;
        case SDLK_KP_PLUS:   return SDL_SCANCODE_KP_PLUS;
        case SDLK_KP_MINUS:  return SDL_SCANCODE_KP_MINUS;
        case SDLK_KP_PERIOD: return SDL_SCANCODE_KP_PERIOD;
    }
    return (SDL_Scancode)(key & 0x1FF);
}
const char *SDL_GetKeyName(SDL_Keycode key) {
    static char buf[16];
    if (key >= SDLK_a && key <= SDLK_z) { buf[0] = (char)('A' + (key - SDLK_a)); buf[1] = '\0'; return buf; }
    if (key >= SDLK_0 && key <= SDLK_9) { buf[0] = (char)('0' + (key - SDLK_0)); buf[1] = '\0'; return buf; }
    if (key >= SDLK_F1 && key <= SDLK_F12) { snprintf(buf, sizeof(buf), "F%d", (int)(key - SDLK_F1 + 1)); return buf; }
    switch (key) {
        case SDLK_SPACE:     return "Space";
        case SDLK_RETURN:    return "Return";
        case SDLK_ESCAPE:    return "Escape";
        case SDLK_TAB:       return "Tab";
        case SDLK_BACKSPACE: return "Backspace";
        case SDLK_UP:        return "Up";
        case SDLK_DOWN:      return "Down";
        case SDLK_LEFT:      return "Left";
        case SDLK_RIGHT:     return "Right";
        case SDLK_LSHIFT:    return "Left Shift";
        case SDLK_RSHIFT:    return "Right Shift";
        case SDLK_LCTRL:     return "Left Ctrl";
        case SDLK_RCTRL:     return "Right Ctrl";
        case SDLK_LALT:      return "Left Alt";
        case SDLK_RALT:      return "Right Alt";
        case SDLK_COMMA:     return ",";
        case SDLK_PERIOD:    return ".";
        case SDLK_MINUS:     return "-";
        case SDLK_SLASH:     return "/";
        case SDLK_SEMICOLON: return ";";
        case SDLK_QUOTE:     return "'";
    }
    snprintf(buf, sizeof(buf), "Key%d", (int)key);
    return buf;
}
static void android_set_text_input(int active) {
    if (!g_jvm || !g_sdl_cls || !g_mid_textinput) return;
    JNIEnv *env = NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return;
    (*env)->CallStaticVoidMethod(env, g_sdl_cls, g_mid_textinput, (jint)active);
}
void SDL_StartTextInput(void) { android_set_text_input(1); }
void SDL_StopTextInput(void)  { android_set_text_input(0); }

void hg_android_open_document_picker(void) {
    if (!g_jvm || !g_sdl_cls || !g_mid_openpicker) return;
    JNIEnv *env = NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return;
    (*env)->CallStaticVoidMethod(env, g_sdl_cls, g_mid_openpicker);
}

void hg_android_open_folder_picker(void) {
    if (!g_jvm || !g_sdl_cls || !g_mid_openfolder) return;
    JNIEnv *env = NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return;
    (*env)->CallStaticVoidMethod(env, g_sdl_cls, g_mid_openfolder);
}

void hg_android_clear_staging_cache(void) {
    if (!g_jvm || !g_sdl_cls || !g_mid_clearstage) return;
    JNIEnv *env = NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return;
    (*env)->CallStaticVoidMethod(env, g_sdl_cls, g_mid_clearstage);
}

static pthread_mutex_t g_imp_prog_mutex = PTHREAD_MUTEX_INITIALIZER;
#define IMP_PROG_Q_CAP 16
static struct {
    int  pct;
    char msg[192];
} g_imp_prog_q[IMP_PROG_Q_CAP];
static int  g_imp_prog_head = 0;
static int  g_imp_prog_tail = 0;
static bool g_imp_staged_dirty = false;
static char g_imp_staged_dir[512] = "";

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnImportProgress(JNIEnv *env, jclass cls, jint pct, jstring jmsg) {
    (void)cls;
    if (!env) return;
    const char *utf = jmsg ? (*env)->GetStringUTFChars(env, jmsg, NULL) : NULL;
    pthread_mutex_lock(&g_imp_prog_mutex);
    int next = (g_imp_prog_head + 1) % IMP_PROG_Q_CAP;
    if (next == g_imp_prog_tail) {
        /* Overwrite the latest entry if producer outruns consumer cleanly */
        int prev = (g_imp_prog_head + IMP_PROG_Q_CAP - 1) % IMP_PROG_Q_CAP;
        g_imp_prog_q[prev].pct = (int)pct;
        if (utf) snprintf(g_imp_prog_q[prev].msg, sizeof(g_imp_prog_q[prev].msg), "%s", utf);
        else     g_imp_prog_q[prev].msg[0] = '\0';
    } else {
        g_imp_prog_q[g_imp_prog_head].pct = (int)pct;
        if (utf) snprintf(g_imp_prog_q[g_imp_prog_head].msg, sizeof(g_imp_prog_q[g_imp_prog_head].msg), "%s", utf);
        else     g_imp_prog_q[g_imp_prog_head].msg[0] = '\0';
        g_imp_prog_head = next;
    }
    pthread_mutex_unlock(&g_imp_prog_mutex);
    if (utf) (*env)->ReleaseStringUTFChars(env, jmsg, utf);
}

bool hg_android_poll_import_progress(int *out_pct, char *out_msg, size_t cap) {
    bool has = false;
    pthread_mutex_lock(&g_imp_prog_mutex);
    if (g_imp_prog_tail != g_imp_prog_head) {
        has = true;
        if (out_pct) *out_pct = g_imp_prog_q[g_imp_prog_tail].pct;
        if (out_msg && cap > 0) snprintf(out_msg, cap, "%s", g_imp_prog_q[g_imp_prog_tail].msg);
        g_imp_prog_tail = (g_imp_prog_tail + 1) % IMP_PROG_Q_CAP;
    }
    pthread_mutex_unlock(&g_imp_prog_mutex);
    return has;
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnImportStaged(JNIEnv *env, jclass cls, jstring jdir) {
    (void)cls;
    if (!env || !jdir) return;
    const char *utf = (*env)->GetStringUTFChars(env, jdir, NULL);
    if (!utf) return;
    pthread_mutex_lock(&g_imp_prog_mutex);
    snprintf(g_imp_staged_dir, sizeof(g_imp_staged_dir), "%s", utf);
    g_imp_staged_dirty = (g_imp_staged_dir[0] != '\0');
    pthread_mutex_unlock(&g_imp_prog_mutex);
    (*env)->ReleaseStringUTFChars(env, jdir, utf);
}

bool hg_android_poll_import_staged(char *out_dir, size_t out_cap) {
    bool has = false;
    pthread_mutex_lock(&g_imp_prog_mutex);
    if (g_imp_staged_dirty && g_imp_staged_dir[0] != '\0') {
        has = true;
        if (out_dir && out_cap > 0) snprintf(out_dir, out_cap, "%s", g_imp_staged_dir);
        g_imp_staged_dir[0] = '\0';
        g_imp_staged_dirty = false;
    }
    pthread_mutex_unlock(&g_imp_prog_mutex);
    return has;
}

/* Android Bluetooth / USB Gamepad API (up to 4 controllers) */
static int   g_and_pad_devs[4] = {-1, -1, -1, -1};
static int   g_and_pad_count   = 0;
static Uint8 g_and_pad_btns[4][SDL_CONTROLLER_BUTTON_MAX];
static Uint8 g_and_hat_dirs[4][4]; /* U, D, L, R */

static int get_or_alloc_android_pad(int devId) {
    for (int i = 0; i < g_and_pad_count; i++) {
        if (g_and_pad_devs[i] == devId) return i;
    }
    if (g_and_pad_count < 4) {
        int slot = g_and_pad_count++;
        g_and_pad_devs[slot] = devId;
        SDL_Event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_CONTROLLERDEVICEADDED;
        ev.cdevice.which = slot;
        SDL_PushEvent(&ev);
        return slot;
    }
    return 0;
}

static void push_and_pad_btn(int slot, int btn, bool down) {
    if (slot < 0 || slot >= 4 || btn < 0 || btn >= SDL_CONTROLLER_BUTTON_MAX) return;
    Uint8 want = down ? 1 : 0;
    if (g_and_pad_btns[slot][btn] == want) return;
    g_and_pad_btns[slot][btn] = want;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    ev.cbutton.which  = (SDL_JoystickID)slot;
    ev.cbutton.button = (Uint8)btn;
    ev.cbutton.state  = down ? SDL_PRESSED : SDL_RELEASED;
    SDL_PushEvent(&ev);
}

static void push_and_pad_axis(int slot, int axis, float val) {
    int iv = (int)(val * 32767.0f);
    if (iv > 32767) iv = 32767; else if (iv < -32768) iv = -32768;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_CONTROLLERAXISMOTION;
    ev.caxis.which = (SDL_JoystickID)slot;
    ev.caxis.axis  = (Uint8)axis;
    ev.caxis.value = (Sint16)iv;
    SDL_PushEvent(&ev);
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnPadButton(JNIEnv *env, jclass cls, jint devId, jint keyCode, jint down) {
    (void)env; (void)cls;
    int slot = get_or_alloc_android_pad((int)devId);
    int btn = -1;
    switch (keyCode) {
        case 96:  btn = SDL_CONTROLLER_BUTTON_A;             break;
        case 97:  btn = SDL_CONTROLLER_BUTTON_B;             break;
        case 99:  btn = SDL_CONTROLLER_BUTTON_X;             break;
        case 100: btn = SDL_CONTROLLER_BUTTON_Y;             break;
        case 102: btn = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;  break;
        case 103: btn = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER; break;
        case 104: push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_TRIGGERLEFT,  down ? 1.0f : 0.0f); return;
        case 105: push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, down ? 1.0f : 0.0f); return;
        case 106: btn = SDL_CONTROLLER_BUTTON_LEFTSTICK;     break;
        case 107: btn = SDL_CONTROLLER_BUTTON_RIGHTSTICK;    break;
        case 108: btn = SDL_CONTROLLER_BUTTON_START;         break;
        case 109: btn = SDL_CONTROLLER_BUTTON_BACK;          break;
        case 110: btn = SDL_CONTROLLER_BUTTON_GUIDE;         break;
        case 19:  btn = SDL_CONTROLLER_BUTTON_DPAD_UP;       break;
        case 20:  btn = SDL_CONTROLLER_BUTTON_DPAD_DOWN;     break;
        case 21:  btn = SDL_CONTROLLER_BUTTON_DPAD_LEFT;     break;
        case 22:  btn = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;    break;
        default: return;
    }
    push_and_pad_btn(slot, btn, down != 0);
}

__attribute__((visibility("default")))
void Java_org_libsdl_app_SDLActivity_nativeOnPadAxes(JNIEnv *env, jclass cls, jint devId,
                                                     jfloat lx, jfloat ly, jfloat rx, jfloat ry,
                                                     jfloat hx, jfloat hy, jfloat lt, jfloat rt) {
    (void)env; (void)cls;
    int slot = get_or_alloc_android_pad((int)devId);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_LEFTX,        lx);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_LEFTY,        ly);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_RIGHTX,       rx);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_RIGHTY,       ry);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_TRIGGERLEFT,  lt);
    push_and_pad_axis(slot, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, rt);

    Uint8 hu = (hy < -0.5f) ? 1 : 0, hd = (hy > 0.5f) ? 1 : 0;
    Uint8 hl = (hx < -0.5f) ? 1 : 0, hr = (hx > 0.5f) ? 1 : 0;
    if (hu != g_and_hat_dirs[slot][0]) { g_and_hat_dirs[slot][0] = hu; push_and_pad_btn(slot, SDL_CONTROLLER_BUTTON_DPAD_UP,    hu != 0); }
    if (hd != g_and_hat_dirs[slot][1]) { g_and_hat_dirs[slot][1] = hd; push_and_pad_btn(slot, SDL_CONTROLLER_BUTTON_DPAD_DOWN,  hd != 0); }
    if (hl != g_and_hat_dirs[slot][2]) { g_and_hat_dirs[slot][2] = hl; push_and_pad_btn(slot, SDL_CONTROLLER_BUTTON_DPAD_LEFT,  hl != 0); }
    if (hr != g_and_hat_dirs[slot][3]) { g_and_hat_dirs[slot][3] = hr; push_and_pad_btn(slot, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, hr != 0); }
}

int SDL_NumJoysticks(void) { return g_and_pad_count; }
SDL_bool SDL_IsGameController(int joystick_index) {
    return (joystick_index >= 0 && joystick_index < g_and_pad_count) ? SDL_TRUE : SDL_FALSE;
}
SDL_GameController *SDL_GameControllerOpen(int joystick_index) {
    if (joystick_index < 0 || joystick_index >= g_and_pad_count) return NULL;
    return (SDL_GameController *)(uintptr_t)(joystick_index + 1);
}
void SDL_GameControllerClose(SDL_GameController *gamecontroller) { (void)gamecontroller; }
Uint8 SDL_GameControllerGetButton(SDL_GameController *gamecontroller, SDL_GameControllerButton button) {
    int slot = (int)((uintptr_t)gamecontroller) - 1;
    if (slot < 0 || slot >= 4 || button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) return 0;
    return g_and_pad_btns[slot][button];
}
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *gamecontroller) {
    return (SDL_Joystick *)gamecontroller;
}
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *joystick) {
    return (SDL_JoystickID)((int)((uintptr_t)joystick) - 1);
}
int SDL_GameControllerRumble(SDL_GameController *gamecontroller, Uint16 low_frequency_rumble, Uint16 high_frequency_rumble, Uint32 duration_ms) {
    int slot = (int)((uintptr_t)gamecontroller) - 1;
    if (slot < 0 || slot >= 4 || !g_jvm || !g_sdl_cls || !g_mid_vibrate) return -1;
    JNIEnv *env = NULL;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) return -1;
    int amp = 0;
    if (duration_ms > 0 && (low_frequency_rumble > 0 || high_frequency_rumble > 0)) {
        amp = ((int)low_frequency_rumble * 3 + (int)high_frequency_rumble * 2) / (5 * 257);
        if (amp < 1) amp = 1;
        if (amp > 255) amp = 255;
    }
    (*env)->CallStaticVoidMethod(env, g_sdl_cls, g_mid_vibrate, (jint)g_and_pad_devs[slot], (jint)duration_ms, (jint)amp);
    return 0;
}

/* SDL2 Audio Device API backed by Android NDK AAudio */
static SDL_AudioCallback g_audio_cb = NULL;
static void             *g_audio_ud = NULL;
static volatile bool     g_audio_paused = true;
static pthread_mutex_t   g_audio_lock = PTHREAD_MUTEX_INITIALIZER;
static AAudioStream     *g_aaudio_stream = NULL;

static aaudio_data_callback_result_t android_aaudio_cb(
    AAudioStream *stream, void *userData, void *audioData, int32_t numFrames) {
    (void)stream; (void)userData;
    int32_t num_bytes = numFrames * 4; /* 2 channels * 16-bit */
    if (!g_audio_paused && g_audio_cb) {
        pthread_mutex_lock(&g_audio_lock);
        g_audio_cb(g_audio_ud, (Uint8 *)audioData, num_bytes);
        pthread_mutex_unlock(&g_audio_lock);
    } else {
        memset(audioData, 0, (size_t)num_bytes);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired,
                                      SDL_AudioSpec *obtained, int allowed_changes) {
    (void)device; (void)iscapture; (void)allowed_changes;
    if (!desired) return 0;
    if (obtained) *obtained = *desired;
    g_audio_cb = desired->callback;
    g_audio_ud = desired->userdata;
    g_audio_paused = true;

    AAudioStreamBuilder *builder = NULL;
    if (AAudio_createStreamBuilder(&builder) == AAUDIO_OK && builder) {
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setSampleRate(builder, desired->freq);
        AAudioStreamBuilder_setChannelCount(builder, desired->channels);
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setDataCallback(builder, android_aaudio_cb, NULL);
        AAudioStreamBuilder_openStream(builder, &g_aaudio_stream);
        AAudioStreamBuilder_delete(builder);
    }
    return 1;
}
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) {
    (void)dev;
    g_audio_paused = (pause_on != 0);
    if (g_aaudio_stream) {
        if (g_audio_paused) AAudioStream_requestPause(g_aaudio_stream);
        else                AAudioStream_requestStart(g_aaudio_stream);
    }
}
void SDL_LockAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    pthread_mutex_lock(&g_audio_lock);
}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    pthread_mutex_unlock(&g_audio_lock);
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    g_audio_paused = true;
    if (g_aaudio_stream) {
        AAudioStream_requestStop(g_aaudio_stream);
        AAudioStream_close(g_aaudio_stream);
        g_aaudio_stream = NULL;
    }
}
