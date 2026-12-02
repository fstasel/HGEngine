#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <winsock2.h>

/* Explicit 64-bit Win64 LLP64 ABI Types (never rely on Linux LP64 stdint.h uintptr_t!) */
typedef unsigned long long HG_ULONG_PTR;
typedef long long          HG_LONG_PTR;

typedef void        *HANDLE;
typedef void        *HWND;
typedef void        *HDC;
typedef void        *HINSTANCE;
typedef void        *HICON;
typedef void        *HCURSOR;
typedef void        *HBRUSH;
typedef void        *HMENU;
typedef HG_ULONG_PTR WPARAM;
typedef HG_LONG_PTR  LPARAM;
typedef HG_LONG_PTR  LRESULT;
typedef uint32_t     DWORD;
typedef uint16_t     WORD;
typedef uint32_t     UINT;
typedef int          BOOL;

_Static_assert(sizeof(WPARAM)  == 8, "Win64 WPARAM must be 8 bytes");
_Static_assert(sizeof(LPARAM)  == 8, "Win64 LPARAM must be 8 bytes");
_Static_assert(sizeof(LRESULT) == 8, "Win64 LRESULT must be 8 bytes");

#define WM_DESTROY     0x0002
#define WM_SIZE        0x0005
#define WM_CLOSE       0x0010
#define WM_QUIT        0x0012
#define WM_ERASEBKGND  0x0014
#define WM_SETCURSOR   0x0020
#define WM_KEYDOWN     0x0100
#define WM_KEYUP       0x0101
#define WM_CHAR        0x0102
#define WM_SYSKEYDOWN  0x0104
#define WM_SYSKEYUP    0x0105
#define WM_MOUSEMOVE   0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP   0x0202
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP   0x0205
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP   0x0208
#define WM_MOUSEWHEEL  0x020A
#define WM_DROPFILES   0x0233

#define WS_OVERLAPPEDWINDOW 0x00CF0000U
#define WS_POPUP            0x80000000U
#define WS_VISIBLE          0x10000000U
#define CW_USEDEFAULT       ((int)0x80000000)
#define SW_SHOW             5
#define PM_REMOVE           0x0001
#define SM_CXSCREEN         0
#define SM_CYSCREEN         1
#define GWL_STYLE           (-16)
#define SWP_FRAMECHANGED    0x0020
#define SWP_SHOWWINDOW      0x0040
#define SRCCOPY             0x00CC0020U
#define BLACKNESS           0x00000042U
#define DIB_RGB_COLORS      0
#define BI_RGB              0

typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);

typedef struct {
    UINT      cbSize;
    UINT      style;
    WNDPROC   lpfnWndProc;
    int       cbClsExtra;
    int       cbWndExtra;
    HINSTANCE hInstance;
    HICON     hIcon;
    HCURSOR   hCursor;
    HBRUSH    hbrBackground;
    const char *lpszMenuName;
    const char *lpszClassName;
    HICON     hIconSm;
} WNDCLASSEXA;

typedef struct {
    int32_t left, top, right, bottom;
} RECT;

typedef struct {
    int32_t x, y;
} POINT;

typedef struct {
    HWND   hwnd;
    UINT   message;
    WPARAM wParam;
    LPARAM lParam;
    DWORD  time;
    POINT  pt;
} MSG;

typedef struct {
    DWORD biSize;
    int32_t biWidth;
    int32_t biHeight;
    WORD  biPlanes;
    WORD  biBitCount;
    DWORD biCompression;
    DWORD biSizeImage;
    int32_t biXPelsPerMeter;
    int32_t biYPelsPerMeter;
    DWORD biClrUsed;
    DWORD biClrImportant;
} BITMAPINFOHEADER;

typedef struct {
    BITMAPINFOHEADER bmiHeader;
    uint32_t bmiColors[3];
} BITMAPINFO;

/* Win64 CRITICAL_SECTION (40 bytes) */
typedef struct {
    void        *DebugInfo;
    int32_t      LockCount;
    int32_t      RecursionCount;
    HANDLE       OwningThread;
    HANDLE       LockSemaphore;
    HG_ULONG_PTR SpinCount;
} HG_CRITICAL_SECTION;
_Static_assert(sizeof(HG_CRITICAL_SECTION) == 40, "Win64 CRITICAL_SECTION must be 40 bytes");

/* WinMM WaveOut structures (Win64 ABI: WAVEHDR is exactly 48 bytes, dwFlags at +24) */
typedef HANDLE HWAVEOUT;
typedef struct {
    WORD  wFormatTag;
    WORD  nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD  nBlockAlign;
    WORD  wBitsPerSample;
    WORD  cbSize;
} WAVEFORMATEX;

typedef struct wavehdr_tag {
    char               *lpData;          /* +0  */
    DWORD               dwBufferLength;  /* +8  */
    DWORD               dwBytesRecorded; /* +12 */
    HG_ULONG_PTR        dwUser;          /* +16 */
    volatile DWORD      dwFlags;         /* +24 */
    DWORD               dwLoops;         /* +28 */
    struct wavehdr_tag *lpNext;          /* +32 */
    HG_ULONG_PTR        reserved;        /* +40 */
} WAVEHDR;
_Static_assert(sizeof(WAVEHDR) == 48, "Win64 WAVEHDR must be 48 bytes");
_Static_assert(__builtin_offsetof(WAVEHDR, dwFlags) == 24, "Win64 WAVEHDR.dwFlags must be at offset 24");

#define WAVE_FORMAT_PCM  1
#define WAVE_MAPPER      ((UINT)-1)
#define CALLBACK_EVENT   0x00050000U
#define WHDR_DONE        0x00000001U

/* Kernel32 imports */
extern HINSTANCE GetModuleHandleA(const char *lpModuleName);
extern HINSTANCE LoadLibraryA(const char *lpLibFileName);
extern void     *GetProcAddress(HINSTANCE hModule, const char *lpProcName);
extern DWORD     GetModuleFileNameA(HINSTANCE hModule, char *lpFilename, DWORD nSize);
extern DWORD     GetTickCount(void);
extern uint64_t  GetTickCount64(void);
extern BOOL      QueryPerformanceCounter(int64_t *lpPerformanceCount);
extern BOOL      QueryPerformanceFrequency(int64_t *lpFrequency);
extern void      Sleep(DWORD dwMilliseconds);
extern HANDLE    CreateEventA(void *lpEventAttributes, BOOL bManualReset, BOOL bInitialState, const char *lpName);
extern BOOL      SetEvent(HANDLE hEvent);
extern HANDLE    CreateThread(void *lpThreadAttributes, size_t dwStackSize, DWORD (*lpStartAddress)(void *), void *lpParameter, DWORD dwCreationFlags, DWORD *lpThreadId);
extern DWORD     WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds);
extern BOOL      CloseHandle(HANDLE hObject);
extern void      InitializeCriticalSection(HG_CRITICAL_SECTION *lpCriticalSection);
extern void      EnterCriticalSection(HG_CRITICAL_SECTION *lpCriticalSection);
extern void      LeaveCriticalSection(HG_CRITICAL_SECTION *lpCriticalSection);
extern void      DeleteCriticalSection(HG_CRITICAL_SECTION *lpCriticalSection);

/* User32 & GDI32 imports */
extern WORD       RegisterClassExA(const WNDCLASSEXA *lpwcx);
extern BOOL       AdjustWindowRect(RECT *lpRect, DWORD dwStyle, BOOL bMenu);
extern HWND       CreateWindowExA(DWORD dwExStyle, const char *lpClassName, const char *lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, void *lpParam);
extern BOOL       DestroyWindow(HWND hWnd);
extern BOOL       ShowWindow(HWND hWnd, int nCmdShow);
extern BOOL       UpdateWindow(HWND hWnd);
extern LRESULT    DefWindowProcA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
extern BOOL       PeekMessageA(MSG *lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax, UINT wRemoveMsg);
extern BOOL       TranslateMessage(const MSG *lpMsg);
extern LRESULT    DispatchMessageA(const MSG *lpMsg);
extern void       PostQuitMessage(int nExitCode);
extern HDC        GetDC(HWND hWnd);
extern int        ReleaseDC(HWND hWnd, HDC hDC);
extern BOOL       GetClientRect(HWND hWnd, RECT *lpRect);
extern int        GetSystemMetrics(int nIndex);
extern HG_LONG_PTR SetWindowLongPtrA(HWND hWnd, int nIndex, HG_LONG_PTR dwNewLong);
extern BOOL       SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags);
extern int        ShowCursor(BOOL bShow);
extern HCURSOR    SetCursor(HCURSOR hCursor);
extern HICON      LoadIconA(HINSTANCE hInstance, const char *lpIconName);
extern HCURSOR    LoadCursorA(HINSTANCE hInstance, const char *lpCursorName);
extern int        StretchDIBits(HDC hdc, int xDest, int yDest, int DestWidth, int DestHeight, int xSrc, int ySrc, int SrcWidth, int SrcHeight, const void *lpBits, const BITMAPINFO *lpbmi, UINT iUsage, DWORD rop);
extern BOOL       PatBlt(HDC hdc, int x, int y, int w, int h, DWORD rop);

/* WinMM imports */
extern UINT      timeBeginPeriod(UINT uPeriod);
extern UINT      timeEndPeriod(UINT uPeriod);
extern UINT      waveOutOpen(HWAVEOUT *phwo, UINT uDeviceID, const WAVEFORMATEX *pwfx, HG_ULONG_PTR dwCallback, HG_ULONG_PTR dwInstance, DWORD fdwOpen);
extern UINT      waveOutPrepareHeader(HWAVEOUT hwo, WAVEHDR *pwh, UINT cbwh);
extern UINT      waveOutUnprepareHeader(HWAVEOUT hwo, WAVEHDR *pwh, UINT cbwh);
extern UINT      waveOutWrite(HWAVEOUT hwo, WAVEHDR *pwh, UINT cbwh);
extern UINT      waveOutReset(HWAVEOUT hwo);
extern UINT      waveOutClose(HWAVEOUT hwo);

/* State */
#define WIN_CANVAS_W 1280
#define WIN_CANVAS_H 1024
#define MAX_SRC_H    512

static HWND      g_hwnd = NULL;
static HCURSOR   g_arrow_cursor = NULL;
static bool      g_cursor_visible = true;
static int       g_win_w = 1280;
static int       g_win_h = 1024;
static int       g_logical_w = 0;
static int       g_logical_h = 0;
static bool      g_fullscreen = false;
static uint32_t *g_canvas_fb   = NULL; /* 1280x1024 ARGB8888 */
static uint32_t *g_row_scratch = NULL; /* 512x1280  ARGB8888 */
static Uint8     g_draw_r = 0, g_draw_g = 0, g_draw_b = 0, g_draw_a = 255;

static int64_t   g_qpc_freq = 0;
static int64_t   g_qpc_start = 0;

#define MAX_EV_QUEUE 1024
static SDL_Event g_ev_queue[MAX_EV_QUEUE];
static int       g_ev_head = 0;
static int       g_ev_tail = 0;
static Uint8     g_key_state[SDL_NUM_SCANCODES];

struct SDL_Texture {
    int       w;
    int       h;
    uint32_t *pixels;
};

static inline uint32_t blend_argb_256(uint32_t p0, uint32_t p1, uint32_t w) {
    uint32_t iw = 256U - w;
    uint32_t rb = (((p0 & 0x00FF00FFU) * iw + (p1 & 0x00FF00FFU) * w) >> 8) & 0x00FF00FFU;
    uint32_t g  = (((p0 & 0x0000FF00U) * iw + (p1 & 0x0000FF00U) * w) >> 8) & 0x0000FF00U;
    return 0xFF000000U | rb | g;
}

static void map_vk_to_sdl(WPARAM vk, LPARAM lParam, SDL_Keycode *out_sym, SDL_Scancode *out_sc) {
    *out_sym = SDLK_UNKNOWN;
    *out_sc  = SDL_SCANCODE_UNKNOWN;
    if (vk >= 'A' && vk <= 'Z') {
        *out_sym = (SDL_Keycode)(SDLK_a + (vk - 'A'));
        *out_sc  = (SDL_Scancode)(SDL_SCANCODE_A + (vk - 'A'));
        return;
    }
    if (vk >= '0' && vk <= '9') {
        *out_sym = (SDL_Keycode)(SDLK_0 + (vk - '0'));
        *out_sc  = (vk == '0') ? SDL_SCANCODE_0 : (SDL_Scancode)(SDL_SCANCODE_1 + (vk - '1'));
        return;
    }
    if (vk >= 0x70 && vk <= 0x7B) { /* VK_F1..VK_F12 */
        *out_sym = (SDL_Keycode)(SDLK_F1 + (vk - 0x70));
        *out_sc  = (SDL_Scancode)(SDL_SCANCODE_F1 + (vk - 0x70));
        return;
    }
    switch (vk) {
        case 0x08: *out_sym = SDLK_BACKSPACE; *out_sc = SDL_SCANCODE_BACKSPACE; break;
        case 0x09: *out_sym = SDLK_TAB;       *out_sc = SDL_SCANCODE_TAB;       break;
        case 0x0D:
            if (lParam & (1LL << 24)) { *out_sym = SDLK_KP_ENTER; *out_sc = SDL_SCANCODE_KP_ENTER; }
            else                      { *out_sym = SDLK_RETURN;   *out_sc = SDL_SCANCODE_RETURN;   }
            break;
        case 0x10: *out_sym = SDLK_RSHIFT;    *out_sc = SDL_SCANCODE_RSHIFT;    break;
        case 0x11: *out_sym = SDLK_LCTRL;     *out_sc = SDL_SCANCODE_LCTRL;     break;
        case 0x12: *out_sym = SDLK_RALT;      *out_sc = SDL_SCANCODE_RALT;      break;
        case 0x1B: *out_sym = SDLK_ESCAPE;    *out_sc = SDL_SCANCODE_ESCAPE;    break;
        case 0x20: *out_sym = SDLK_SPACE;     *out_sc = SDL_SCANCODE_SPACE;     break;
        case 0x25: *out_sym = SDLK_LEFT;      *out_sc = SDL_SCANCODE_LEFT;      break;
        case 0x26: *out_sym = SDLK_UP;        *out_sc = SDL_SCANCODE_UP;        break;
        case 0x27: *out_sym = SDLK_RIGHT;     *out_sc = SDL_SCANCODE_RIGHT;     break;
        case 0x28: *out_sym = SDLK_DOWN;      *out_sc = SDL_SCANCODE_DOWN;      break;
        case 0x60: *out_sym = SDLK_KP_0;      *out_sc = SDL_SCANCODE_KP_0;      break;
        case 0x61: *out_sym = SDLK_KP_1;      *out_sc = SDL_SCANCODE_KP_1;      break;
        case 0x62: *out_sym = SDLK_KP_2;      *out_sc = SDL_SCANCODE_KP_2;      break;
        case 0x63: *out_sym = SDLK_KP_3;      *out_sc = SDL_SCANCODE_KP_3;      break;
        case 0x64: *out_sym = SDLK_KP_4;      *out_sc = SDL_SCANCODE_KP_4;      break;
        case 0x65: *out_sym = SDLK_KP_5;      *out_sc = SDL_SCANCODE_KP_5;      break;
        case 0x66: *out_sym = SDLK_KP_6;      *out_sc = SDL_SCANCODE_KP_6;      break;
        case 0x67: *out_sym = SDLK_KP_7;      *out_sc = SDL_SCANCODE_KP_7;      break;
        case 0x68: *out_sym = SDLK_KP_8;      *out_sc = SDL_SCANCODE_KP_8;      break;
        case 0x69: *out_sym = SDLK_KP_9;      *out_sc = SDL_SCANCODE_KP_9;      break;
        case 0x6B: *out_sym = SDLK_KP_PLUS;   *out_sc = SDL_SCANCODE_KP_PLUS;   break;
        case 0x6D: *out_sym = SDLK_KP_MINUS;  *out_sc = SDL_SCANCODE_KP_MINUS;  break;
        case 0x6E: *out_sym = SDLK_KP_PERIOD; *out_sc = SDL_SCANCODE_KP_PERIOD; break;
        case 0xBA: *out_sym = SDLK_SEMICOLON; *out_sc = SDL_SCANCODE_SEMICOLON; break;
        case 0xBC: *out_sym = SDLK_COMMA;     *out_sc = SDL_SCANCODE_COMMA;     break;
        case 0xBD: *out_sym = SDLK_MINUS;     *out_sc = SDL_SCANCODE_MINUS;     break;
        case 0xBE: *out_sym = SDLK_PERIOD;    *out_sc = SDL_SCANCODE_PERIOD;    break;
        case 0xBF: *out_sym = SDLK_SLASH;     *out_sc = SDL_SCANCODE_SLASH;     break;
        case 0xDE: *out_sym = SDLK_QUOTE;     *out_sc = SDL_SCANCODE_APOSTROPHE;break;
    }
}

static void compute_win_5_4_viewport(int cw, int ch, int *out_x, int *out_y, int *out_w, int *out_h) {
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

static void win_mouse_to_logical(LPARAM lParam, int *out_x, int *out_y) {
    int mx = (int)(int16_t)(lParam & 0xFFFF);
    int my = (int)(int16_t)((lParam >> 16) & 0xFFFF);
    int cw = (g_win_w > 0) ? g_win_w : 640;
    int ch = (g_win_h > 0) ? g_win_h : 512;
    if (g_logical_w <= 0 || g_logical_h <= 0) {
        if (mx < 0) mx = 0; else if (mx >= cw) mx = cw - 1;
        if (my < 0) my = 0; else if (my >= ch) my = ch - 1;
        *out_x = mx;
        *out_y = my;
        return;
    }
    int vx = 0, vy = 0, vw = cw, vh = ch;
    compute_win_5_4_viewport(cw, ch, &vx, &vy, &vw, &vh);
    int lx = ((mx - vx) * 640) / vw;
    int ly = ((my - vy) * 512) / vh;
    if (lx < 0) lx = 0; else if (lx > 639) lx = 639;
    if (ly < 0) ly = 0; else if (ly > 511) ly = 511;
    *out_x = lx;
    *out_y = ly;
}

typedef void (*PFN_DragAcceptFiles)(HWND, BOOL);
typedef UINT (*PFN_DragQueryFileA)(void *, UINT, char *, UINT);
typedef void (*PFN_DragFinish)(void *);
static PFN_DragAcceptFiles g_drag_accept = NULL;
static PFN_DragQueryFileA  g_drag_query  = NULL;
static PFN_DragFinish      g_drag_finish = NULL;

static void init_win_shell32_drop(void) {
    if (g_drag_query) return;
    HINSTANCE hs = LoadLibraryA("shell32.dll");
    if (hs) {
        g_drag_accept = (PFN_DragAcceptFiles)GetProcAddress(hs, "DragAcceptFiles");
        g_drag_query  = (PFN_DragQueryFileA)GetProcAddress(hs, "DragQueryFileA");
        g_drag_finish = (PFN_DragFinish)GetProcAddress(hs, "DragFinish");
    }
}

static LRESULT hg_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SDL_Event ev;
    switch (msg) {
        case WM_DROPFILES: {
            void *hDrop = (void *)wParam;
            init_win_shell32_drop();
            if (g_drag_query && g_drag_finish) {
                UINT count = g_drag_query(hDrop, 0xFFFFFFFFU, NULL, 0);
                for (UINT i = 0; i < count; i++) {
                    UINT need = g_drag_query(hDrop, i, NULL, 0);
                    char *path = (char *)malloc((size_t)need + 2U);
                    if (path) {
                        if (g_drag_query(hDrop, i, path, need + 1U) > 0) {
                            memset(&ev, 0, sizeof(ev));
                            ev.type      = SDL_DROPFILE;
                            ev.drop.file = path;
                            SDL_PushEvent(&ev);
                        } else {
                            free(path);
                        }
                    }
                }
                g_drag_finish(hDrop);
            }
            return 0;
        }
        case WM_CLOSE:
        case WM_DESTROY:
            memset(&ev, 0, sizeof(ev));
            ev.type = SDL_QUIT;
            SDL_PushEvent(&ev);
            return 0;
        case WM_SIZE:
            g_win_w = (int)(lParam & 0xFFFF);
            g_win_h = (int)((lParam >> 16) & 0xFFFF);
            if (g_win_w <= 0) g_win_w = 640;
            if (g_win_h <= 0) g_win_h = 512;
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SETCURSOR:
            if ((lParam & 0xFFFF) == 1 /* HTCLIENT */ && !g_cursor_visible) {
                SetCursor(NULL);
                return 1;
            }
            break;
        case WM_MOUSEMOVE: {
            int lx = 0, ly = 0;
            win_mouse_to_logical(lParam, &lx, &ly);
            memset(&ev, 0, sizeof(ev));
            ev.type = SDL_MOUSEMOTION;
            ev.motion.x = lx;
            ev.motion.y = ly;
            SDL_PushEvent(&ev);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int16_t delta = (int16_t)((wParam >> 16) & 0xFFFF);
            if (delta != 0) {
                memset(&ev, 0, sizeof(ev));
                ev.type = SDL_MOUSEWHEEL;
                ev.wheel.y = (delta > 0) ? 1 : -1;
                SDL_PushEvent(&ev);
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP: {
            int lx = 0, ly = 0;
            win_mouse_to_logical(lParam, &lx, &ly);
            memset(&ev, 0, sizeof(ev));
            bool down = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN);
            ev.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            ev.button.state = down ? SDL_PRESSED : SDL_RELEASED;
            ev.button.button = (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) ? SDL_BUTTON_LEFT :
                               ((msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) ? SDL_BUTTON_RIGHT : SDL_BUTTON_MIDDLE);
            ev.button.x = lx;
            ev.button.y = ly;
            SDL_PushEvent(&ev);
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            bool down = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
            SDL_Keycode sym = SDLK_UNKNOWN;
            SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
            map_vk_to_sdl(wParam, lParam, &sym, &sc);
            bool was_down = ((lParam & 0x40000000LL) != 0) ||
                            (sc != SDL_SCANCODE_UNKNOWN && sc < SDL_NUM_SCANCODES && g_key_state[sc] != 0);
            if (sc != SDL_SCANCODE_UNKNOWN && sc < SDL_NUM_SCANCODES) {
                g_key_state[sc] = down ? 1 : 0;
            }
            if (sym != SDLK_UNKNOWN) {
                Uint16 mod = 0;
                if (g_key_state[SDL_SCANCODE_RSHIFT]) mod |= KMOD_SHIFT;
                if (g_key_state[SDL_SCANCODE_LCTRL])  mod |= KMOD_CTRL;
                if (g_key_state[SDL_SCANCODE_RALT] || (lParam & (1LL << 29))) mod |= KMOD_ALT;
                memset(&ev, 0, sizeof(ev));
                ev.type = down ? SDL_KEYDOWN : SDL_KEYUP;
                ev.key.state = down ? SDL_PRESSED : SDL_RELEASED;
                ev.key.repeat = (down && was_down) ? 1 : 0;
                ev.key.keysym.sym = sym;
                ev.key.keysym.scancode = sc;
                ev.key.keysym.mod = mod;
                SDL_PushEvent(&ev);
            }
            return 0;
        }
        case WM_CHAR: {
            if (wParam >= 32 && wParam < 127) {
                memset(&ev, 0, sizeof(ev));
                ev.type = SDL_TEXTINPUT;
                ev.text.text[0] = (char)wParam;
                ev.text.text[1] = '\0';
                SDL_PushEvent(&ev);
            }
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

/* SDL2 Core & Path API */
static void ensure_win_buffers(void) {
    if (!g_canvas_fb)   g_canvas_fb   = (uint32_t *)calloc((size_t)WIN_CANVAS_W * WIN_CANVAS_H, sizeof(uint32_t));
    if (!g_row_scratch) g_row_scratch = (uint32_t *)calloc((size_t)MAX_SRC_H * WIN_CANVAS_W, sizeof(uint32_t));
}

int SDL_Init(Uint32 flags) {
    (void)flags;
    timeBeginPeriod(1); /* Request 1ms scheduler timer resolution for stutter-free frame & audio timing */
    QueryPerformanceFrequency(&g_qpc_freq);
    QueryPerformanceCounter(&g_qpc_start);
    ensure_win_buffers();
    return 0;
}
int SDL_InitSubSystem(Uint32 flags) { (void)flags; return 0; }
Uint32 SDL_WasInit(Uint32 flags) { return flags; }
void SDL_Quit(void) {
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = NULL; }
    timeEndPeriod(1);
}
const char *SDL_GetError(void) { return ""; }

char *SDL_GetBasePath(void) {
    char buf[512];
    DWORD len = GetModuleFileNameA(NULL, buf, sizeof(buf));
    if (len == 0 || len >= sizeof(buf)) {
        char *fallback = (char *)malloc(4);
        if (fallback) strcpy(fallback, ".\\");
        return fallback;
    }
    char *last_slash = strrchr(buf, '\\');
    char *last_fslash = strrchr(buf, '/');
    if (last_fslash && (!last_slash || last_fslash > last_slash)) last_slash = last_fslash;
    if (last_slash) *(last_slash + 1) = '\0';
    char *res = (char *)malloc(strlen(buf) + 1);
    if (res) strcpy(res, buf);
    return res;
}
void SDL_free(void *mem) { free(mem); }
Uint8 SDL_EventState(Uint32 type, int state) { (void)type; (void)state; return 1; }

/* SDL2 High-Precision Timing API */
Uint64 SDL_GetPerformanceCounter(void) {
    int64_t now = 0;
    if (QueryPerformanceCounter(&now)) return (Uint64)now;
    return (Uint64)GetTickCount64();
}
Uint64 SDL_GetPerformanceFrequency(void) {
    if (g_qpc_freq <= 0) QueryPerformanceFrequency(&g_qpc_freq);
    return (g_qpc_freq > 0) ? (Uint64)g_qpc_freq : 1000ULL;
}
Uint64 SDL_GetTicks64(void) {
    if (g_qpc_freq <= 0) QueryPerformanceFrequency(&g_qpc_freq);
    int64_t now = 0;
    if (g_qpc_freq > 0 && QueryPerformanceCounter(&now)) {
        return (Uint64)(((now - g_qpc_start) * 1000LL) / g_qpc_freq);
    }
    return (Uint64)GetTickCount64();
}
Uint32 SDL_GetTicks(void)   { return (Uint32)SDL_GetTicks64(); }
void SDL_Delay(Uint32 ms)   { Sleep(ms); }

/* SDL2 Window, Surface & Renderer API */
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags) {
    (void)x; (void)y; (void)flags;
    HINSTANCE hInst = GetModuleHandleA(NULL);
    g_arrow_cursor = LoadCursorA(NULL, (const char *)(HG_ULONG_PTR)32512);
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = hg_wnd_proc;
    wc.hInstance     = hInst;
    wc.hIcon         = LoadIconA(hInst, (const char *)(HG_ULONG_PTR)1);
    wc.hCursor       = g_arrow_cursor;
    wc.lpszClassName = "HiredGunsWinClass";
    wc.hIconSm       = wc.hIcon;
    RegisterClassExA(&wc);

    g_win_w = (w > 0) ? w : 1280;
    g_win_h = (h > 0) ? h : 1024;
    RECT rc = { 0, 0, g_win_w, g_win_h };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, 0);
    int win_w = rc.right - rc.left;
    int win_h = rc.bottom - rc.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;

    g_hwnd = CreateWindowExA(0, "HiredGunsWinClass", title ? title : "HG Engine",
                             WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                             sx, sy, win_w, win_h, NULL, NULL, hInst, NULL);
    init_win_shell32_drop();
    if (g_hwnd && g_drag_accept) g_drag_accept(g_hwnd, 1);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    return (SDL_Window *)g_hwnd;
}

void SDL_DestroyWindow(SDL_Window *window) {
    (void)window;
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = NULL; }
}
Uint32 SDL_GetWindowFlags(SDL_Window *window) {
    (void)window;
    return g_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
}
int SDL_SetWindowFullscreen(SDL_Window *window, Uint32 flags) {
    (void)window;
    if (!g_hwnd) return 0;
    bool want_fs = (flags != 0);
    if (want_fs == g_fullscreen) return 0;
    g_fullscreen = want_fs;
    if (g_fullscreen) {
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowLongPtrA(g_hwnd, GWL_STYLE, (HG_LONG_PTR)(WS_POPUP | WS_VISIBLE));
        SetWindowPos(g_hwnd, NULL, 0, 0, sw, sh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        RECT rc = { 0, 0, g_win_w > 0 ? g_win_w : 1280, g_win_h > 0 ? g_win_h : 1024 };
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, 0);
        int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
        int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
        int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
        SetWindowLongPtrA(g_hwnd, GWL_STYLE, (HG_LONG_PTR)(WS_OVERLAPPEDWINDOW | WS_VISIBLE));
        SetWindowPos(g_hwnd, NULL, sx > 0 ? sx : 0, sy > 0 ? sy : 0, ww, wh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    return 0;
}
int SDL_ShowCursor(int toggle) {
    if (toggle >= 0) {
        g_cursor_visible = (toggle != 0);
        SetCursor(g_cursor_visible ? g_arrow_cursor : NULL);
    }
    return g_cursor_visible ? 1 : 0;
}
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
    ensure_win_buffers();
    return (SDL_Renderer *)0x1;
}
void SDL_DestroyRenderer(SDL_Renderer *renderer) { (void)renderer; }
int SDL_GetRendererInfo(SDL_Renderer *renderer, SDL_RendererInfo *info) {
    (void)renderer;
    if (!info) return -1;
    memset(info, 0, sizeof(*info));
    info->name = "win32_gdi";
    info->flags = 0; /* Software/GDI present: main loop paces smoothly via QPC */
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
    if (w) *w = (g_win_w > 0) ? g_win_w : 640;
    if (h) *h = (g_win_h > 0) ? g_win_h : 512;
    return 0;
}
int SDL_SetRenderDrawBlendMode(SDL_Renderer *renderer, SDL_BlendMode blendMode) { (void)renderer; (void)blendMode; return 0; }
int SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    (void)renderer;
    g_draw_r = r; g_draw_g = g; g_draw_b = b; g_draw_a = a;
    return 0;
}
int SDL_RenderClear(SDL_Renderer *renderer) {
    (void)renderer;
    if (!g_canvas_fb) return 0;
    uint32_t px = 0xFF000000U | ((uint32_t)g_draw_r << 16) | ((uint32_t)g_draw_g << 8) | (uint32_t)g_draw_b;
    size_t count = (size_t)WIN_CANVAS_W * WIN_CANVAS_H;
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
    if (texture) { free(texture->pixels); free(texture); }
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

static void map_win_dst_to_canvas(const SDL_Rect *dstrect, int *out_dx, int *out_dy, int *out_dw, int *out_dh) {
    if (!dstrect) {
        *out_dx = 0; *out_dy = 0; *out_dw = WIN_CANVAS_W; *out_dh = WIN_CANVAS_H;
        return;
    }
    if (g_logical_w <= 0 || g_logical_h <= 0) {
        int rw = (g_win_w > 0) ? g_win_w : 640;
        int rh = (g_win_h > 0) ? g_win_h : 512;
        *out_dx = (dstrect->x * WIN_CANVAS_W) / rw;
        *out_dy = (dstrect->y * WIN_CANVAS_H) / rh;
        *out_dw = (dstrect->w * WIN_CANVAS_W + rw / 2) / rw;
        *out_dh = (dstrect->h * WIN_CANVAS_H + rh / 2) / rh;
    } else {
        *out_dx = dstrect->x * 2;
        *out_dy = dstrect->y * 2;
        *out_dw = dstrect->w * 2;
        *out_dh = dstrect->h * 2;
    }
}

/* Crisp Separable Box-Overlap Resampler into 1280x1024 canvas */
int SDL_RenderCopy(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect, const SDL_Rect *dstrect) {
    (void)renderer;
    if (!g_canvas_fb || !g_row_scratch || !texture || !texture->pixels) return -1;
    int sx = srcrect ? srcrect->x : 0;
    int sy = srcrect ? srcrect->y : 0;
    int sw = srcrect ? srcrect->w : texture->w;
    int sh = srcrect ? srcrect->h : texture->h;
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx + sw > texture->w) sw = texture->w - sx;
    if (sy + sh > texture->h) sh = texture->h - sy;
    if (sh > MAX_SRC_H) sh = MAX_SRC_H;

    int dx = 0, dy = 0, dw = WIN_CANVAS_W, dh = WIN_CANVAS_H;
    map_win_dst_to_canvas(dstrect, &dx, &dy, &dw, &dh);
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || dw > WIN_CANVAS_W) return 0;

    uint16_t x_i0[WIN_CANVAS_W], x_i1[WIN_CANVAS_W], x_w[WIN_CANVAS_W];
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

    for (int r = 0; r < sh; r++) {
        const uint32_t *srow = texture->pixels + (sy + r) * texture->w;
        uint32_t *trow = g_row_scratch + (size_t)r * WIN_CANVAS_W;
        for (int x = 0; x < dw; x++) {
            uint32_t p0 = srow[x_i0[x]];
            uint16_t w  = x_w[x];
            trow[x] = (w == 0) ? p0 : blend_argb_256(p0, srow[x_i1[x]], w);
        }
    }

    int clip_x0 = (dx < 0) ? -dx : 0;
    int clip_x1 = (dx + dw > WIN_CANVAS_W) ? (WIN_CANVAS_W - dx) : dw;
    if (clip_x0 >= clip_x1) return 0;
    size_t copy_bytes = (size_t)(clip_x1 - clip_x0) * sizeof(uint32_t);

    for (int y = 0; y < dh; y++) {
        int out_y = dy + y;
        if (out_y < 0 || out_y >= WIN_CANVAS_H) continue;
        uint32_t *drow = g_canvas_fb + (size_t)out_y * WIN_CANVAS_W + (dx + clip_x0);
        if (dh > sh) {
            int a  = y * sh;
            int b  = a + sh;
            int y0 = a / dh;
            int y1 = (b - 1) / dh;
            if (y1 >= sh) y1 = sh - 1;
            const uint32_t *r0 = g_row_scratch + (size_t)y0 * WIN_CANVAS_W + clip_x0;
            if (y0 == y1) {
                memcpy(drow, r0, copy_bytes);
            } else {
                uint32_t wy = (uint32_t)(((b - y1 * dh) * 256) / sh);
                const uint32_t *r1 = g_row_scratch + (size_t)y1 * WIN_CANVAS_W + clip_x0;
                int span = clip_x1 - clip_x0;
                for (int x = 0; x < span; x++) {
                    drow[x] = blend_argb_256(r0[x], r1[x], wy);
                }
            }
        } else {
            int y0 = (y * sh + sh / 2) / dh;
            if (y0 >= sh) y0 = sh - 1;
            memcpy(drow, g_row_scratch + (size_t)y0 * WIN_CANVAS_W + clip_x0, copy_bytes);
        }
    }
    return 0;
}

int SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_Rect *rect) {
    (void)renderer;
    if (!g_canvas_fb || g_draw_a == 0) return 0;
    int x0 = 0, y0 = 0, w = WIN_CANVAS_W, h = WIN_CANVAS_H;
    if (rect) {
        map_win_dst_to_canvas(rect, &x0, &y0, &w, &h);
    }
    if (x0 < 0) { w += x0; x0 = 0; }
    if (y0 < 0) { h += y0; y0 = 0; }
    if (x0 + w > WIN_CANVAS_W) w = WIN_CANVAS_W - x0;
    if (y0 + h > WIN_CANVAS_H) h = WIN_CANVAS_H - y0;
    if (w <= 0 || h <= 0) return 0;

    uint32_t src_px = 0xFF000000U | ((uint32_t)g_draw_r << 16) | ((uint32_t)g_draw_g << 8) | (uint32_t)g_draw_b;
    if (g_draw_a == 255) {
        for (int y = y0; y < y0 + h; y++) {
            uint32_t *row = g_canvas_fb + (size_t)y * WIN_CANVAS_W;
            for (int x = x0; x < x0 + w; x++) row[x] = src_px;
        }
        return 0;
    }
    uint32_t w_a = ((uint32_t)g_draw_a * 256U) / 255U;
    for (int y = y0; y < y0 + h; y++) {
        uint32_t *row = g_canvas_fb + (size_t)y * WIN_CANVAS_W;
        for (int x = x0; x < x0 + w; x++) {
            row[x] = blend_argb_256(row[x], src_px, w_a);
        }
    }
    return 0;
}

void SDL_RenderPresent(SDL_Renderer *renderer) {
    (void)renderer;
    if (!g_hwnd || !g_canvas_fb) return;
    HDC hdc = GetDC(g_hwnd);
    if (hdc) {
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth       = WIN_CANVAS_W;
        bmi.bmiHeader.biHeight      = -WIN_CANVAS_H; /* Top-down DIB */
        bmi.bmiHeader.biPlanes      = 1;
        bmi.bmiHeader.biBitCount    = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        if (g_logical_w <= 0 || g_logical_h <= 0) {
            StretchDIBits(hdc, 0, 0, g_win_w, g_win_h, 0, 0, WIN_CANVAS_W, WIN_CANVAS_H, g_canvas_fb, &bmi, DIB_RGB_COLORS, SRCCOPY);
        } else {
            int vx = 0, vy = 0, vw = g_win_w, vh = g_win_h;
            compute_win_5_4_viewport(g_win_w, g_win_h, &vx, &vy, &vw, &vh);
            if (vx > 0) {
                PatBlt(hdc, 0, 0, vx, g_win_h, BLACKNESS);
                PatBlt(hdc, vx + vw, 0, g_win_w - (vx + vw), g_win_h, BLACKNESS);
            }
            if (vy > 0) {
                PatBlt(hdc, 0, 0, g_win_w, vy, BLACKNESS);
                PatBlt(hdc, 0, vy + vh, g_win_w, g_win_h - (vy + vh), BLACKNESS);
            }
            StretchDIBits(hdc, vx, vy, vw, vh, 0, 0, WIN_CANVAS_W, WIN_CANVAS_H, g_canvas_fb, &bmi, DIB_RGB_COLORS, SRCCOPY);
        }
        ReleaseDC(g_hwnd, hdc);
    }
}

/* SDL2 Event, Keyboard & Controller API (coalescing consecutive mouse motion events) */
static void poll_win_xinput(void);

int SDL_PushEvent(SDL_Event *event) {
    if (!event) return 0;
    if (event->type == SDL_MOUSEMOTION && g_ev_head != g_ev_tail) {
        int prev = (g_ev_head + MAX_EV_QUEUE - 1) % MAX_EV_QUEUE;
        if (g_ev_queue[prev].type == SDL_MOUSEMOTION) {
            g_ev_queue[prev] = *event;
            return 1;
        }
    }
    int next = (g_ev_head + 1) % MAX_EV_QUEUE;
    if (next != g_ev_tail) {
        g_ev_queue[g_ev_head] = *event;
        g_ev_head = next;
    }
    return 1;
}
int SDL_PollEvent(SDL_Event *event) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            SDL_Event qev;
            memset(&qev, 0, sizeof(qev));
            qev.type = SDL_QUIT;
            SDL_PushEvent(&qev);
        } else {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    poll_win_xinput();
    if (g_ev_tail != g_ev_head) {
        if (event) *event = g_ev_queue[g_ev_tail];
        g_ev_tail = (g_ev_tail + 1) % MAX_EV_QUEUE;
        return 1;
    }
    return 0;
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
        case SDLK_RSHIFT:    return SDL_SCANCODE_RSHIFT;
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
        case SDLK_RSHIFT:    return "Right Shift";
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
void SDL_StartTextInput(void) {}
void SDL_StopTextInput(void) {}

/* Dynamic Zero-Dependency XInput Gamepad Support for Windows (up to 4 controllers) */
typedef struct {
    WORD    wButtons;
    uint8_t bLeftTrigger;
    uint8_t bRightTrigger;
    int16_t sThumbLX;
    int16_t sThumbLY;
    int16_t sThumbRX;
    int16_t sThumbRY;
} HG_XINPUT_GAMEPAD;

typedef struct {
    DWORD             dwPacketNumber;
    HG_XINPUT_GAMEPAD Gamepad;
} HG_XINPUT_STATE;

typedef struct {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
} HG_XINPUT_VIBRATION;

typedef DWORD (*PFN_XInputGetState)(DWORD dwUserIndex, HG_XINPUT_STATE *pState);
typedef DWORD (*PFN_XInputSetState)(DWORD dwUserIndex, HG_XINPUT_VIBRATION *pVibration);
static PFN_XInputGetState g_xinput_get_state = NULL;
static PFN_XInputSetState g_xinput_set_state = NULL;
static bool               g_xinput_probed    = false;
static bool               g_xinput_conn[4]   = {false, false, false, false};
static Uint8              g_xinput_btns[4][SDL_CONTROLLER_BUTTON_MAX];
static int16_t            g_xinput_lx[4]     = {0, 0, 0, 0};
static int16_t            g_xinput_ly[4]     = {0, 0, 0, 0};
static int16_t            g_xinput_rx[4]     = {0, 0, 0, 0};
static int16_t            g_xinput_ry[4]     = {0, 0, 0, 0};
static uint8_t            g_xinput_lt[4]     = {0, 0, 0, 0};
static uint8_t            g_xinput_rt[4]     = {0, 0, 0, 0};
static Uint64             g_xinput_rumble_end[4] = {0, 0, 0, 0};
static bool               g_xinput_rumbling[4]   = {false, false, false, false};
static Uint64             g_xinput_next_scan = 0;

static void init_win_xinput(void) {
    if (g_xinput_probed) return;
    g_xinput_probed = true;
    static const char * const k_dlls[3] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3; i++) {
        HINSTANCE h = LoadLibraryA(k_dlls[i]);
        if (h) {
            g_xinput_get_state = (PFN_XInputGetState)GetProcAddress(h, "XInputGetState");
            g_xinput_set_state = (PFN_XInputSetState)GetProcAddress(h, "XInputSetState");
            if (g_xinput_get_state) break;
        }
    }
}

static void win_push_pad_btn(int slot, int btn, bool down) {
    Uint8 want = down ? 1 : 0;
    if (g_xinput_btns[slot][btn] == want) return;
    g_xinput_btns[slot][btn] = want;
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    ev.cbutton.which  = (SDL_JoystickID)slot;
    ev.cbutton.button = (Uint8)btn;
    ev.cbutton.state  = down ? SDL_PRESSED : SDL_RELEASED;
    SDL_PushEvent(&ev);
}

static void win_push_pad_axis(int slot, int axis, int16_t val) {
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_CONTROLLERAXISMOTION;
    ev.caxis.which = (SDL_JoystickID)slot;
    ev.caxis.axis  = (Uint8)axis;
    ev.caxis.value = val;
    SDL_PushEvent(&ev);
}

static void poll_win_xinput(void) {
    init_win_xinput();
    if (!g_xinput_get_state) return;
    Uint64 now_ms = SDL_GetTicks64();
    bool do_scan = (now_ms >= g_xinput_next_scan);
    if (do_scan) g_xinput_next_scan = now_ms + 500ULL;

    for (int i = 0; i < 4; i++) {
        if (!g_xinput_conn[i] && !do_scan) continue;
        HG_XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        bool ok = (g_xinput_get_state((DWORD)i, &st) == 0);
        if (ok != g_xinput_conn[i]) {
            g_xinput_conn[i] = ok;
            SDL_Event dev_ev;
            memset(&dev_ev, 0, sizeof(dev_ev));
            dev_ev.type = ok ? SDL_CONTROLLERDEVICEADDED : SDL_CONTROLLERDEVICEREMOVED;
            dev_ev.cdevice.which = i;
            SDL_PushEvent(&dev_ev);
        }
        if (!ok) continue;
        WORD b = st.Gamepad.wButtons;
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_DPAD_UP,       (b & 0x0001) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_DPAD_DOWN,     (b & 0x0002) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_DPAD_LEFT,     (b & 0x0004) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,    (b & 0x0008) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_START,         (b & 0x0010) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_BACK,          (b & 0x0020) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_LEFTSTICK,     (b & 0x0040) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_RIGHTSTICK,    (b & 0x0080) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,  (b & 0x0100) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, (b & 0x0200) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_GUIDE,         (b & 0x0400) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_A,             (b & 0x1000) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_B,             (b & 0x2000) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_X,             (b & 0x4000) != 0);
        win_push_pad_btn(i, SDL_CONTROLLER_BUTTON_Y,             (b & 0x8000) != 0);

        int16_t ly_inv = (st.Gamepad.sThumbLY == -32768) ? 32767 : (int16_t)(-st.Gamepad.sThumbLY);
        int16_t ry_inv = (st.Gamepad.sThumbRY == -32768) ? 32767 : (int16_t)(-st.Gamepad.sThumbRY);
        if (st.Gamepad.sThumbLX != g_xinput_lx[i]) { g_xinput_lx[i] = st.Gamepad.sThumbLX; win_push_pad_axis(i, SDL_CONTROLLER_AXIS_LEFTX,  st.Gamepad.sThumbLX); }
        if (ly_inv              != g_xinput_ly[i]) { g_xinput_ly[i] = ly_inv;              win_push_pad_axis(i, SDL_CONTROLLER_AXIS_LEFTY,  ly_inv); }
        if (st.Gamepad.sThumbRX != g_xinput_rx[i]) { g_xinput_rx[i] = st.Gamepad.sThumbRX; win_push_pad_axis(i, SDL_CONTROLLER_AXIS_RIGHTX, st.Gamepad.sThumbRX); }
        if (ry_inv              != g_xinput_ry[i]) { g_xinput_ry[i] = ry_inv;              win_push_pad_axis(i, SDL_CONTROLLER_AXIS_RIGHTY, ry_inv); }
        if (st.Gamepad.bLeftTrigger  != g_xinput_lt[i]) { g_xinput_lt[i] = st.Gamepad.bLeftTrigger;  win_push_pad_axis(i, SDL_CONTROLLER_AXIS_TRIGGERLEFT,  (int16_t)(st.Gamepad.bLeftTrigger * 128)); }
        if (st.Gamepad.bRightTrigger != g_xinput_rt[i]) { g_xinput_rt[i] = st.Gamepad.bRightTrigger; win_push_pad_axis(i, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, (int16_t)(st.Gamepad.bRightTrigger * 128)); }
        if (g_xinput_rumbling[i] && now_ms >= g_xinput_rumble_end[i]) {
            g_xinput_rumbling[i] = false;
            if (g_xinput_set_state) {
                HG_XINPUT_VIBRATION vib = {0, 0};
                g_xinput_set_state((DWORD)i, &vib);
            }
        }
    }
}

int SDL_NumJoysticks(void) {
    init_win_xinput();
    int cnt = 0;
    for (int i = 0; i < 4; i++) {
        HG_XINPUT_STATE st;
        if (g_xinput_get_state && g_xinput_get_state((DWORD)i, &st) == 0) {
            g_xinput_conn[i] = true;
            cnt = i + 1;
        }
    }
    return cnt;
}
SDL_bool SDL_IsGameController(int joystick_index) {
    return (joystick_index >= 0 && joystick_index < 4 && g_xinput_conn[joystick_index]) ? SDL_TRUE : SDL_FALSE;
}
SDL_GameController *SDL_GameControllerOpen(int joystick_index) {
    if (joystick_index < 0 || joystick_index >= 4 || !g_xinput_conn[joystick_index]) return NULL;
    return (SDL_GameController *)(HG_ULONG_PTR)(joystick_index + 1);
}
void SDL_GameControllerClose(SDL_GameController *gamecontroller) {
    int slot = (int)((HG_ULONG_PTR)gamecontroller) - 1;
    if (slot >= 0 && slot < 4 && g_xinput_rumbling[slot] && g_xinput_set_state) {
        HG_XINPUT_VIBRATION vib = {0, 0};
        g_xinput_set_state((DWORD)slot, &vib);
        g_xinput_rumbling[slot] = false;
    }
}
int SDL_GameControllerRumble(SDL_GameController *gamecontroller, Uint16 low_frequency_rumble, Uint16 high_frequency_rumble, Uint32 duration_ms) {
    init_win_xinput();
    int slot = (int)((HG_ULONG_PTR)gamecontroller) - 1;
    if (!g_xinput_set_state || slot < 0 || slot >= 4 || !g_xinput_conn[slot]) return -1;
    if (duration_ms == 0 || (low_frequency_rumble == 0 && high_frequency_rumble == 0)) {
        HG_XINPUT_VIBRATION vib = {0, 0};
        g_xinput_set_state((DWORD)slot, &vib);
        g_xinput_rumbling[slot] = false;
        return 0;
    }
    HG_XINPUT_VIBRATION vib = { low_frequency_rumble, high_frequency_rumble };
    if (g_xinput_set_state((DWORD)slot, &vib) != 0) return -1;
    g_xinput_rumble_end[slot] = SDL_GetTicks64() + (Uint64)duration_ms;
    g_xinput_rumbling[slot]   = true;
    return 0;
}
Uint8 SDL_GameControllerGetButton(SDL_GameController *gamecontroller, SDL_GameControllerButton button) {
    int slot = (int)((HG_ULONG_PTR)gamecontroller) - 1;
    if (slot < 0 || slot >= 4 || button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) return 0;
    return g_xinput_btns[slot][button];
}
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *gamecontroller) { return (SDL_Joystick *)gamecontroller; }
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *joystick) {
    return (SDL_JoystickID)((int)((HG_ULONG_PTR)joystick) - 1);
}

/* SDL2 Audio Device API backed by Event-Driven Win32 WinMM WaveOut (4x 1024-frame ring buffers) */
#define WAVEOUT_BUFS  4
#define WAVEOUT_BYTES 4096

static HWAVEOUT             g_hwo = NULL;
static HANDLE               g_audio_event = NULL;
static HG_CRITICAL_SECTION  g_audio_cs;
static bool                 g_audio_cs_init = false;
static WAVEHDR              g_whdr[WAVEOUT_BUFS];
static uint8_t              g_wbuf[WAVEOUT_BUFS][WAVEOUT_BYTES];
static SDL_AudioCallback    g_audio_cb = NULL;
static void                *g_audio_ud = NULL;
static volatile bool        g_audio_running = false;
static volatile bool        g_audio_paused  = true;
static HANDLE               g_audio_thread  = NULL;

static DWORD win_audio_thread(void *arg) {
    (void)arg;
    while (g_audio_running) {
        bool did_work = false;
        for (int i = 0; i < WAVEOUT_BUFS; i++) {
            if (g_whdr[i].dwFlags & WHDR_DONE) {
                if (!g_audio_paused && g_audio_cb) {
                    EnterCriticalSection(&g_audio_cs);
                    g_audio_cb(g_audio_ud, g_wbuf[i], WAVEOUT_BYTES);
                    LeaveCriticalSection(&g_audio_cs);
                } else {
                    memset(g_wbuf[i], 0, WAVEOUT_BYTES);
                }
                g_whdr[i].dwFlags &= ~WHDR_DONE;
                waveOutWrite(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
                did_work = true;
            }
        }
        if (!did_work && g_audio_running) {
            WaitForSingleObject(g_audio_event, 8);
        }
    }
    return 0;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired,
                                      SDL_AudioSpec *obtained, int allowed_changes) {
    (void)device; (void)iscapture; (void)allowed_changes;
    if (!desired) return 0;
    if (obtained) *obtained = *desired;
    if (!g_audio_cs_init) {
        InitializeCriticalSection(&g_audio_cs);
        g_audio_cs_init = true;
    }
    g_audio_cb = desired->callback;
    g_audio_ud = desired->userdata;
    g_audio_paused = true;

    g_audio_event = CreateEventA(NULL, 0, 0, NULL);

    WAVEFORMATEX wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag      = WAVE_FORMAT_PCM;
    wfx.nChannels       = desired->channels;
    wfx.nSamplesPerSec  = (DWORD)desired->freq;
    wfx.wBitsPerSample  = 16;
    wfx.nBlockAlign     = (WORD)(wfx.nChannels * (wfx.wBitsPerSample / 8));
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    DWORD flags = g_audio_event ? CALLBACK_EVENT : 0;
    if (waveOutOpen(&g_hwo, WAVE_MAPPER, &wfx, (HG_ULONG_PTR)g_audio_event, 0, flags) != 0 || !g_hwo) {
        if (g_audio_event) { CloseHandle(g_audio_event); g_audio_event = NULL; }
        return 0;
    }
    for (int i = 0; i < WAVEOUT_BUFS; i++) {
        memset((void *)&g_whdr[i], 0, sizeof(WAVEHDR));
        memset(g_wbuf[i], 0, WAVEOUT_BYTES);
        g_whdr[i].lpData         = (char *)g_wbuf[i];
        g_whdr[i].dwBufferLength = WAVEOUT_BYTES;
        waveOutPrepareHeader(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
        g_whdr[i].dwFlags |= WHDR_DONE;
    }
    g_audio_running = true;
    DWORD tid = 0;
    g_audio_thread = CreateThread(NULL, 0, win_audio_thread, NULL, 0, &tid);
    return 1;
}
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) {
    (void)dev;
    g_audio_paused = (pause_on != 0);
    if (!g_audio_paused && g_audio_event) SetEvent(g_audio_event);
}
void SDL_LockAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    if (g_audio_cs_init) EnterCriticalSection(&g_audio_cs);
}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    if (g_audio_cs_init) LeaveCriticalSection(&g_audio_cs);
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    if (g_audio_running) {
        g_audio_running = false;
        if (g_audio_event) SetEvent(g_audio_event);
        if (g_audio_thread) {
            WaitForSingleObject(g_audio_thread, 500);
            CloseHandle(g_audio_thread);
            g_audio_thread = NULL;
        }
    }
    if (g_hwo) {
        waveOutReset(g_hwo);
        for (int i = 0; i < WAVEOUT_BUFS; i++) {
            waveOutUnprepareHeader(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
        }
        waveOutClose(g_hwo);
        g_hwo = NULL;
    }
    if (g_audio_event) {
        CloseHandle(g_audio_event);
        g_audio_event = NULL;
    }
    if (g_audio_cs_init) {
        DeleteCriticalSection(&g_audio_cs);
        g_audio_cs_init = false;
    }
}
