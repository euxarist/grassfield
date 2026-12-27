/* Loaded into grassfield-backup by backup_safety.sh (LD_PRELOAD): what other file systems answer to renameat2, and an end in the middle.
   RENAMES is a list of words: "plain" (NFS and some FUSE: no flag is known), "refuse" (what comes back cannot take its place),
   "kill=N" (killed right after the Nth move between two folders of a restore in place). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int renameat2(int from, const char *a, int to, const char *b, unsigned flags)
{
    static int moves;
    int (*real)(int, const char *, int, const char *, unsigned) = dlsym(RTLD_NEXT, "renameat2");
    const char *words = getenv("RENAMES");
    if (!words)
        words = "";
    if (flags && strstr(words, "plain")) {
        errno = EINVAL;
        return -1;
    }
    if (strstr(words, "refuse") && strstr(a, "/.grassfield-restore-")) {
        errno = EACCES;
        return -1;
    }
    const int result = real(from, a, to, b, flags);
    const char *end = strstr(words, "kill=");
    if (end && from != AT_FDCWD && ++moves == atoi(end + 5))
        kill(getpid(), SIGKILL);
    return result;
}

int renameat(int from, const char *a, int to, const char *b)
{
    int (*real)(int, const char *, int, const char *, unsigned) = dlsym(RTLD_NEXT, "renameat2");
    return real(from, a, to, b, 0);
}
