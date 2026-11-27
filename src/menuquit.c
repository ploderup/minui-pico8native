/*
 * menuquit: hold MENU to quit a game back to MinUI on the Miyoo Mini (Plus).
 *
 * Watches the device's buttons while <pid> runs. When MENU has been held on
 * its own for HOLD_MS, it quits the game in one of two ways:
 *
 *   menuquit kill <pid>      for standalone programs (native PICO-8): asks
 *                            the program to close (SIGTERM), then forces it
 *                            (SIGKILL) if it hasn't gone in KILL_AFTER_MS.
 *   menuquit shortcut <pid>  for MinUI's minarch: presses L2 while MENU is
 *                            down, triggering minarch's own "Save & Quit"
 *                            shortcut, which the paks bind to MENU+L2. That
 *                            way minarch writes the game's save data and a
 *                            save state, and exits normally.
 *   menuquit shortcut-nomenu <pid>
 *                            as "shortcut", and also stops a MENU tap from
 *                            opening minarch's in-game menu: on every MENU
 *                            press it taps R2, which the paks bind to
 *                            minarch's MENU+R2 "Hold FF" shortcut. Pressed
 *                            and released together it doesn't fast-forward,
 *                            but like any MENU combo it makes minarch ignore
 *                            the MENU release that would open its menu.
 *   In both shortcut modes SELECT+A resets the game (presses MENU+L1,
 *   minarch's Reset Game shortcut) and SELECT+X opens minarch's menu.
 *
 * Usage: menuquit kill|shortcut|shortcut-nomenu <pid>
 * Exit status QUIT_BY_MENU (3) when MENU quit the game, else 0.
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
#define QUIT_BY_MENU 3 /* exit status: MENU quit the game */
#define RELEASE_TIMEOUT_MS 5000

#define EV_SYN 0
#define EV_KEY 1
#define SYN_REPORT 0
#define EVIOCGRAB 0x40044590 /* _IOW('E', 0x90, int) */
#define KEY_BYTES 96 /* (KEY_MAX + 1) / 8 */
#define EVIOCGKEY 0x80604518 /* _IOC(_IOC_READ, 'E', 0x18, KEY_BYTES) */
#define KEY_ESC 1 /* the Mini's MENU button */
#define KEY_TAB 15 /* the Mini's L2 button */
#define KEY_BACKSPACE 14 /* the Mini's R2 button */
#define KEY_ENTER 28 /* the Mini's START button */
#define KEY_X_BTN 42 /* the Mini's X button (KEY_LEFTSHIFT) */
#define KEY_L1_BTN 18 /* the Mini's L1 button (KEY_E) */
#define KEY_A_BTN 57 /* the Mini's A button (KEY_SPACE) */
#define KEY_SELECT 97 /* the Mini's SELECT button (KEY_RIGHTCTRL) */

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

/* A line per button event to stderr (launch.sh sends it to a log). */
static void log_str(const char *s) {
	long n = 0;
	while (s[n])
		n++;
	sys3(SYS_write, 2, (long)s, n);
}
static void log_int(long v) {
	char buf[16];
	int i = 15;
	buf[i] = 0;
	if (v < 0) {
		log_str("-");
		v = -v;
	}
	do {
		buf[--i] = (char)('0' + v % 10);
		v /= 10;
	} while (v && i > 0);
	log_str(buf + i);
}
static void log_key(const char *what, int code, int value) {
	log_int((long)now_ms());
	log_str(" ");
	log_str(what);
	log_str(" ");
	log_int(code);
	log_str("=");
	log_int(value);
	log_str("\n");
}

static void send_key(int fd, int code, int value) {
	log_key("send", code, value);
	struct input_event_ ev[2] = {
		{ 0, 0, EV_KEY, (unsigned short)code, value },
		{ 0, 0, EV_SYN, SYN_REPORT, 0 },
	};
	sys3(SYS_write, fd, (long)ev, sizeof ev);
}

/* Press and release R2 in one write, so minarch sees both in the same frame:
 * "Hold FF" turns fast-forward on and straight back off (no visible effect,
 * and the game never sees R2 as held), while marking the MENU press as a
 * combo. */
static void tap_menu_blocker(int fd) {
	struct input_event_ ev[4] = {
		{ 0, 0, EV_KEY, KEY_BACKSPACE, 1 },
		{ 0, 0, EV_SYN, SYN_REPORT, 0 },
		{ 0, 0, EV_KEY, KEY_BACKSPACE, 0 },
		{ 0, 0, EV_SYN, SYN_REPORT, 0 },
	};
	sys3(SYS_write, fd, (long)ev, sizeof ev);
}

/* minarch reads buttons once per frame; hold L2 for a few frames so it
 * sees the press on its own. */
static void press_shortcut(int fd) {
	send_key(fd, KEY_TAB, 1);
	sleep_ms(80);
	send_key(fd, KEY_TAB, 0);
}

static void kill_program(int pid) {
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
 *
 * MinUI's keymon saw the original press but not the release, so it thinks
 * MENU is still held (on the Plus that turns the volume buttons into
 * brightness). The release can't be replayed to it: the kernel drops an
 * injected release for a key that is already up. Instead menuquit exits
 * with QUIT_BY_MENU and launch.sh restarts keymon. */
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
}

static int streq(const char *a, const char *b) {
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

int cmain(long *sp) {
	int argc = (int)sp[0];
	char **argv = (char **)(sp + 1);
	if (argc < 3)
		return 2;
	int nomenu = streq(argv[1], "shortcut-nomenu");
	int shortcut = nomenu || streq(argv[1], "shortcut");
	if (!shortcut && !streq(argv[1], "kill"))
		return 2;
	int pid = parse_pid(argv[2]);
	if (pid <= 1)
		return 2;

	int fd = (int)sys3(SYS_open, (long)"/dev/input/event0", O_RDWR | O_NONBLOCK, 0);
	int held = 0, quit = 0;
	int skip_menu_events = 0; /* our own MENU release+press, see below */
	int select_down = 0;
	u32 held_since = 0;

	while (alive(pid)) {
		if (fd >= 0) {
			struct pollfd_ p = { fd, POLLIN, 0 };
			if (sys3(SYS_poll, (long)&p, 1, POLL_MS) > 0) {
				struct input_event_ ev[8];
				long n = sys3(SYS_read, fd, (long)ev, sizeof ev);
				for (long i = 0; n > 0 && i < n / (long)sizeof ev[0]; i++) {
					if (ev[i].type != EV_KEY)
						continue;
					if (ev[i].value != 2)
						log_key("read", ev[i].code, ev[i].value);
					if (shortcut && ev[i].code == KEY_SELECT && ev[i].value != 2)
						select_down = ev[i].value;
					/* SELECT+A: press MENU+L1, minarch's Reset Game shortcut
					 * (not MENU+Y: Y is the Alt key, and an injected Alt is
					 * ignored, while injected letter keys like L1 work).
					 * SELECT+X: tap MENU, which opens minarch's menu (a MENU
					 * press of our own isn't marked as a combo; menuquit skips
					 * its own MENU events so it doesn't block it). */
					if (shortcut && select_down && ev[i].value == 1 &&
					    (ev[i].code == KEY_A_BTN || ev[i].code == KEY_X_BTN)) {
						skip_menu_events = 2;
						send_key(fd, KEY_ESC, 1);
						sleep_ms(100);
						if (ev[i].code == KEY_A_BTN) {
							send_key(fd, KEY_L1_BTN, 1);
							sleep_ms(100);
							send_key(fd, KEY_L1_BTN, 0);
							sleep_ms(100);
						}
						send_key(fd, KEY_ESC, 0);
					}
					if (ev[i].code == KEY_ESC && skip_menu_events > 0 && ev[i].value != 2) {
						skip_menu_events--;
						continue;
					}
					/* Another button with MENU down is a combo (brightness,
					 * minarch shortcuts), not a hold: cancel. */
					if (ev[i].code != KEY_ESC) {
						/* L2/R2 are buttons this program presses
						 * itself, so they don't count. */
						if (ev[i].value == 1 && ev[i].code != KEY_TAB &&
						    ev[i].code != KEY_BACKSPACE)
							held = 0;
						continue;
					}
					if (ev[i].value == 1) {
						held = 1;
						held_since = now_ms();
						if (nomenu)
							tap_menu_blocker(fd);
					} else if (ev[i].value == 0) {
						held = 0;
					}
				}
			}
		} else {
			sleep_ms(POLL_MS);
		}

		if (held && now_ms() - held_since >= HOLD_MS) {
			if (fd < 0)
				break;
			quit = 1;
			if (shortcut) {
				/* The game has to see the shortcut, so send it before
				 * taking the buttons; it's already queued for minarch
				 * when the grab starts. */
				press_shortcut(fd);
				int grabbed = sys3(SYS_ioctl, fd, EVIOCGRAB, 1) == 0;
				if (grabbed)
					release_grab_on_menu_up(fd);
			} else {
				int grabbed = sys3(SYS_ioctl, fd, EVIOCGRAB, 1) == 0;
				kill_program(pid);
				if (grabbed)
					release_grab_on_menu_up(fd);
			}
			break;
		}
	}
	return quit ? QUIT_BY_MENU : 0;
}

__attribute__((naked, noreturn)) void _start(void) {
	__asm__ volatile(
		"mov r0, sp\n"
		"bl cmain\n"
		"mov r7, #1\n" /* SYS_exit with cmain's return value in r0 */
		"svc #0\n");
}
