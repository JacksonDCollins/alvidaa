/* SPDX-License-Identifier: MIT
 * Minimal native ARMv7 DirectFB starter app for alvidaa Lane 4 sideloading.
 *
 * Demonstrates:
 *  - Dynamic DirectFB loading via dlopen("libdirectfb-1.4.so.0") using the
 *    repo's clean-room dfb_abi/include/directfb.h header (no vendor headers
 *    or link-time .so stubs required).
 *  - Verified DirectFB slave-process init flags:
 *      session=0, force-slave, no-init-layer, no-sighandler
 *  - Fullscreen 1920x1080 DSPF_ARGB window on display layer 1.
 *  - Remote input from whichever source delivers it first: the DirectFB window
 *    or global key buffers, or the Linux input devices read directly (MTK9655
 *    routes remote keys to the APM-focused app only, so DirectFB delivers none
 *    to a sideloaded app there).
 *  - Optional ALSA chime via dlopen("libasound.so.2") under runAs="ui".
 *  - Clean SIGTERM / Back exit so alvidaa-supervisor resumes Lane 4 cleanly.
 *
 * IMPORTANT: Never call open("/dev/fusion0") + close() directly without
 * FUSION_ENTER — MTK's fusion_mtk kernel driver hits a NULL dereference
 * Oops on close. Always let libdirectfb manage /dev/fusion0.
 */
#define _POSIX_C_SOURCE 200809L

#include "directfb.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

typedef DFBResult (*DFBInitFn)(int *argc, char *(*argv[]));
typedef DFBResult (*DFBSetOptionFn)(const char *name, const char *value);
typedef DFBResult (*DFBCreateFn)(IDirectFB **ret_interface);

/* Optional ALSA chime via dlopen("libasound.so.2") so the binary runs even if
 * audio is busy or ALSA is absent. */
typedef void snd_pcm_t;
typedef unsigned long snd_pcm_uframes_t;
typedef long snd_pcm_sframes_t;
typedef int (*snd_pcm_open_fn)(snd_pcm_t **, const char *, int, int);
typedef int (*snd_pcm_set_params_fn)(snd_pcm_t *, int, int, unsigned int,
                                     unsigned int, int, unsigned int);
typedef snd_pcm_sframes_t (*snd_pcm_writei_fn)(snd_pcm_t *, const void *,
                                               snd_pcm_uframes_t);
typedef int (*snd_pcm_drain_fn)(snd_pcm_t *);
typedef int (*snd_pcm_close_fn)(snd_pcm_t *);

static int play_alsa_chime(double freq_hz) {
    void *lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stdout, "alsa: libasound.so.2 unavailable (%s)\n", dlerror());
        return 0;
    }
    snd_pcm_open_fn pcm_open = (snd_pcm_open_fn)dlsym(lib, "snd_pcm_open");
    snd_pcm_set_params_fn pcm_set_params =
        (snd_pcm_set_params_fn)dlsym(lib, "snd_pcm_set_params");
    snd_pcm_writei_fn pcm_writei =
        (snd_pcm_writei_fn)dlsym(lib, "snd_pcm_writei");
    snd_pcm_drain_fn pcm_drain = (snd_pcm_drain_fn)dlsym(lib, "snd_pcm_drain");
    snd_pcm_close_fn pcm_close = (snd_pcm_close_fn)dlsym(lib, "snd_pcm_close");
    if (!pcm_open || !pcm_set_params || !pcm_writei || !pcm_drain || !pcm_close) {
        dlclose(lib);
        return 0;
    }

    snd_pcm_t *pcm = NULL;
    /* SND_PCM_STREAM_PLAYBACK = 0, SND_PCM_FORMAT_S16_LE = 2,
     * SND_PCM_ACCESS_RW_INTERLEAVED = 3 */
    const char *devs[] = {"default", "plughw:0,0", "hw:0,0"};
    int rc = -1;
    const char *opened = NULL;
    for (size_t i = 0; i < sizeof(devs) / sizeof(devs[0]); ++i) {
        rc = pcm_open(&pcm, devs[i], 0, 0);
        if (rc == 0 && pcm) {
            opened = devs[i];
            break;
        }
        pcm = NULL;
    }
    if (!pcm) {
        fprintf(stdout, "alsa: could not open playback device (rc=%d)\n", rc);
        dlclose(lib);
        return 0;
    }
    const unsigned int rate = 48000;
    rc = pcm_set_params(pcm, 2, 3, 2, rate, 1, 100000);
    if (rc < 0) {
        fprintf(stdout, "alsa: snd_pcm_set_params(%s) failed (rc=%d)\n", opened, rc);
        pcm_close(pcm);
        dlclose(lib);
        return 0;
    }

    const unsigned int frames = rate / 10; /* 100 ms chime */
    int16_t *buf = (int16_t *)malloc((size_t)frames * 2u * sizeof(int16_t));
    if (buf) {
        for (unsigned int i = 0; i < frames; ++i) {
            double env = 1.0 - ((double)i / (double)frames);
            double s = sin(2.0 * 3.14159265358979323846 * freq_hz * (double)i / (double)rate);
            int16_t sample = (int16_t)(s * env * 9000.0);
            buf[i * 2] = sample;
            buf[i * 2 + 1] = sample;
        }
        (void)pcm_writei(pcm, buf, frames);
        (void)pcm_drain(pcm);
        free(buf);
        fprintf(stdout, "alsa: played %.0f Hz chime on %s\n", freq_hz, opened);
    }
    pcm_close(pcm);
    dlclose(lib);
    return 1;
}

typedef struct {
    u8 r, g, b;
} Rgb;

static const Rgb kAccents[] = {
    {56, 189, 248},  /* sky */
    {52, 211, 153},  /* emerald */
    {251, 146, 60},  /* orange */
    {167, 139, 250}, /* violet */
    {244, 114, 182}, /* rose */
};

static void draw_frame(IDirectFBSurface *surface, int width, int height,
                       int cx, int cy, unsigned accent_idx, unsigned presses) {
    const Rgb acc = kAccents[accent_idx % (sizeof(kAccents) / sizeof(kAccents[0]))];
    surface->SetDrawingFlags(surface, DSDRAW_NOFX);
    surface->Clear(surface, 10, 15, 24, 255);

    /* Outer card */
    surface->SetColor(surface, 20, 29, 44, 255);
    surface->FillRectangle(surface, 120, 90, width - 240, height - 180);

    /* Top accent bar */
    surface->SetColor(surface, acc.r, acc.g, acc.b, 255);
    surface->FillRectangle(surface, 120, 90, width - 240, 10);

    /* Palette strip at top */
    for (unsigned i = 0; i < sizeof(kAccents) / sizeof(kAccents[0]); ++i) {
        const Rgb c = kAccents[i];
        int sx = 180 + (int)i * 110;
        if (i == accent_idx % (sizeof(kAccents) / sizeof(kAccents[0]))) {
            surface->SetColor(surface, 248, 250, 252, 255);
            surface->FillRectangle(surface, sx - 6, 144, 84, 52);
        }
        surface->SetColor(surface, c.r, c.g, c.b, 255);
        surface->FillRectangle(surface, sx, 150, 72, 40);
    }

    /* Interactive grid */
    const int gx = 180, gy = 250, gw = width - 360, gh = height - 420;
    surface->SetColor(surface, 13, 19, 30, 255);
    surface->FillRectangle(surface, gx, gy, gw, gh);

    /* Moveable tile controlled by remote arrows */
    const int box_w = 140, box_h = 140;
    int bx = gx + cx;
    int by = gy + cy;
    if (bx < gx + 16) bx = gx + 16;
    if (by < gy + 16) by = gy + 16;
    if (bx + box_w > gx + gw - 16) bx = gx + gw - 16 - box_w;
    if (by + box_h > gy + gh - 16) by = gy + gh - 16 - box_h;

    surface->SetColor(surface, 248, 250, 252, 255);
    surface->FillRectangle(surface, bx - 4, by - 4, box_w + 8, box_h + 8);
    surface->SetColor(surface, acc.r, acc.g, acc.b, 255);
    surface->FillRectangle(surface, bx, by, box_w, box_h);

    /* Activity indicator ticks along the bottom bar (1 per keypress, up to 24) */
    const unsigned ticks = presses > 24 ? 24 : presses;
    for (unsigned i = 0; i < ticks; ++i) {
        surface->SetColor(surface, acc.r, acc.g, acc.b, 255);
        surface->FillRectangle(surface, 180 + (int)i * 40, height - 135, 24, 16);
    }

    surface->Flip(surface, NULL, DSFLIP_WAITFORSYNC);
}

static int handle_symbol(DFBInputDeviceKeySymbol sym, int *cx, int *cy,
                         unsigned *accent, unsigned *presses, int *dirty) {
    const int step = 96;
    switch (sym) {
    case DIKS_CURSOR_LEFT:
        *cx -= step;
        ++(*presses);
        *dirty = 1;
        return 0;
    case DIKS_CURSOR_RIGHT:
        *cx += step;
        ++(*presses);
        *dirty = 1;
        return 0;
    case DIKS_CURSOR_UP:
        *cy -= step;
        ++(*presses);
        *dirty = 1;
        return 0;
    case DIKS_CURSOR_DOWN:
        *cy += step;
        ++(*presses);
        *dirty = 1;
        return 0;
    case DIKS_ENTER:
    case DIKS_OK:
    case DIKS_SELECT:
        ++(*accent);
        ++(*presses);
        *dirty = 1;
        play_alsa_chime(440.0 + (double)((*accent) % 5u) * 80.0);
        return 0;
    case DIKS_BACK:
    case DIKS_ESCAPE:
    case DIKS_EXIT:
    case DIKS_BACKSPACE:
    case DIKS_HOME:
        fprintf(stdout, "input: exit key 0x%x pressed\n", (unsigned)sym);
        return 1;
    default:
        return 0;
    }
}

/* Remote keys can reach this app by three routes, and which ones work depends on
 * the model:
 *  - DirectFB window key events (55A7KAU / MTK9602);
 *  - the global DirectFB key buffer (DICAPS_KEYS);
 *  - the Linux input devices themselves (/dev/input/event*).
 * On 100U7SAU (MTK9655) the TV's app manager (APM) routes remote keys to the app
 * it has focused, which stays the launcher UI while a sideloaded app runs, so
 * neither DirectFB buffer receives a single key; only the input devices do. All
 * three are opened, and keys are taken from the first one that delivers a key,
 * so a TV that reports each key through more than one route does not count it
 * twice. The input devices are read without EVIOCGRAB so the supervisor's
 * double-Home kill switch keeps working. */
enum { KEYS_UNDECIDED = 0, KEYS_WINDOW, KEYS_GLOBAL, KEYS_EVDEV };
static const char *const key_route_name[] = {"undecided", "DirectFB window", "DirectFB global",
                                             "Linux input device"};
static int g_key_route = KEYS_UNDECIDED;
static int g_trace = 0;

static int key_from(int route, unsigned sym, int code) {
    if (g_trace)
        fprintf(stdout, "input: %s key symbol=0x%x code=%d%s\n", key_route_name[route], sym,
                code, g_key_route && g_key_route != route ? " (ignored)" : "");
    if (!g_key_route) {
        g_key_route = route;
        fprintf(stdout, "input: remote keys arrive through the %s route\n", key_route_name[route]);
    }
    return g_key_route == route;
}

#define MAX_KEY_DEVICES 8
static int g_key_fds[MAX_KEY_DEVICES];
static int g_key_fd_count = 0;

static int test_bit(const unsigned char *bits, int bit) {
    return (bits[bit / 8] >> (bit % 8)) & 1;
}

/* Opens every input device that has remote-style keys (arrows and OK/Enter):
 * the IR receiver, a Bluetooth remote or a keyboard. Sensors and pads without
 * those keys are left alone. */
static void open_key_devices(void) {
    for (int n = 0; n < 32 && g_key_fd_count < MAX_KEY_DEVICES; ++n) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", n);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned char keys[KEY_MAX / 8 + 1];
        memset(keys, 0, sizeof(keys));
        char name[96] = "";
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 ||
            !test_bit(keys, KEY_UP) || !test_bit(keys, KEY_DOWN) ||
            !(test_bit(keys, KEY_ENTER) || test_bit(keys, KEY_OK) || test_bit(keys, KEY_SELECT))) {
            close(fd);
            continue;
        }
        (void)ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        fprintf(stdout, "input: reading %s \"%s\"\n", path, name);
        g_key_fds[g_key_fd_count++] = fd;
    }
}

static void close_key_devices(void) {
    for (int i = 0; i < g_key_fd_count; ++i) close(g_key_fds[i]);
    g_key_fd_count = 0;
}

/* dfb_abi/include/directfb.h has no DIKS_NULL */
#define NO_KEY ((DFBInputDeviceKeySymbol)0)

static DFBInputDeviceKeySymbol symbol_for_linux_key(int code) {
    switch (code) {
    case KEY_UP: return DIKS_CURSOR_UP;
    case KEY_DOWN: return DIKS_CURSOR_DOWN;
    case KEY_LEFT: return DIKS_CURSOR_LEFT;
    case KEY_RIGHT: return DIKS_CURSOR_RIGHT;
    case KEY_ENTER: case KEY_KPENTER: case KEY_OK: case KEY_SELECT: return DIKS_ENTER;
    case KEY_BACK: case KEY_ESC: case KEY_EXIT: return DIKS_BACK;
    case KEY_HOME: case KEY_HOMEPAGE: return DIKS_HOME;
    default: return NO_KEY;
    }
}

static int drain_key_devices(int *cx, int *cy, unsigned *accent, unsigned *presses,
                             int *dirty) {
    for (int i = 0; i < g_key_fd_count; ++i) {
        struct input_event ev[16];
        ssize_t got;
        while ((got = read(g_key_fds[i], ev, sizeof(ev))) > 0) {
            for (size_t k = 0; k < (size_t)got / sizeof(ev[0]); ++k) {
                /* value 1 is a press, 2 an auto-repeat (arrows only), 0 a release */
                if (ev[k].type != EV_KEY || ev[k].value == 0) continue;
                DFBInputDeviceKeySymbol sym = symbol_for_linux_key(ev[k].code);
                if (ev[k].value == 2 && (sym < DIKS_CURSOR_LEFT || sym > DIKS_CURSOR_DOWN)) continue;
                if (!key_from(KEYS_EVDEV, (unsigned)sym, ev[k].code)) continue;
                if (sym != NO_KEY && handle_symbol(sym, cx, cy, accent, presses, dirty)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int drain_buffer(IDirectFBEventBuffer *buf, int route, int *cx, int *cy,
                        unsigned *accent, unsigned *presses, int *dirty) {
    if (!buf) return 0;
    for (int i = 0; i < 32; ++i) {
        DFBEvent ev;
        DFBResult r = buf->GetEvent(buf, &ev);
        if (r == DFB_BUFFEREMPTY) return 0;
        if (r != DFB_OK) return 0;
        if (ev.clazz == DFEC_WINDOW) {
            if (ev.window.type == DWET_CLOSE || ev.window.type == DWET_DESTROYED) {
                return 1;
            }
            if (ev.window.type == DWET_KEYDOWN) {
                if (!key_from(route, (unsigned)ev.window.key_symbol, ev.window.key_code)) continue;
                DFBInputDeviceKeySymbol sym = ev.window.key_symbol;
                if (sym == 0 && ev.window.key_code == 28) {
                    sym = DIKS_ENTER;
                }
                if (handle_symbol(sym, cx, cy, accent, presses, dirty)) {
                    return 1;
                }
            }
        } else if (ev.clazz == DFEC_INPUT) {
            if (ev.input.type == DIET_KEYPRESS) {
                if (!key_from(route, (unsigned)ev.input.key_symbol, ev.input.key_code)) continue;
                DFBInputDeviceKeySymbol sym = ev.input.key_symbol;
                if (sym == 0 && (ev.input.flags & DIEF_KEYCODE) && ev.input.key_code == 28) {
                    sym = DIKS_ENTER;
                }
                if (handle_symbol(sym, cx, cy, accent, presses, dirty)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    g_trace = getenv("STARTER_TRACE_KEYS") && !strcmp(getenv("STARTER_TRACE_KEYS"), "1");

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    char cwd[512];
    if (!getcwd(cwd, sizeof(cwd))) snprintf(cwd, sizeof(cwd), "<unknown>");
    fprintf(stdout,
            "native-app-starter: starting uid=%u gid=%u cwd=%s app_id=%s\n",
            (unsigned)getuid(), (unsigned)getgid(), cwd,
            getenv("ALVIDAA_APP_ID") ? getenv("ALVIDAA_APP_ID") : "<unset>");

    void *dfb_lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!dfb_lib) {
        fprintf(stderr, "dlopen(libdirectfb-1.4.so.0) failed: %s\n", dlerror());
        return 2;
    }
    DFBInitFn dfb_init = (DFBInitFn)dlsym(dfb_lib, "DirectFBInit");
    DFBSetOptionFn dfb_set_option = (DFBSetOptionFn)dlsym(dfb_lib, "DirectFBSetOption");
    DFBCreateFn dfb_create = (DFBCreateFn)dlsym(dfb_lib, "DirectFBCreate");
    if (!dfb_init || !dfb_set_option || !dfb_create) {
        fprintf(stderr, "missing DirectFB entry points\n");
        dlclose(dfb_lib);
        return 3;
    }

    int rc = 0;
    IDirectFB *dfb = NULL;
    IDirectFBDisplayLayer *layer = NULL;
    IDirectFBWindow *window = NULL;
    IDirectFBSurface *surface = NULL;
    IDirectFBEventBuffer *win_events = NULL;
    IDirectFBEventBuffer *key_events = NULL;

    if (dfb_init(&argc, &argv) != DFB_OK) {
        fprintf(stderr, "DirectFBInit failed\n");
        rc = 4;
        goto cleanup;
    }
    /* Required on VIDAA TVs so we join the existing Fusion session as a slave
     * without reinitializing the display layer or stealing SIGTERM. */
    (void)dfb_set_option("session", "0");
    (void)dfb_set_option("force-slave", NULL);
    (void)dfb_set_option("no-init-layer", NULL);
    (void)dfb_set_option("no-sighandler", NULL);

    if (dfb_create(&dfb) != DFB_OK || !dfb) {
        fprintf(stderr, "DirectFBCreate failed\n");
        rc = 5;
        goto cleanup;
    }
    if (dfb->GetDisplayLayer(dfb, 1, &layer) != DFB_OK || !layer) {
        fprintf(stderr, "GetDisplayLayer(1) failed\n");
        rc = 6;
        goto cleanup;
    }

    DFBWindowDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.flags = (DFBWindowDescriptionFlags)(
        DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_POSX | DWDESC_POSY |
        DWDESC_OPTIONS | DWDESC_PIXELFORMAT);
    desc.width = 1920;
    desc.height = 1080;
    desc.posx = 0;
    desc.posy = 0;
    desc.options = DWOP_GHOST;
    desc.pixelformat = DSPF_ARGB;

    if (layer->CreateWindow(layer, &desc, &window) != DFB_OK || !window) {
        fprintf(stderr, "CreateWindow(1920x1080) failed\n");
        rc = 7;
        goto cleanup;
    }
    if (window->GetSurface(window, &surface) != DFB_OK || !surface) {
        fprintf(stderr, "GetSurface failed\n");
        rc = 8;
        goto cleanup;
    }
    int width = 1920, height = 1080;
    (void)surface->GetSize(surface, &width, &height);
    if (window->CreateEventBuffer(window, &win_events) != DFB_OK) {
        win_events = NULL;
    }
    if (dfb->CreateInputEventBuffer(dfb, DICAPS_KEYS, DFB_TRUE, &key_events) != DFB_OK) {
        key_events = NULL;
    }
    open_key_devices();
    if (!win_events && !key_events && !g_key_fd_count) {
        fprintf(stderr, "no DirectFB event buffer or input device: remote input unavailable\n");
    }

    (void)window->SetOptions(window, DWOP_NONE);
    int cx = (width - 360 - 140) / 2;
    int cy = (height - 420 - 140) / 2;
    unsigned accent = 0;
    unsigned presses = 0;
    draw_frame(surface, width, height, cx, cy, accent, presses);
    (void)window->SetOpacity(window, 255);
    (void)window->RequestFocus(window);
    fprintf(stdout, "native-app-starter: ready %dx%d (arrows move, OK chime, Back/Home exit)\n",
            width, height);

    while (!g_stop) {
        int dirty = 0;
        if (drain_buffer(win_events, KEYS_WINDOW, &cx, &cy, &accent, &presses, &dirty) ||
            drain_buffer(key_events, KEYS_GLOBAL, &cx, &cy, &accent, &presses, &dirty) ||
            drain_key_devices(&cx, &cy, &accent, &presses, &dirty)) {
            break;
        }
        if (cx < 16) cx = 16;
        if (cy < 16) cy = 16;
        if (cx > width - 360 - 156) cx = width - 360 - 156;
        if (cy > height - 420 - 156) cy = height - 420 - 156;
        if (dirty) {
            draw_frame(surface, width, height, cx, cy, accent, presses);
        }
        struct timespec ts = {0, 16000000L}; /* ~60 Hz poll */
        nanosleep(&ts, NULL);
    }

    fprintf(stdout, "native-app-starter: exiting cleanly (presses=%u)\n", presses);

cleanup:
    close_key_devices();
    if (key_events) key_events->Release(key_events);
    if (win_events) win_events->Release(win_events);
    if (surface) surface->Release(surface);
    if (window) {
        window->SetOpacity(window, 0);
        window->Destroy(window);
        window->Release(window);
    }
    if (layer) layer->Release(layer);
    if (dfb) dfb->Release(dfb);
    dlclose(dfb_lib);
    return rc;
}
