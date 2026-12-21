/**
 * @file ringlog.c
 * @brief Keeps the last RING_SIZE bytes a launched program writes, in RAM, for MinUI's error window.
 *
 * fe.sh runs every program MinUI launches with stdout + stderr on a FIFO and this
 * tool on the other end: `ringlog.elf /tmp/launch.log < /tmp/launch.fifo &`.
 * Only the newest RING_SIZE bytes stay; nothing touches the SD card.
 *
 * It writes them to the file and exits when either:
 *   - the input reaches EOF (every writer closed it), or
 *   - SIGUSR1 arrives: fe.sh sends it once the launch is over, so a helper the
 *     program left running with the FIFO still open can't keep MinUI waiting.
 *     Whatever is already in the FIFO is read first.
 * If the ring wrapped, the first (cut) line is dropped.
 *
 * Built without libc (raw ARM EABI syscalls, own _start), so the whole process
 * is a few pages: the ring, the code and the stack. The ring is in .bss and only
 * costs RAM once written to.
 */

#define RING_SIZE 8192 /* the newest bytes kept: about 100 lines of log */

/* ARM EABI syscall numbers */
#define NR_exit_group 248
#define NR_read 3
#define NR_write 4
#define NR_open 5
#define NR_close 6
#define NR_fcntl 55
#define NR_rt_sigaction 174
#define NR_rt_sigprocmask 175
#define NR_ppoll 336

#define O_WRONLY 01
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_NONBLOCK 04000
#define F_GETFL 3
#define F_SETFL 4
#define SIGUSR1 10
#define EINTR 4
#define SIG_BLOCK 0
#define POLLIN 1

static char ring[RING_SIZE]; /* the newest bytes, oldest at `pos` once `wrapped` */
static unsigned pos;         /* next write offset in ring */
static int wrapped;          /* ring filled at least once */
static const char *out_path; /* where the bytes go at the end */
static volatile int usr1; /* SIGUSR1 seen: the launch is over */

/**
 * @brief Raw 3-argument syscall.
 * @param n syscall number (r7).
 * @param a first argument (r0).
 * @param b second argument (r1).
 * @param c third argument (r2).
 * @return the kernel's return value: >= 0 on success, -errno on failure.
 */
static long sys3(long n, long a, long b, long c)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0;
}

/**
 * @brief Raw 4-argument syscall (rt_sigaction needs the sigset size in r3).
 * @param n syscall number.
 * @param a first argument.
 * @param b second argument.
 * @param c third argument.
 * @param d fourth argument.
 * @return the kernel's return value.
 */
static long sys4(long n, long a, long b, long c, long d)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");
    return r0;
}

/**
 * @brief Raw 5-argument syscall (ppoll).
 * @param n syscall number.
 * @param a first argument.
 * @param b second argument.
 * @param c third argument.
 * @param d fourth argument.
 * @param e fifth argument (r4).
 * @return the kernel's return value.
 */
static long sys5(long n, long a, long b, long c, long d, long e)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r7) : "memory");
    return r0;
}

/**
 * @brief Writes all of buf to fd, retrying short writes; gives up on an error.
 * @param fd destination.
 * @param buf bytes.
 * @param len how many.
 */
static void write_all(int fd, const char *buf, unsigned len)
{
    while (len) {
        long n = sys3(NR_write, fd, (long)buf, len);
        if (n == -EINTR) continue;
        if (n <= 0) return;
        buf += n;
        len -= n;
    }
}

/**
 * @brief Reads into the ring at `pos` (never past its end) and advances it.
 * @param fd input.
 * @return the read() result: bytes read, 0 at EOF, -errno on error.
 */
static long fill(int fd)
{
    long n = sys3(NR_read, fd, (long)(ring + pos), RING_SIZE - pos);
    if (n > 0) {
        pos += n;
        if (pos == RING_SIZE) {
            pos = 0;
            wrapped = 1;
        }
    }
    return n;
}

/**
 * @brief Takes what is still waiting in the input, writes the ring to out_path, exits.
 */
__attribute__((noreturn)) static void finish(void)
{
    long fl = sys3(NR_fcntl, 0, F_GETFL, 0);
    if (fl >= 0 && sys3(NR_fcntl, 0, F_SETFL, fl | O_NONBLOCK) >= 0)
        while (fill(0) > 0) {} /* stops at EOF, "nothing yet" (-EAGAIN) or an error */

    int fd = sys3(NR_open, (long)out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        if (wrapped) {
            unsigned start = pos; /* the oldest byte: skip the cut line before the first newline */
            while (start < RING_SIZE && ring[start] != '\n') start++;
            if (start < RING_SIZE) write_all(fd, ring + start + 1, RING_SIZE - start - 1);
        }
        write_all(fd, ring, pos);
        sys3(NR_close, fd, 0, 0);
    }
    sys3(NR_exit_group, 0, 0, 0);
    for (;;) {}
}

/**
 * @brief SIGUSR1: the launch is over. Only noted: the main loop finishes.
 * @param sig unused.
 */
static void on_usr1(int sig)
{
    (void)sig;
    usr1 = 1;
}

/**
 * @brief Entry from _start.
 * @param sp the initial stack: argc, then argv[].
 */
__attribute__((noreturn, used)) static void start_c(long *sp)
{
    long argc = sp[0];
    char **argv = (char **)(sp + 1);
    if (argc < 2) sys3(NR_exit_group, 2, 0, 0);
    out_path = argv[1];

    /* kernel struct sigaction for rt_sigaction: handler, flags, restorer, 64-bit mask */
    struct { void (*handler)(int); unsigned long flags; void *restorer; unsigned long mask[2]; } sa = { on_usr1, 0, 0, { 0, 0 } };
    sys4(NR_rt_sigaction, SIGUSR1, (long)&sa, 0, 8);

    /* SIGUSR1 stays blocked except inside ppoll(), which unblocks it atomically while it
       waits: a signal can only land there (-EINTR), never between a read() and the
       ring update, so nothing read is lost and no wait can miss it. */
    unsigned long blocked[2] = { 1UL << (SIGUSR1 - 1), 0 };
    unsigned long open_mask[2] = { 0, 0 };
    sys4(NR_rt_sigprocmask, SIG_BLOCK, (long)blocked, 0, 8);

    struct { int fd; short events, revents; } pfd = { 0, POLLIN, 0 };
    while (!usr1) {
        long r = sys5(NR_ppoll, (long)&pfd, 1, 0, (long)open_mask, 8);
        if (r == -EINTR) continue; /* usr1 is set by now */
        if (r < 0) break;
        long n = fill(0);
        if (n == 0 || (n < 0 && n != -EINTR)) break; /* EOF or an error: done */
    }
    finish();
}

/* The kernel jumps here with sp at argc. */
__asm__(".global _start\n"
        "_start:\n"
        "\tmov r0, sp\n"
        "\tbl start_c\n");
