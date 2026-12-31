// A device of v4l2loopback that is not one (tests/integration/phone_camera.sh): loaded before grassfield-phone-camera, it stands for
// /dev/video97, and lays each picture written to it in the file that GRASSFIELD_TEST_LOOPBACK names: the number of pictures, the time of the
// last one (CLOCK_MONOTONIC, ns), whether the device is held, then the picture. The kernel's module is not needed, and not tried.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define PICTURE (1280 * 720 * 2)

struct shown {
    volatile uint64_t count, time, held;
    unsigned char picture[PICTURE];
};

static struct shown *shown;
static int device = -1;

__attribute__((constructor)) static void begin(void)
{
    const char *path = getenv("GRASSFIELD_TEST_LOOPBACK");
    const int fd = path ? open(path, O_RDWR | O_CLOEXEC) : -1;
    if (fd < 0)
        return;
    void *at = mmap(NULL, sizeof *shown, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (at != MAP_FAILED)
        shown = at;
}

static int opens(const char *name, const char *path, int flags, int mode)
{
    if (shown && !(flags & O_PATH) && strcmp(path, "/dev/video97") == 0) {
        device = memfd_create("video97", MFD_CLOEXEC);
        shown->held = 1;
        return device;
    }
    int (*real)(const char *, int, ...) = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, name);
    return real(path, flags, mode);
}

int open(const char *path, int flags, ...)
{
    va_list more;
    va_start(more, flags);
    const int mode = va_arg(more, int);
    va_end(more);
    return opens("open", path, flags, mode);
}

int open64(const char *path, int flags, ...)
{
    va_list more;
    va_start(more, flags);
    const int mode = va_arg(more, int);
    va_end(more);
    return opens("open64", path, flags, mode);
}

int close(int fd)
{
    if (fd >= 0 && fd == device) {
        device = -1;
        shown->held = 0;
    }
    return (int)((int (*)(int))dlsym(RTLD_NEXT, "close"))(fd);
}

ssize_t write(int fd, const void *bytes, size_t size)
{
    if (fd < 0 || fd != device)
        return ((ssize_t (*)(int, const void *, size_t))dlsym(RTLD_NEXT, "write"))(fd, bytes, size);
    struct timespec now;
    memcpy(shown->picture, bytes, size < PICTURE ? size : PICTURE);
    clock_gettime(CLOCK_MONOTONIC, &now);
    shown->time = (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
    shown->count++;
    return (ssize_t)size;
}

int ioctl(int fd, unsigned long request, ...)
{
    va_list more;
    va_start(more, request);
    void *what = va_arg(more, void *);
    va_end(more);
    if (fd < 0 || fd != device)
        return ((int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl"))(fd, request, what);
    if (request == VIDIOC_QUERYCAP) {
        memset(what, 0, sizeof(struct v4l2_capability));
        strcpy((char *)((struct v4l2_capability *)what)->driver, "v4l2 loopback");
    }
    return 0;
}
