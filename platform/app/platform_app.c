#include "platform_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <gl/GL.h>
#include <mmsystem.h>
#else
#include <unistd.h>
#if defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#endif
#endif

struct PlatformApp {
    PlatformAppConfig cfg;
    PlatformInputState input;
    bool should_quit;

    PlatformAudioCallback audio_cb;
    void *audio_userdata;
    uint32_t audio_sample_rate;
    bool audio_running;

    PlatformMicCallback mic_cb;
    void *mic_userdata;
    bool mic_running;

#ifdef _WIN32
    HWND hwnd;
    HDC hdc;
    HGLRC hglrc;
    int client_w;
    int client_h;
    bool timer_period_active;

#define PLATFORM_WAVE_BUFS   4
#define PLATFORM_WAVE_FRAMES 2048

    HWAVEOUT wave_out;
    WAVEHDR wave_hdr[PLATFORM_WAVE_BUFS];
    int16_t wave_buf[PLATFORM_WAVE_BUFS][PLATFORM_WAVE_FRAMES * 2];
    HANDLE wave_event;
    HANDLE wave_thread;
    volatile LONG wave_stop;
    bool wave_open;

    HWAVEIN wave_in;
    WAVEHDR mic_hdr[2];
    int16_t mic_buf[2][512];
    bool mic_open;
#else
    int client_w;
    int client_h;
#if defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
    Display *x_dpy;
    Window x_win;
    Colormap x_cmap;
    GLXContext x_glx;
    Atom x_wm_delete;
#endif
#endif
};

uint64_t platform_time_us(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    uint64_t q = (uint64_t)now.QuadPart / (uint64_t)freq.QuadPart;
    uint64_t r = (uint64_t)now.QuadPart % (uint64_t)freq.QuadPart;
    return q * 1000000ULL + (r * 1000000ULL) / (uint64_t)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000ULL);
#endif
}

void platform_sleep_ms(uint32_t ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    usleep(ms * 1000u);
#endif
}

void platform_sleep_until_us(uint64_t target_us) {
    uint64_t now = platform_time_us();
    if (now >= target_us) return;

    /* Coarse OS sleep while > 2ms remain, then sub-millisecond spin-wait for exact pacing. */
    while (now + 2000ULL < target_us) {
        uint32_t sleep_ms = (uint32_t)((target_us - now - 1500ULL) / 1000ULL);
        if (sleep_ms == 0u) break;
        platform_sleep_ms(sleep_ms);
        now = platform_time_us();
    }
    while (platform_time_us() < target_us) {
        /* Yield CPU hint on spin */
#if defined(_WIN32)
        YieldProcessor();
#elif defined(__x86_64__) || defined(__i386__)
        __asm__ volatile("pause" ::: "memory");
#endif
    }
}

void platform_rtc_get_time(int64_t offset_seconds, PlatformRtcTime *out) {
    if (!out) {
        return;
    }
    time_t t = time(NULL) + (time_t)offset_seconds;
    struct tm lt;
#ifdef _WIN32
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    out->year = (uint16_t)(lt.tm_year + 1900);
    out->month = (uint8_t)(lt.tm_mon + 1);
    out->day = (uint8_t)lt.tm_mday;
    out->weekday = (uint8_t)lt.tm_wday;
    out->hour = (uint8_t)lt.tm_hour;
    out->minute = (uint8_t)lt.tm_min;
    out->second = (uint8_t)lt.tm_sec;
}

#if defined(_WIN32) || (defined(__linux__) && defined(NINTENDOGS_HAVE_X11))
static void update_touch_from_mouse(PlatformApp *app, int mx, int my, bool down) {
    app->input.touch_down = down;
    if (app->client_w <= 0 || app->client_h <= 0) {
        return;
    }
    int rx = 0, ry = 0, rw = app->client_w, rh = app->client_h;
    if (app->cfg.layout == PLATFORM_LAYOUT_STACKED) {
        int sw = 256, sh = 384;
        int fw, fh, fx, fy;
        if (app->client_w * sh > app->client_h * sw) {
            fh = app->client_h;
            fw = (fh * sw) / sh;
            fx = (app->client_w - fw) / 2;
            fy = 0;
        } else {
            fw = app->client_w;
            fh = (fw * sh) / sw;
            fx = 0;
            fy = (app->client_h - fh) / 2;
        }
        int half_h = fh / 2;
        rx = fx;
        ry = fy + half_h;
        rw = fw;
        rh = fh - half_h;
    } else if (app->cfg.layout == PLATFORM_LAYOUT_SIDE_BY_SIDE) {
        int sw = 512, sh = 192;
        int fw, fh, fx, fy;
        if (app->client_w * sh > app->client_h * sw) {
            fh = app->client_h;
            fw = (fh * sw) / sh;
            fx = (app->client_w - fw) / 2;
            fy = 0;
        } else {
            fw = app->client_w;
            fh = (fw * sh) / sw;
            fx = 0;
            fy = (app->client_h - fh) / 2;
        }
        int half_w = fw / 2;
        rx = fx + half_w;
        ry = fy;
        rw = fw - half_w;
        rh = fh;
    }
    if (rw <= 0) rw = 1;
    if (rh <= 0) rh = 1;
    int tx = ((mx - rx) * 256) / rw;
    int ty = ((my - ry) * 192) / rh;
    if (tx < 0) tx = 0;
    if (tx > 255) tx = 255;
    if (ty < 0) ty = 0;
    if (ty > 191) ty = 191;
    app->input.touch_x = (uint16_t)tx;
    app->input.touch_y = (uint16_t)ty;
}
#endif

#ifdef _WIN32
static uint16_t map_vk_to_ds_key(WPARAM vk) {
    switch (vk) {
        case 'Z': return PLATFORM_KEY_A;
        case 'X': return PLATFORM_KEY_B;
        case 'A': return PLATFORM_KEY_Y;
        case 'S': return PLATFORM_KEY_X;
        case 'Q': return PLATFORM_KEY_L;
        case 'W': return PLATFORM_KEY_R;
        case VK_RETURN: return PLATFORM_KEY_START;
        case VK_F1:
        case VK_TAB:
        case VK_RSHIFT:
        case VK_SHIFT: return PLATFORM_KEY_SELECT;
        case VK_UP: return PLATFORM_KEY_UP;
        case VK_DOWN: return PLATFORM_KEY_DOWN;
        case VK_LEFT: return PLATFORM_KEY_LEFT;
        case VK_RIGHT: return PLATFORM_KEY_RIGHT;
        default: return 0;
    }
}

static LRESULT CALLBACK platform_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    PlatformApp *app = (PlatformApp *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            if (app) {
                app->should_quit = true;
            }
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            if (app) {
                app->client_w = LOWORD(lp);
                app->client_h = HIWORD(lp);
            }
            return 0;
        case WM_KEYDOWN:
            if (app) {
                if (wp == VK_ESCAPE) {
                    app->should_quit = true;
                }
                app->input.keys_held |= map_vk_to_ds_key(wp);
            }
            return 0;
        case WM_KEYUP:
            if (app) {
                app->input.keys_held &= (uint16_t)~map_vk_to_ds_key(wp);
            }
            return 0;
        case WM_CHAR:
            if (app) {
                unsigned int ch = (unsigned int)wp;
                if (ch == 8u) {
                    app->input.text_backspace = true;
                } else if (ch == 13u) {
                    app->input.text_enter = true;
                } else if (ch >= 32u && ch <= 126u && app->input.text_len < sizeof(app->input.text_input) - 1u) {
                    app->input.text_input[app->input.text_len++] = (char)ch;
                    app->input.text_input[app->input.text_len] = '\0';
                }
            }
            return 0;
        case WM_KILLFOCUS:
            if (app) {
                app->input.keys_held = 0;
                app->input.touch_down = false;
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (app) {
                SetCapture(hwnd);
                update_touch_from_mouse(app, (short)LOWORD(lp), (short)HIWORD(lp), true);
            }
            return 0;
        case WM_LBUTTONUP:
            if (app) {
                ReleaseCapture();
                update_touch_from_mouse(app, (short)LOWORD(lp), (short)HIWORD(lp), false);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (app && (wp & MK_LBUTTON)) {
                update_touch_from_mouse(app, (short)LOWORD(lp), (short)HIWORD(lp), true);
            }
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}
#endif

#ifdef _WIN32
typedef BOOL (WINAPI *FnWglChoosePixelFormatARB)(HDC, const int *, const FLOAT *, UINT, int *, UINT *);
typedef BOOL (WINAPI *FnWglSwapIntervalEXT)(int);

static int probe_win32_msaa_pixel_format(HINSTANCE hinst, HDC target_hdc) {
    WNDCLASSA dwc = {0};
    dwc.style = CS_OWNDC;
    dwc.lpfnWndProc = DefWindowProcA;
    dwc.hInstance = hinst;
    dwc.lpszClassName = "NintendogsGlProbeWnd";
    RegisterClassA(&dwc);

    HWND dummy = CreateWindowExA(0, dwc.lpszClassName, "", WS_OVERLAPPEDWINDOW,
                                 0, 0, 1, 1, NULL, NULL, hinst, NULL);
    if (!dummy) return 0;

    HDC dhdc = GetDC(dummy);
    PIXELFORMATDESCRIPTOR dpfd = {0};
    dpfd.nSize = sizeof(dpfd);
    dpfd.nVersion = 1;
    dpfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    dpfd.iPixelType = PFD_TYPE_RGBA;
    dpfd.cColorBits = 32;
    dpfd.cDepthBits = 24;
    int dpf = ChoosePixelFormat(dhdc, &dpfd);
    int msaa_pf = 0;

    if (dpf != 0 && SetPixelFormat(dhdc, dpf, &dpfd)) {
        HGLRC drc = wglCreateContext(dhdc);
        if (drc && wglMakeCurrent(dhdc, drc)) {
            FnWglChoosePixelFormatARB fn_choose =
                (FnWglChoosePixelFormatARB)(void *)wglGetProcAddress("wglChoosePixelFormatARB");
            if (fn_choose) {
                const int attribs[] = {
                    0x2001, 1,      /* WGL_DRAW_TO_WINDOW_ARB */
                    0x2010, 1,      /* WGL_SUPPORT_OPENGL_ARB */
                    0x2011, 1,      /* WGL_DOUBLE_BUFFER_ARB */
                    0x2013, 0x202B, /* WGL_PIXEL_TYPE_ARB = WGL_TYPE_RGBA_ARB */
                    0x2014, 32,     /* WGL_COLOR_BITS_ARB */
                    0x2022, 24,     /* WGL_DEPTH_BITS_ARB */
                    0x2023, 8,      /* WGL_STENCIL_BITS_ARB */
                    0x2041, 1,      /* WGL_SAMPLE_BUFFERS_ARB */
                    0x2042, 4,      /* WGL_SAMPLES_ARB = 4x MSAA */
                    0
                };
                int chosen = 0;
                UINT num_fmts = 0;
                if (fn_choose(target_hdc, attribs, NULL, 1, &chosen, &num_fmts) && num_fmts > 0) {
                    msaa_pf = chosen;
                }
            }
            wglMakeCurrent(NULL, NULL);
            wglDeleteContext(drc);
        }
    }
    ReleaseDC(dummy, dhdc);
    DestroyWindow(dummy);
    UnregisterClassA(dwc.lpszClassName, hinst);
    return msaa_pf;
}
#endif

PlatformApp *platform_app_create(const PlatformAppConfig *cfg) {
    PlatformApp *app = (PlatformApp *)calloc(1, sizeof(PlatformApp));
    if (!app) {
        return NULL;
    }
    if (cfg) {
        app->cfg = *cfg;
    } else {
        app->cfg.title = "Nintendogs Decrypted";
        app->cfg.width = 1280;
        app->cfg.height = 720;
        app->cfg.layout = PLATFORM_LAYOUT_WIDESCREEN_PIP;
        app->cfg.headless = false;
    }
    if (app->cfg.width <= 0) app->cfg.width = 1280;
    if (app->cfg.height <= 0) app->cfg.height = 720;
    if (!app->cfg.title) app->cfg.title = "Nintendogs Decrypted";

#ifdef _WIN32
    if (!app->cfg.headless) {
        HINSTANCE hinst = GetModuleHandleA(NULL);
        WNDCLASSA wc = {0};
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = platform_wnd_proc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "NintendogsDecryptedWnd";
        RegisterClassA(&wc);

        RECT r = {0, 0, app->cfg.width, app->cfg.height};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        app->hwnd = CreateWindowExA(
            0, wc.lpszClassName, app->cfg.title,
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            CW_USEDEFAULT, CW_USEDEFAULT,
            r.right - r.left, r.bottom - r.top,
            NULL, NULL, hinst, NULL);
        if (!app->hwnd) {
            free(app);
            return NULL;
        }
        SetWindowLongPtrA(app->hwnd, GWLP_USERDATA, (LONG_PTR)app);
        app->client_w = app->cfg.width;
        app->client_h = app->cfg.height;

        app->hdc = GetDC(app->hwnd);
        if (timeBeginPeriod(1) == TIMERR_NOERROR) {
            app->timer_period_active = true;
        }
        PIXELFORMATDESCRIPTOR pfd = {0};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 24;
        pfd.cStencilBits = 8;
        int pf = probe_win32_msaa_pixel_format(hinst, app->hdc);
        if (pf != 0) {
            DescribePixelFormat(app->hdc, pf, sizeof(pfd), &pfd);
        } else {
            pf = ChoosePixelFormat(app->hdc, &pfd);
        }
        if (pf != 0 && SetPixelFormat(app->hdc, pf, &pfd)) {
            app->hglrc = wglCreateContext(app->hdc);
            if (app->hglrc) {
                wglMakeCurrent(app->hdc, app->hglrc);
            }
        }
    }
#else
    app->client_w = app->cfg.width;
    app->client_h = app->cfg.height;
#if defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
    if (!app->cfg.headless) {
        app->x_dpy = XOpenDisplay(NULL);
        if (app->x_dpy) {
            int screen = DefaultScreen(app->x_dpy);
            int attribs[] = { GLX_RGBA, GLX_DEPTH_SIZE, 24, GLX_DOUBLEBUFFER, None };
            XVisualInfo *vi = glXChooseVisual(app->x_dpy, screen, attribs);
            if (vi) {
                app->x_cmap = XCreateColormap(app->x_dpy, RootWindow(app->x_dpy, vi->screen), vi->visual, AllocNone);
                XSetWindowAttributes swa;
                swa.colormap = app->x_cmap;
                swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask |
                                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                                 StructureNotifyMask;
                app->x_win = XCreateWindow(app->x_dpy, RootWindow(app->x_dpy, vi->screen),
                                           0, 0, (unsigned)app->cfg.width, (unsigned)app->cfg.height,
                                           0, vi->depth, InputOutput, vi->visual,
                                           CWColormap | CWEventMask, &swa);
                XStoreName(app->x_dpy, app->x_win, app->cfg.title);
                app->x_wm_delete = XInternAtom(app->x_dpy, "WM_DELETE_WINDOW", False);
                XSetWMProtocols(app->x_dpy, app->x_win, &app->x_wm_delete, 1);
                XMapWindow(app->x_dpy, app->x_win);
                app->x_glx = glXCreateContext(app->x_dpy, vi, NULL, GL_TRUE);
                if (app->x_glx) glXMakeCurrent(app->x_dpy, app->x_win, app->x_glx);
                XFree(vi);
            }
        }
    }
#endif
#endif
    return app;
}

void platform_app_destroy(PlatformApp *app) {
    if (!app) {
        return;
    }
    platform_app_mic_stop(app);
    platform_app_audio_stop(app);
#ifdef _WIN32
    if (app->timer_period_active) {
        timeEndPeriod(1);
        app->timer_period_active = false;
    }
    if (app->hglrc) {
        wglMakeCurrent(NULL, NULL);
        wglDeleteContext(app->hglrc);
    }
    if (app->hdc && app->hwnd) {
        ReleaseDC(app->hwnd, app->hdc);
    }
    if (app->hwnd) {
        DestroyWindow(app->hwnd);
    }
#elif defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
    if (app->x_dpy) {
        if (app->x_glx) {
            glXMakeCurrent(app->x_dpy, None, NULL);
            glXDestroyContext(app->x_dpy, app->x_glx);
        }
        if (app->x_win) XDestroyWindow(app->x_dpy, app->x_win);
        if (app->x_cmap) XFreeColormap(app->x_dpy, app->x_cmap);
        XCloseDisplay(app->x_dpy);
    }
#endif
    free(app);
}

bool platform_app_poll(PlatformApp *app) {
    if (!app || app->should_quit) {
        return false;
    }
    app->input.text_len = 0;
    app->input.text_input[0] = '\0';
    app->input.text_backspace = false;
    app->input.text_enter = false;
#ifdef _WIN32
    if (!app->cfg.headless && app->hwnd) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                app->should_quit = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    if (app->mic_open && app->mic_running && app->mic_cb) {
        for (int i = 0; i < 2; ++i) {
            if (app->mic_hdr[i].dwFlags & WHDR_DONE) {
                size_t got = app->mic_hdr[i].dwBytesRecorded / sizeof(int16_t);
                if (got > 0u) app->mic_cb(app->mic_buf[i], got, app->mic_userdata);
                waveInAddBuffer(app->wave_in, &app->mic_hdr[i], sizeof(WAVEHDR));
            }
        }
    }
#elif defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
    if (!app->cfg.headless && app->x_dpy) {
        while (XPending(app->x_dpy) > 0) {
            XEvent ev;
            XNextEvent(app->x_dpy, &ev);
            if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == app->x_wm_delete) {
                app->should_quit = true;
            } else if (ev.type == ConfigureNotify) {
                app->client_w = ev.xconfigure.width;
                app->client_h = ev.xconfigure.height;
            } else if (ev.type == KeyPress) {
                char buf[8] = {0};
                KeySym ks = 0;
                int n = XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &ks, NULL);
                if (ks == XK_Escape) app->should_quit = true;
                else if (ks == XK_BackSpace) app->input.text_backspace = true;
                else if (ks == XK_Return) { app->input.text_enter = true; app->input.keys_held |= PLATFORM_KEY_START; }
                else if (ks == XK_Up) app->input.keys_held |= PLATFORM_KEY_UP;
                else if (ks == XK_Down) app->input.keys_held |= PLATFORM_KEY_DOWN;
                else if (ks == XK_Left) app->input.keys_held |= PLATFORM_KEY_LEFT;
                else if (ks == XK_Right) app->input.keys_held |= PLATFORM_KEY_RIGHT;
                else if (ks == XK_F1 || ks == XK_Tab || ks == XK_Shift_L || ks == XK_Shift_R) app->input.keys_held |= PLATFORM_KEY_SELECT;
                else if (ks == XK_z || ks == XK_Z) app->input.keys_held |= PLATFORM_KEY_A;
                else if (ks == XK_x || ks == XK_X) app->input.keys_held |= PLATFORM_KEY_B;
                else if (ks == XK_a || ks == XK_A) app->input.keys_held |= PLATFORM_KEY_Y;
                else if (ks == XK_s || ks == XK_S) app->input.keys_held |= PLATFORM_KEY_X;
                else if (ks == XK_q || ks == XK_Q) app->input.keys_held |= PLATFORM_KEY_L;
                else if (ks == XK_w || ks == XK_W) app->input.keys_held |= PLATFORM_KEY_R;
                if (n == 1 && buf[0] >= 32 && buf[0] <= 126 &&
                    app->input.text_len < sizeof(app->input.text_input) - 1u) {
                    app->input.text_input[app->input.text_len++] = buf[0];
                    app->input.text_input[app->input.text_len] = '\0';
                }
            } else if (ev.type == KeyRelease) {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                if (ks == XK_Return) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_START;
                else if (ks == XK_Up) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_UP;
                else if (ks == XK_Down) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_DOWN;
                else if (ks == XK_Left) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_LEFT;
                else if (ks == XK_Right) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_RIGHT;
                else if (ks == XK_F1 || ks == XK_Tab || ks == XK_Shift_L || ks == XK_Shift_R) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_SELECT;
                else if (ks == XK_z || ks == XK_Z) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_A;
                else if (ks == XK_x || ks == XK_X) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_B;
                else if (ks == XK_a || ks == XK_A) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_Y;
                else if (ks == XK_s || ks == XK_S) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_X;
                else if (ks == XK_q || ks == XK_Q) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_L;
                else if (ks == XK_w || ks == XK_W) app->input.keys_held &= (uint16_t)~PLATFORM_KEY_R;
            } else if (ev.type == ButtonPress && ev.xbutton.button == Button1) {
                update_touch_from_mouse(app, ev.xbutton.x, ev.xbutton.y, true);
            } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
                update_touch_from_mouse(app, ev.xbutton.x, ev.xbutton.y, false);
            } else if (ev.type == MotionNotify && app->input.touch_down) {
                update_touch_from_mouse(app, ev.xmotion.x, ev.xmotion.y, true);
            }
        }
    }
#endif
    return !app->should_quit;
}

void platform_app_present(PlatformApp *app) {
    if (!app || app->cfg.headless) {
        return;
    }
#ifdef _WIN32
    if (app->hdc) {
        SwapBuffers(app->hdc);
    }
#elif defined(__linux__) && defined(NINTENDOGS_HAVE_X11)
    if (app->x_dpy && app->x_win) {
        glXSwapBuffers(app->x_dpy, app->x_win);
    }
#endif
}

void platform_app_get_size(const PlatformApp *app, int *out_w, int *out_h) {
    if (!app) return;
    if (out_w) *out_w = (app->client_w > 0) ? app->client_w : app->cfg.width;
    if (out_h) *out_h = (app->client_h > 0) ? app->client_h : app->cfg.height;
}

void platform_app_set_layout(PlatformApp *app, PlatformScreenLayout layout) {
    if (!app) return;
    app->cfg.layout = layout;
}

void platform_app_set_vsync(PlatformApp *app, bool enabled) {
    if (!app || app->cfg.headless) return;
#ifdef _WIN32
    if (app->hglrc) {
        FnWglSwapIntervalEXT fn_swap =
            (FnWglSwapIntervalEXT)(void *)wglGetProcAddress("wglSwapIntervalEXT");
        if (fn_swap) {
            fn_swap(enabled ? 1 : 0);
        }
    }
#else
    (void)enabled;
#endif
}

void platform_app_show_notice(bool headless, const char *title, const char *body) {
    if (!title) title = "Nintendogs Decrypted";
    if (!body) body = "";
#ifdef _WIN32
    if (!headless) {
        MessageBoxA(NULL, body, title, MB_OK | MB_ICONINFORMATION);
        return;
    }
#else
    (void)headless;
#endif
    fprintf(stderr, "[%s] %s\n", title, body);
}

#ifdef _WIN32
/* Dynamic XInput loader (zero extra link dependencies; works with Xbox & Steam Deck controllers). */
typedef struct HostXInputGamepad {
    WORD wButtons;
    BYTE bLeftTrigger;
    BYTE bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
} HostXInputGamepad;

typedef struct HostXInputState {
    DWORD dwPacketNumber;
    HostXInputGamepad Gamepad;
} HostXInputState;

typedef DWORD (WINAPI *FnXInputGetState)(DWORD dwUserIndex, HostXInputState *pState);
static FnXInputGetState g_xinput_get_state = NULL;
static bool g_xinput_probed = false;

static uint16_t poll_xinput_keys(void) {
    if (!g_xinput_probed) {
        g_xinput_probed = true;
        HMODULE mod = LoadLibraryA("xinput1_4.dll");
        if (!mod) mod = LoadLibraryA("xinput9_1_0.dll");
        if (mod) {
            g_xinput_get_state = (FnXInputGetState)(void *)GetProcAddress(mod, "XInputGetState");
        }
    }
    if (!g_xinput_get_state) return 0u;
    HostXInputState st;
    if (g_xinput_get_state(0, &st) != 0) return 0u;

    uint16_t mask = 0u;
    WORD b = st.Gamepad.wButtons;
    if (b & 0x1000) mask |= PLATFORM_KEY_A;
    if (b & 0x2000) mask |= PLATFORM_KEY_B;
    if (b & 0x4000) mask |= PLATFORM_KEY_X;
    if (b & 0x8000) mask |= PLATFORM_KEY_Y;
    if (b & 0x0100) mask |= PLATFORM_KEY_L;
    if (b & 0x0200) mask |= PLATFORM_KEY_R;
    if (b & 0x0010) mask |= PLATFORM_KEY_START;
    if (b & 0x0020) mask |= PLATFORM_KEY_SELECT;
    if ((b & 0x0001) || st.Gamepad.sThumbLY >  14000) mask |= PLATFORM_KEY_UP;
    if ((b & 0x0002) || st.Gamepad.sThumbLY < -14000) mask |= PLATFORM_KEY_DOWN;
    if ((b & 0x0004) || st.Gamepad.sThumbLX < -14000) mask |= PLATFORM_KEY_LEFT;
    if ((b & 0x0008) || st.Gamepad.sThumbLX >  14000) mask |= PLATFORM_KEY_RIGHT;
    return mask;
}
#endif

void platform_app_get_input(const PlatformApp *app, PlatformInputState *out) {
    if (!app || !out) {
        return;
    }
    *out = app->input;
#ifdef _WIN32
    if (!app->cfg.headless) {
        out->keys_held |= poll_xinput_keys();
    }
#endif
}

void platform_app_set_input(PlatformApp *app, const PlatformInputState *in) {
    if (!app || !in) {
        return;
    }
    app->input = *in;
}

#ifdef _WIN32
static DWORD WINAPI platform_wave_thread_proc(LPVOID param) {
    PlatformApp *app = (PlatformApp *)param;
    while (!InterlockedCompareExchange(&app->wave_stop, 0, 0)) {
        WaitForSingleObject(app->wave_event, 50);
        if (InterlockedCompareExchange(&app->wave_stop, 0, 0)) break;
        for (int i = 0; i < PLATFORM_WAVE_BUFS; ++i) {
            if (app->wave_hdr[i].dwFlags & WHDR_DONE) {
                memset(app->wave_buf[i], 0, sizeof(app->wave_buf[i]));
                if (app->audio_cb) {
                    app->audio_cb(app->wave_buf[i], PLATFORM_WAVE_FRAMES, app->audio_userdata);
                }
                waveOutWrite(app->wave_out, &app->wave_hdr[i], sizeof(WAVEHDR));
            }
        }
    }
    return 0;
}
#endif

bool platform_app_audio_start(PlatformApp *app, uint32_t sample_rate, PlatformAudioCallback cb, void *userdata) {
    if (!app || sample_rate == 0 || !cb) {
        return false;
    }
    app->audio_sample_rate = sample_rate;
    app->audio_cb = cb;
    app->audio_userdata = userdata;
    app->audio_running = true;

#ifdef _WIN32
    if (!app->cfg.headless && !app->wave_open) {
        WAVEFORMATEX wf;
        memset(&wf, 0, sizeof(wf));
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 2;
        wf.nSamplesPerSec = sample_rate;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = (WORD)(wf.nChannels * (wf.wBitsPerSample / 8));
        wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

        app->wave_event = CreateEventA(NULL, FALSE, FALSE, NULL);
        app->wave_stop = 0;
        if (app->wave_event &&
            waveOutOpen(&app->wave_out, WAVE_MAPPER, &wf,
                        (DWORD_PTR)app->wave_event, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR) {
            app->wave_open = true;
            for (int i = 0; i < PLATFORM_WAVE_BUFS; ++i) {
                memset(&app->wave_hdr[i], 0, sizeof(WAVEHDR));
                memset(app->wave_buf[i], 0, sizeof(app->wave_buf[i]));
                app->wave_hdr[i].lpData = (LPSTR)app->wave_buf[i];
                app->wave_hdr[i].dwBufferLength = (DWORD)sizeof(app->wave_buf[i]);
                waveOutPrepareHeader(app->wave_out, &app->wave_hdr[i], sizeof(WAVEHDR));
                app->audio_cb(app->wave_buf[i], PLATFORM_WAVE_FRAMES, app->audio_userdata);
                waveOutWrite(app->wave_out, &app->wave_hdr[i], sizeof(WAVEHDR));
            }
            app->wave_thread = CreateThread(NULL, 0, platform_wave_thread_proc, app, 0, NULL);
            if (app->wave_thread) {
                SetThreadPriority(app->wave_thread, THREAD_PRIORITY_ABOVE_NORMAL);
            }
        } else if (app->wave_event) {
            CloseHandle(app->wave_event);
            app->wave_event = NULL;
        }
    }
#endif
    return true;
}

void platform_app_audio_stop(PlatformApp *app) {
    if (!app) {
        return;
    }
#ifdef _WIN32
    if (app->wave_open) {
        InterlockedExchange(&app->wave_stop, 1);
        if (app->wave_event) SetEvent(app->wave_event);
        if (app->wave_thread) {
            WaitForSingleObject(app->wave_thread, 1000);
            CloseHandle(app->wave_thread);
            app->wave_thread = NULL;
        }
        waveOutReset(app->wave_out);
        for (int i = 0; i < PLATFORM_WAVE_BUFS; ++i) {
            waveOutUnprepareHeader(app->wave_out, &app->wave_hdr[i], sizeof(WAVEHDR));
        }
        waveOutClose(app->wave_out);
        if (app->wave_event) {
            CloseHandle(app->wave_event);
            app->wave_event = NULL;
        }
        app->wave_open = false;
    }
#endif
    app->audio_running = false;
    app->audio_cb = NULL;
    app->audio_userdata = NULL;
}

bool platform_app_mic_start(PlatformApp *app, uint32_t sample_rate, PlatformMicCallback cb, void *userdata) {
    if (!app || sample_rate == 0 || !cb) return false;
    app->mic_cb = cb;
    app->mic_userdata = userdata;
    app->mic_running = true;

#ifdef _WIN32
    if (!app->cfg.headless && !app->mic_open) {
        WAVEFORMATEX wf;
        memset(&wf, 0, sizeof(wf));
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 1;
        wf.nSamplesPerSec = sample_rate;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2;
        wf.nAvgBytesPerSec = sample_rate * 2;
        if (waveInOpen(&app->wave_in, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
            app->mic_open = true;
            for (int i = 0; i < 2; ++i) {
                memset(&app->mic_hdr[i], 0, sizeof(WAVEHDR));
                app->mic_hdr[i].lpData = (LPSTR)app->mic_buf[i];
                app->mic_hdr[i].dwBufferLength = (DWORD)sizeof(app->mic_buf[i]);
                waveInPrepareHeader(app->wave_in, &app->mic_hdr[i], sizeof(WAVEHDR));
                waveInAddBuffer(app->wave_in, &app->mic_hdr[i], sizeof(WAVEHDR));
            }
            waveInStart(app->wave_in);
        }
    }
#endif
    return true;
}

void platform_app_mic_stop(PlatformApp *app) {
    if (!app) return;
#ifdef _WIN32
    if (app->mic_open) {
        waveInReset(app->wave_in);
        for (int i = 0; i < 2; ++i) {
            waveInUnprepareHeader(app->wave_in, &app->mic_hdr[i], sizeof(WAVEHDR));
        }
        waveInClose(app->wave_in);
        app->mic_open = false;
    }
#endif
    app->mic_running = false;
    app->mic_cb = NULL;
    app->mic_userdata = NULL;
}
