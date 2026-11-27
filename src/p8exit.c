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
 * Exits on its own once <pid> is gone. After quitting PICO-8 it stays
 * around, holding the buttons, until MENU is let go (see below); launch.sh
 * doesn't wait for that, so MinUI comes back straight away.
 *
 * Built freestanding (no libc) so it can be compiled with stock clang and
 * lld for armv7 without an ARM sysroot; see build.sh.
 */

#define HOLD_MS 1000
#define KILL_AFTER_MS 3000
#define POLL_MS 100
#define RELEASE_TIMEOUT_MS 5000

#define EV_SYN 0
#define EV_KEY 1
#define SYN_REPORT 0
#define EVIOCGRAB 0x40044590 /* _IOW('E', 0x90, int) */
#define KEY_BYTES 96 /* (KEY_MAX + 1) / 8 */
#define EVIOCGKEY 0x80604518 /* _IOC(_IOC_READ, 'E', 0x18, KEY_BYTES) */
#define KEY_ESC 1 /* the Mini's MENU button */

#define SIGKILL 9
#define SIGTERM 15
#define O_RDWR 2
#define O_NONBLOCK 04000
#define POLLIN 1
#define CLOCK_MONOTONIC 1

/* ARM EABI syscall numbers */
#define SYS_exit 1
#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_kill 37
#define SYS_ioctl 54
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

/* Hand the menu back without it seeing the rest of this MENU press.
 *
 * MinUI's menu opens its info screen when MENU goes down and up within
 * 250 ms, and a held MENU keeps sending key events as the menu starts. So
 * from the moment MENU triggers the quit, take the buttons for ourselves
 * (EVIOCGRAB: other readers get nothing) until MENU is actually released.
 * Then let go and send one MENU release to the other readers. That clears
 * MinUI's keymon, which saw the original press and would otherwise treat
 * MENU as still held (turning the volume buttons into brightness). The
 * menu's SDL drops a release for a key it never saw go down, so it is
 * unaffected. */
static int menu_is_down(int fd) {
	unsigned char keys[KEY_BYTES];
	for (int i = 0; i < KEY_BYTES; i++)
		keys[i] = 0;
	if (sys3(SYS_ioctl, fd, EVIOCGKEY, (long)keys) < 0)
		return 1; /* can't tell: assume still held and wait for the release */
	return (keys[KEY_ESC / 8] >> (KEY_ESC % 8)) & 1;
}

static void release_grab_on_menu_up(int fd) {
	u32 start = now_ms();
	/* Let go in the moment between the hold check and the grab? Then
	 * everyone already saw the release and there is nothing to hide. */
	int released = !menu_is_down(fd);
	if (released) {
		sys3(SYS_ioctl, fd, EVIOCGRAB, 0);
		return;
	}
	while (!released && now_ms() - start < RELEASE_TIMEOUT_MS) {
		struct pollfd_ p = { fd, POLLIN, 0 };
		if (sys3(SYS_poll, (long)&p, 1, POLL_MS) <= 0)
			continue;
		struct input_event_ ev[8];
		long n = sys3(SYS_read, fd, (long)ev, sizeof ev);
		for (long i = 0; n > 0 && i < n / (long)sizeof ev[0]; i++)
			if (ev[i].type == EV_KEY && ev[i].code == KEY_ESC && ev[i].value == 0)
				released = 1;
	}
	sys3(SYS_ioctl, fd, EVIOCGRAB, 0);
	if (released) {
		struct input_event_ up[2] = {
			{ 0, 0, EV_KEY, KEY_ESC, 0 },
			{ 0, 0, EV_SYN, SYN_REPORT, 0 },
		};
		sys3(SYS_write, fd, (long)up, sizeof up);
	}
	/* On timeout keymon still gets the real release later, ungrabbed. */
}

int cmain(long *sp) {
	int argc = (int)sp[0];
	char **argv = (char **)(sp + 1);
	int pid = argc > 1 ? parse_pid(argv[1]) : 0;
	if (pid <= 1)
		return 2;

	int fd = (int)sys3(SYS_open, (long)"/dev/input/event0", O_RDWR | O_NONBLOCK, 0);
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
			int grabbed = fd >= 0 && sys3(SYS_ioctl, fd, EVIOCGRAB, 1) == 0;
			quit_pico8(pid);
			if (grabbed)
				release_grab_on_menu_up(fd);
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
