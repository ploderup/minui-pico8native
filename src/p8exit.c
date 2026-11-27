/*
 * p8exit: quit native PICO-8 when MENU is held on the Miyoo Mini (Plus).
 *
 * MinUI's own key handling only runs inside its menu and minarch, so a
 * standalone program like pico8_dyn has no "leave the game" button. This
 * watches the device's button input and, when MENU has been held for
 * HOLD_MS, asks PICO-8 to close (SIGTERM), then forces it (SIGKILL) if it
 * has not gone within KILL_AFTER_MS.
 *
 * Usage: p8exit <pid>
 * Exits on its own once <pid> is gone. After quitting PICO-8 it waits for
 * MENU to be released before exiting, and launch.sh waits for it.
 *
 * Built freestanding (no libc) so it can be compiled with stock clang and
 * lld for armv7 without an ARM sysroot; see build.sh.
 */

#define HOLD_MS 1000
#define KILL_AFTER_MS 3000
#define POLL_MS 100
#define RELEASE_TIMEOUT_MS 10000
#define SETTLE_MS 250

#define EV_KEY 1
#define KEY_ESC 1 /* the Mini's MENU button */

#define SIGKILL 9
#define SIGTERM 15
#define O_RDONLY 0
#define O_NONBLOCK 04000
#define POLLIN 1
#define CLOCK_MONOTONIC 1

/* ARM EABI syscall numbers */
#define SYS_exit 1
#define SYS_read 3
#define SYS_open 5
#define SYS_kill 37
#define SYS_poll 168
#define SYS_clock_gettime 263

typedef unsigned int u32;

struct timespec_ { long tv_sec; long tv_nsec; };
struct pollfd_ { int fd; short events; short revents; };
struct input_event_ {
	long sec;
	long usec;
	unsigned short type;
	unsigned short code;
	int value;
};

static long sys3(long n, long a, long b, long c) {
	register long r7 __asm__("r7") = n;
	register long r0 __asm__("r0") = a;
	register long r1 __asm__("r1") = b;
	register long r2 __asm__("r2") = c;
	__asm__ volatile("svc #0"
	                 : "+r"(r0)
	                 : "r"(r7), "r"(r1), "r"(r2)
	                 : "memory");
	return r0;
}

/* Milliseconds since boot, wrapping; compare only via unsigned differences. */
static u32 now_ms(void) {
	struct timespec_ ts;
	sys3(SYS_clock_gettime, CLOCK_MONOTONIC, (long)&ts, 0);
	return (u32)ts.tv_sec * 1000u + (u32)ts.tv_nsec / 1000000u;
}

static int alive(int pid) {
	return sys3(SYS_kill, pid, 0, 0) == 0; /* ESRCH once it has exited */
}

static void sleep_ms(int ms) {
	struct pollfd_ none;
	sys3(SYS_poll, (long)&none, 0, ms);
}

static void quit_pico8(int pid) {
	sys3(SYS_kill, pid, SIGTERM, 0);
	u32 start = now_ms();
	while (alive(pid) && now_ms() - start < KILL_AFTER_MS)
		sleep_ms(POLL_MS);
	if (alive(pid))
		sys3(SYS_kill, pid, SIGKILL, 0);
}

static int parse_pid(const char *s) {
	int v = 0;
	if (!s || !*s)
		return 0;
	for (; *s; s++) {
		if (*s < '0' || *s > '9')
			return 0;
		v = v * 10 + (*s - '0');
	}
	return v;
}

/* Block until MENU is released (or RELEASE_TIMEOUT_MS passes), so MinUI's
 * menu doesn't start with MENU still down and open its info screen. */
static void wait_for_release(int fd) {
	u32 start = now_ms();
	while (fd >= 0 && now_ms() - start < RELEASE_TIMEOUT_MS) {
		struct pollfd_ p = { fd, POLLIN, 0 };
		if (sys3(SYS_poll, (long)&p, 1, POLL_MS) <= 0)
			continue;
		struct input_event_ ev[8];
		long n = sys3(SYS_read, fd, (long)ev, sizeof ev);
		for (long i = 0; n > 0 && i < n / (long)sizeof ev[0]; i++)
			if (ev[i].type == EV_KEY && ev[i].code == KEY_ESC && ev[i].value == 0)
				return;
	}
}

int cmain(long *sp) {
	int argc = (int)sp[0];
	char **argv = (char **)(sp + 1);
	int pid = argc > 1 ? parse_pid(argv[1]) : 0;
	if (pid <= 1)
		return 2;

	int fd = (int)sys3(SYS_open, (long)"/dev/input/event0", O_RDONLY | O_NONBLOCK, 0);
	int held = 0;
	u32 held_since = 0;

	while (alive(pid)) {
		if (fd >= 0) {
			struct pollfd_ p = { fd, POLLIN, 0 };
			if (sys3(SYS_poll, (long)&p, 1, POLL_MS) > 0) {
				struct input_event_ ev[8];
				long n = sys3(SYS_read, fd, (long)ev, sizeof ev);
				for (long i = 0; n > 0 && i < n / (long)sizeof ev[0]; i++) {
					if (ev[i].type != EV_KEY || ev[i].code != KEY_ESC)
						continue;
					if (ev[i].value == 1) {
						held = 1;
						held_since = now_ms();
					} else if (ev[i].value == 0) {
						held = 0;
					}
				}
			}
		} else {
			sleep_ms(POLL_MS);
		}

		if (held && now_ms() - held_since >= HOLD_MS) {
			quit_pico8(pid);
			wait_for_release(fd);
			sleep_ms(SETTLE_MS);
			break;
		}
	}
	return 0;
}

__attribute__((naked, noreturn)) void _start(void) {
	__asm__ volatile(
		"mov r0, sp\n"
		"bl cmain\n"
		"mov r7, #1\n" /* SYS_exit with cmain's return value in r0 */
		"svc #0\n");
}
