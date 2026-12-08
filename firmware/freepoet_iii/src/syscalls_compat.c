// Syscall stubs newer toolchains' newlib needs but the Pico SDK doesn't
// provide (the earlephilhower GCC 16 toolchain from PlatformIO, 2026: its
// libc references _unlink, e.g. via Lua's os.remove). There's no POSIX
// filesystem here (scripts live in LittleFS behind iii's own API), so these
// always fail, as the old nosys behaviour did.

#include <errno.h>

int _unlink(const char *path) {
    (void)path;
    errno = ENOSYS;
    return -1;
}
