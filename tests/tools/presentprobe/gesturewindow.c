// SPDX-License-Identifier: MIT
// gesturewindow: the window that gate P3s opens and resizes (scripts/gates/frame-pacing.sh: sprout, resize, desktop-switch).
//
// One client for the whole measurement: a window it opens comes from a process that already runs, so the frames judged are the
// opening's, not a program's start. It draws nothing on its own: one buffer when it opens and one per new size, a flat grey.
// It asks the compositor for its title bar (xdg-decoration), with a title too long for it: a title cut short is drawn again at
// every width (GF-RQ-206).
//
//   gesturewindow [--size WxH] [--real]
//     --size WxH   the window's size when the compositor leaves the choice (default 900x600)
//     --real       allow the owner's own session socket (wayland-1); without it that socket is refused, as presentprobe does
//   SIGUSR1 opens the window, SIGUSR2 closes it, SIGINT and SIGTERM end the program.
//
// Output (stdout, line-buffered; times: CLOCK_REALTIME in nanoseconds, the clock of the harness's marks):
//   # gesturewindow 1
//   ready                       connected, no window yet
//   open <ns> <W> <H>           the first buffer was committed
//   size <ns> <W> <H>           a buffer of another size was committed
//   closed <ns>
// Exit: 0 after a run, 1 no connection or a missing global, 2 usage or a refused socket.
//
// Build: tests/tools/presentprobe/build.sh [OUTDIR] gesturewindow
#define _GNU_SOURCE
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/signalfd.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#define APP_ID "gf-gesture-window"
#define TITLE                                                                                                                     \
    "Grassfield gate window: a title too long for its bar, so that it is cut short and drawn again at every width of a resize, " \
    "which is what a long page title or a deep folder path does in everyday use"
#define MAX_SIDE 8192

static struct wl_display*                         dpy;
static struct wl_compositor*                      compositor;
static struct wl_shm*                             shm;
static struct xdg_wm_base*                        wm;
static struct zxdg_decoration_manager_v1*         decorations;
static struct wl_surface*                         surface;
static struct xdg_surface*                        xdg;
static struct xdg_toplevel*                       top;
static struct zxdg_toplevel_decoration_v1*        decoration;
static struct wl_callback*                        frame;
static int                                        default_w = 900, default_h = 600;
static int                                        want_w, want_h;   // asked for by the last configure (0: the client chooses)
static int                                        drawn_w, drawn_h; // of the last buffer committed
static int                                        pending;          // a configure waits for its buffer
static uint32_t                                   serial;

struct buffer {
    void*  map;
    size_t bytes;
};

static long long realtime_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (long long)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

// --- buffers ------------------------------------------------------------------------------------------------------------------
static void buffer_release(void* data, struct wl_buffer* wl) {
    struct buffer* b = data;
    munmap(b->map, b->bytes);
    free(b);
    wl_buffer_destroy(wl);
}
static const struct wl_buffer_listener buffer_listener = {buffer_release};

static struct wl_buffer* new_buffer(int w, int h) {
    const size_t bytes = (size_t)w * 4 * (size_t)h;
    const int    fd = memfd_create("gesturewindow", MFD_CLOEXEC);
    if (fd < 0)
        return NULL;
    void* map = ftruncate(fd, (off_t)bytes) < 0 ? MAP_FAILED : mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    struct buffer* b = map == MAP_FAILED ? NULL : malloc(sizeof *b);
    if (!b) {
        if (map != MAP_FAILED)
            munmap(map, bytes);
        close(fd);
        return NULL;
    }
    memset(map, 0xB4, bytes); // a flat grey, whatever the pixel order
    b->map = map;
    b->bytes = bytes;
    struct wl_shm_pool* pool = wl_shm_create_pool(shm, fd, (int32_t)bytes);
    struct wl_buffer*   wl = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    wl_buffer_add_listener(wl, &buffer_listener, b);
    return wl;
}

// --- the window -----------------------------------------------------------------------------------------------------------------
static void draw(void);

static void frame_done(void* data, struct wl_callback* cb, uint32_t time) {
    (void)data;
    (void)time;
    wl_callback_destroy(cb);
    frame = NULL;
    if (pending)
        draw();
}
static const struct wl_callback_listener frame_listener = {frame_done};

// The buffer the last configure asks for: at once, or at the next frame while one is still on its way to the screen.
static void draw(void) {
    int w = want_w > 0 ? want_w : (drawn_w ? drawn_w : default_w), h = want_h > 0 ? want_h : (drawn_h ? drawn_h : default_h);
    if (w > MAX_SIDE)
        w = MAX_SIDE;
    if (h > MAX_SIDE)
        h = MAX_SIDE;
    pending = 0;
    xdg_surface_ack_configure(xdg, serial);
    if (w != drawn_w || h != drawn_h) {
        struct wl_buffer* b = new_buffer(w, h);
        if (!b) {
            fprintf(stderr, "gesturewindow: no memory for a %dx%d buffer\n", w, h);
            exit(1);
        }
        const char* event = drawn_w ? "size" : "open";
        drawn_w = w;
        drawn_h = h;
        wl_surface_attach(surface, b, 0, 0);
        wl_surface_damage_buffer(surface, 0, 0, w, h);
        frame = wl_surface_frame(surface);
        wl_callback_add_listener(frame, &frame_listener, NULL);
        printf("%s %lld %d %d\n", event, realtime_ns(), w, h);
    }
    wl_surface_commit(surface);
}

static void xdg_configure(void* data, struct xdg_surface* xs, uint32_t s) {
    (void)data;
    (void)xs;
    serial = s;
    pending = 1;
    if (!frame)
        draw();
}
static const struct xdg_surface_listener xdg_listener = {xdg_configure};

static void close_window(void) {
    if (!surface)
        return;
    if (frame)
        wl_callback_destroy(frame);
    if (decoration)
        zxdg_toplevel_decoration_v1_destroy(decoration);
    xdg_toplevel_destroy(top);
    xdg_surface_destroy(xdg);
    wl_surface_destroy(surface);
    frame = NULL;
    decoration = NULL;
    top = NULL;
    xdg = NULL;
    surface = NULL;
    pending = drawn_w = drawn_h = 0;
    printf("closed %lld\n", realtime_ns());
}

static void top_configure(void* d, struct xdg_toplevel* t, int32_t w, int32_t h, struct wl_array* states) {
    (void)d;
    (void)t;
    (void)states;
    want_w = w;
    want_h = h;
}
static void top_close(void* d, struct xdg_toplevel* t) {
    (void)d;
    (void)t;
    close_window();
}
static const struct xdg_toplevel_listener top_listener = {.configure = top_configure, .close = top_close};

static void open_window(void) {
    if (surface)
        return;
    want_w = want_h = 0;
    surface = wl_compositor_create_surface(compositor);
    xdg = xdg_wm_base_get_xdg_surface(wm, surface);
    xdg_surface_add_listener(xdg, &xdg_listener, NULL);
    top = xdg_surface_get_toplevel(xdg);
    xdg_toplevel_add_listener(top, &top_listener, NULL);
    xdg_toplevel_set_app_id(top, APP_ID);
    xdg_toplevel_set_title(top, TITLE);
    if (decorations) {
        decoration = zxdg_decoration_manager_v1_get_toplevel_decoration(decorations, top);
        zxdg_toplevel_decoration_v1_set_mode(decoration, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
    wl_surface_commit(surface);
}

// --- registry -------------------------------------------------------------------------------------------------------------------
static void ping(void* data, struct xdg_wm_base* base, uint32_t s) {
    (void)data;
    xdg_wm_base_pong(base, s);
}
static const struct xdg_wm_base_listener wm_listener = {ping};

static void registry_global(void* data, struct wl_registry* reg, uint32_t name, const char* iface, uint32_t version) {
    (void)data;
    if (!strcmp(iface, wl_compositor_interface.name))
        compositor = wl_registry_bind(reg, name, &wl_compositor_interface, version < 4 ? version : 4);
    else if (!strcmp(iface, wl_shm_interface.name))
        shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    else if (!strcmp(iface, xdg_wm_base_interface.name)) {
        wm = wl_registry_bind(reg, name, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(wm, &wm_listener, NULL);
    } else if (!strcmp(iface, zxdg_decoration_manager_v1_interface.name))
        decorations = wl_registry_bind(reg, name, &zxdg_decoration_manager_v1_interface, 1);
}
static void registry_remove(void* data, struct wl_registry* reg, uint32_t name) {
    (void)data;
    (void)reg;
    (void)name;
}
static const struct wl_registry_listener registry_listener = {registry_global, registry_remove};

static int usage(void) {
    fprintf(stderr, "usage: gesturewindow [--size WxH] [--real]\n");
    return 2;
}

int main(int argc, char** argv) {
    int real = 0;
    for (int i = 1; i < argc; i++) {
        char end;
        if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            if (sscanf(argv[++i], "%dx%d%c", &default_w, &default_h, &end) != 2 || default_w < 1 || default_h < 1 || default_w > MAX_SIDE || default_h > MAX_SIDE)
                return usage();
        } else if (!strcmp(argv[i], "--real"))
            real = 1;
        else
            return usage();
    }
    const char* display = getenv("WAYLAND_DISPLAY");
    if (!display || !*display) {
        fprintf(stderr, "gesturewindow: WAYLAND_DISPLAY is not set\n");
        return 2;
    }
    // The owner's session is wayland-1: a dev tool never starts a client there unless the owner asks (--real).
    if (!real && (!strcmp(display, "wayland-1") || !strcmp(display, "/run/user/1000/wayland-1"))) {
        fprintf(stderr, "gesturewindow: refusing the owner's Wayland socket (wayland-1) without --real\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    // The requests are read between two rounds of Wayland events, never in the middle of one.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGUSR1);
    sigaddset(&signals, SIGUSR2);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    sigprocmask(SIG_BLOCK, &signals, NULL);
    const int fd_signals = signalfd(-1, &signals, SFD_CLOEXEC | SFD_NONBLOCK);
    if (fd_signals < 0) {
        perror("gesturewindow: signalfd");
        return 1;
    }

    dpy = wl_display_connect(NULL);
    if (!dpy) {
        fprintf(stderr, "gesturewindow: cannot connect to %s\n", display);
        return 1;
    }
    wl_registry_add_listener(wl_display_get_registry(dpy), &registry_listener, NULL);
    wl_display_roundtrip(dpy);
    if (!compositor || !shm || !wm) {
        fprintf(stderr, "gesturewindow: missing global:%s%s%s\n", compositor ? "" : " wl_compositor", shm ? "" : " wl_shm", wm ? "" : " xdg_wm_base");
        return 1;
    }
    printf("# gesturewindow 1\nready\n");

    for (;;) {
        while (wl_display_prepare_read(dpy) != 0)
            wl_display_dispatch_pending(dpy);
        if (wl_display_flush(dpy) < 0 && errno != EAGAIN) {
            wl_display_cancel_read(dpy);
            return 1;
        }
        struct pollfd fds[2] = {{wl_display_get_fd(dpy), POLLIN, 0}, {fd_signals, POLLIN, 0}};
        const int     r = poll(fds, 2, -1);
        if (r > 0 && fds[0].revents) {
            if (wl_display_read_events(dpy) < 0)
                return 1;
        } else
            wl_display_cancel_read(dpy);
        if (wl_display_dispatch_pending(dpy) < 0)
            return 1;
        struct signalfd_siginfo info;
        while (read(fd_signals, &info, sizeof info) == (ssize_t)sizeof info) {
            if (info.ssi_signo == SIGUSR1)
                open_window();
            else if (info.ssi_signo == SIGUSR2)
                close_window();
            else {
                close_window();
                wl_display_flush(dpy);
                wl_display_disconnect(dpy);
                return 0;
            }
        }
    }
}
