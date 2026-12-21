// SPDX-License-Identifier: GPL-3.0-or-later
// Android (bionic) implementations of the port's operating-system services (os.hpp).
// The counterpart of os_apple.cpp: Android had none, so every ra2port::os:: function
// the engine calls was a link-closure trap on the device (the closure report lists
// monotonic_ns, thread_id, file_times, volume, physical_memory and fault_registers).
#if defined(__ANDROID__)
#include "os.hpp"

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>

namespace ra2port {
namespace os {

uint64_t monotonic_ns()
{
    struct timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

uint64_t thread_id() { return (uint64_t)gettid(); }

uint64_t thread_id(pthread_t thread) { return (uint64_t)pthread_gettid_np(thread); }

FileTimes file_times(const struct stat &st)
{
    // bionic has no birth time: the status-change time is the closest "created".
    return FileTimes{st.st_atim, st.st_mtim, st.st_ctim};
}

bool volume(const char *path, Volume *out)
{
    struct statvfs st = {};
    if (!path || statvfs(path, &st) != 0) return false;
    out->mount_point = "/";
    out->serial = 0;
    out->type = "";
    out->free_bytes = (uint64_t)st.f_bavail * st.f_frsize;
    out->total_bytes = (uint64_t)st.f_blocks * st.f_frsize;
    return true;
}

uint64_t physical_memory()
{
    long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGE_SIZE);
    return pages > 0 && size > 0 ? (uint64_t)pages * (uint64_t)size : 0;
}

bool fault_registers(void *context, uintptr_t *pc, uintptr_t *lr, uintptr_t *fp)
{
    if (!context || !pc || !lr || !fp) return false;
#if defined(__aarch64__)
    const struct sigcontext &sc = ((ucontext_t *)context)->uc_mcontext;
    *pc = (uintptr_t)sc.pc;
    *lr = (uintptr_t)sc.regs[30];
    *fp = (uintptr_t)sc.regs[29];
    return true;
#else
    (void)pc; (void)lr; (void)fp;
    return false;
#endif
}

}  // namespace os
}  // namespace ra2port
#endif
