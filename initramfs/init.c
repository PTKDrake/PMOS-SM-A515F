/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Bring-up init for the Galaxy A51 (SM-A515F), built with the kernel's nolibc.
 * Based on initramfs/init.c from exynos-linux/samsung-gtactive3 at
 * 71cfecded34b; the console protocol is described in README.md.
 *
 *  1. Arms "reboot into Download mode" in the PMU, so any reset (panic, bus
 *     error, watchdog) lands where the host can flash the next build.
 *  2. Creates a USB NCM gadget and serves a line console on TCP port 23 over
 *     IPv6 link-local: kernel log, registers, uploads, a memory test.
 *  3. Feeds the watchdog. If no USB host shows up in time, restarts into
 *     Download mode.
 *
 * It mounts no storage and loads no driver: the kernel it runs on
 * (bootchain/bringup.config) has none for UFS, PMIC, charger or CPU clocks.
 * With bringup-storage.config the UFS is there, but its driver only reads.
 */
#include <linux/input.h>
#include <linux/reboot.h>
#include <linux/in6.h>
#include <linux/socket.h>
#include <linux/sockios.h>
#include <linux/if.h>
#include <linux/watchdog.h>

#define PMU_INFORM3		0x1186080cUL
#define SEC_REASON_DOWNLOAD	0x12345671

#define USB_TIMEOUT_S	90

static int con = 1;
static int kmsg = -1;
static int devmem = -1;
static int wdt = -1;
static char logbuf[1 << 18];

/* ---------- output helpers ---------- */

static void wr(int fd, const char *s) { write(fd, s, strlen(s)); }
static void out(const char *s)
{
	static char line[256];
	static int len;

	wr(con, s);
	/* mirror complete lines into the kernel log (and so into pstore) */
	for (; *s; s++) {
		if (*s != '\n' && len < (int)sizeof(line) - 8) { line[len++] = *s; continue; }
		if (kmsg >= 0 && len) {
			char rec[272] = "<6>init: ";
			memcpy(rec + 9, line, len);
			write(kmsg, rec, 9 + len);
		}
		len = 0;
	}
}

static void hex32(char *b, unsigned long v)
{
	static const char d[] = "0123456789abcdef";
	int i;

	b[0] = '0'; b[1] = 'x';
	for (i = 0; i < 8; i++)
		b[2 + i] = d[(v >> (28 - 4 * i)) & 0xf];
	b[10] = 0;
}

static void cat(const char *label, const char *path, int max)
{
	char buf[512];
	int fd = open(path, O_RDONLY), n;

	out(label);
	if (fd < 0) { out("(unavailable)\n"); return; }
	n = read(fd, buf, max < (int)sizeof(buf) - 1 ? max : (int)sizeof(buf) - 1);
	close(fd);
	if (n < 0) n = 0;
	buf[n] = 0;
	out(buf);
	if (n && buf[n - 1] != '\n') out("\n");
}

static int readfile(const char *path, char *buf, int len)
{
	int fd = open(path, O_RDONLY), n;

	if (fd < 0) return -1;
	n = read(fd, buf, len - 1);
	close(fd);
	if (n < 0) n = 0;
	buf[n] = 0;
	return n;
}

static int writefile(const char *path, const char *s)
{
	int fd = open(path, O_WRONLY), r;

	if (fd < 0) return -1;
	r = write(fd, s, strlen(s));
	close(fd);
	return r < 0 ? -1 : 0;
}

/* ---------- physical register access through /dev/mem ---------- */

static volatile unsigned int *map_reg(unsigned long phys)
{
	unsigned long page = phys & ~0xfffUL;
	void *p;

	if (devmem < 0)
		devmem = open("/dev/mem", O_RDWR | O_SYNC);
	if (devmem < 0)
		return 0;
	p = mmap(0, 0x1000, PROT_READ | PROT_WRITE, MAP_SHARED, devmem, page);
	if (p == MAP_FAILED)
		return 0;
	return (volatile unsigned int *)((char *)p + (phys & 0xfff));
}

static int peek(unsigned long phys, unsigned int *val)
{
	volatile unsigned int *r = map_reg(phys);

	if (!r) return -1;
	*val = *r;
	munmap((void *)((unsigned long)r & ~0xfffUL), 0x1000);
	return 0;
}

static int poke(unsigned long phys, unsigned int val)
{
	volatile unsigned int *r = map_reg(phys);

	if (!r) return -1;
	*r = val;
	munmap((void *)((unsigned long)r & ~0xfffUL), 0x1000);
	return 0;
}

static void arm_download_on_reset(void)
{
	unsigned int v = 0;

	if (poke(PMU_INFORM3, SEC_REASON_DOWNLOAD) || peek(PMU_INFORM3, &v) ||
	    v != SEC_REASON_DOWNLOAD)
		out("WARNING: could not arm the reset target\n");
	else
		out("Any reset now goes to Download mode.\n");
}

/* ---------- kernel log ---------- */

static int klog_read(void)
{
	int n = __nolibc_syscall3(__NR_syslog, 3 /* READ_ALL */, logbuf, sizeof(logbuf) - 1);

	if (n < 0) n = 0;
	logbuf[n] = 0;
	return n;
}

static void reboot_to(const char *mode)
{
	out("\nRestarting to ");
	out(mode);
	out(" mode...\n");
	__nolibc_syscall0(__NR_sync);
	__nolibc_syscall4(__NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
			  LINUX_REBOOT_CMD_RESTART2, mode);
}

/* ---------- USB gadget ---------- */

static int find_udc(char *name, int len)
{
	char buf[4096];
	int fd = open("/sys/class/udc", O_RDONLY | O_DIRECTORY), n;
	struct linux_dirent64 *d;

	if (fd < 0) return -1;
	n = __nolibc_syscall3(__NR_getdents64, fd, buf, sizeof(buf));
	close(fd);
	for (int off = 0; off < n; off += d->d_reclen) {
		d = (struct linux_dirent64 *)(buf + off);
		if (d->d_name[0] == '.') continue;
		strncpy(name, d->d_name, len - 1);
		name[len - 1] = 0;
		return 0;
	}
	return -1;
}

#define G "/sys/kernel/config/usb_gadget/g1"

static int setup_gadget(char *udc, int udclen)
{
	int i;

	for (i = 0; i < 50 && find_udc(udc, udclen); i++)
		usleep(100000);
	if (i == 50) { out("  no USB device controller appeared\n"); return -1; }
	out("  UDC: "); out(udc); out("\n");

	mkdir("/sys/kernel/config", 0755);
	mount("configfs", "/sys/kernel/config", "configfs", 0, 0);
	mkdir(G, 0755);
	writefile(G "/idVendor", "0x1d6b");	/* Linux Foundation */
	writefile(G "/idProduct", "0x0104");	/* Multifunction composite gadget */
	writefile(G "/bcdDevice", "0x0001");
	mkdir(G "/strings/0x409", 0755);
	writefile(G "/strings/0x409/manufacturer", "Samsung");
	writefile(G "/strings/0x409/product", "Galaxy A51 (mainline bring-up)");
	writefile(G "/strings/0x409/serialnumber", "a51-bringup");
	mkdir(G "/configs/c.1", 0755);
	mkdir(G "/configs/c.1/strings/0x409", 0755);
	writefile(G "/configs/c.1/strings/0x409/configuration", "NCM");
	mkdir(G "/functions/ncm.usb0", 0755);
	/* fixed MACs so the IPv6 link-local addresses never change */
	writefile(G "/functions/ncm.usb0/dev_addr", "02:57:0a:00:00:01");
	writefile(G "/functions/ncm.usb0/host_addr", "02:57:0a:00:00:02");
	symlink(G "/functions/ncm.usb0", G "/configs/c.1/ncm.usb0");
	if (writefile(G "/UDC", udc)) { out("  binding gadget to UDC failed\n"); return -1; }
	out("  gadget bound\n");
	return 0;
}

static void ifup(const char *ifname)
{
	struct ifreq ifr;
	int s = __nolibc_syscall3(__NR_socket, AF_INET6, 2 /* SOCK_DGRAM */, 0);

	if (s < 0) { out("  no socket for ifup\n"); return; }
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
	ioctl(s, SIOCGIFFLAGS, &ifr);
	ifr.ifr_flags |= IFF_UP;
	out(ioctl(s, SIOCSIFFLAGS, &ifr) ? "  ifup failed\n" : "  usb0 up (fe80::57:aff:fe00:1)\n");
	close(s);
}

/* ---------- debug console on TCP/23 ---------- */

static unsigned long parse_num(const char *s, const char **end)
{
	unsigned long v = 0;

	while (*s == ' ') s++;
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
		s += 2;
		for (;; s++) {
			int c = *s;
			if (c >= '0' && c <= '9') v = v * 16 + c - '0';
			else if (c >= 'a' && c <= 'f') v = v * 16 + c - 'a' + 10;
			else if (c >= 'A' && c <= 'F') v = v * 16 + c - 'A' + 10;
			else break;
		}
	} else {
		while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0';
	}
	if (end) *end = s;
	return v;
}

/*
 * memtest MIB: fill that much memory with address-dependent values, then read
 * all of it back. Memory the hypervisor owns resets the SoC here, which is
 * the point: do this before trusting the kernel with a file system.
 */
static void memtest(int c, unsigned long mib)
{
	const unsigned long words = 16UL << 17;	/* 16 MiB of 8 bytes */
	unsigned long n = mib / 16, i, k, bad = 0;
	unsigned long *blk;
	char ob[96];

	if (!n || n > 512) { wr(c, "usage: memtest MIB (16..8192)\n"); return; }
	blk = mmap(0, n * 16 << 20, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (blk == MAP_FAILED) { wr(c, "memtest: no memory\n"); return; }
	for (i = 0; i < n; i++) {
		for (k = 0; k < words; k++)
			blk[i * words + k] = (i * words + k) * 0x9e3779b97f4a7c15UL;
		if (i % 16 == 15) {
			snprintf(ob, sizeof(ob), "filled %d MiB\n", (int)(i + 1) * 16);
			wr(c, ob);
		}
	}
	for (i = 0; i < n * words; i++)
		if (blk[i] != i * 0x9e3779b97f4a7c15UL)
			bad++;
	munmap(blk, n * 16 << 20);
	snprintf(ob, sizeof(ob), "memtest: %d MiB, %d bad words\n", (int)n * 16, (int)bad);
	wr(c, ob);
}

static void serve(int c)
{
	static char fbuf[64];
	char line[256], b[12];
	int n = 0, r;
	unsigned int v;

	wr(c, "SM-A515F mainline bring-up console. Commands: dmesg, peek ADDR, dump ADDR N, "
	      "poke ADDR VAL, memcat ADDR LEN, cat PATH, write PATH VALUE, put PATH LEN, run PATH [ARGS], "
	      "ls DIR, evread PATH [N] [SECS], insmod PATH [PARAMS], rmmod NAME, memtest MIB, reboot [download|normal]\n> ");
	for (;;) {
		r = read(c, line + n, 1);
		if (r <= 0) return;
		if (line[n] == '\r') continue;
		if (line[n] != '\n' && n < (int)sizeof(line) - 2) { n++; continue; }
		line[n] = 0;
		n = 0;
		if (!strcmp(line, "dmesg")) {
			r = klog_read();
			write(c, logbuf, r);
		} else if (!strncmp(line, "peek ", 5)) {
			unsigned long a = parse_num(line + 5, 0);
			if (peek(a, &v)) wr(c, "error\n");
			else { hex32(b, v); wr(c, b); wr(c, "\n"); }
		} else if (!strncmp(line, "dump ", 5)) {
			/* dump ADDR COUNT: COUNT 32-bit registers */
			const char *e;
			unsigned long a = parse_num(line + 5, &e);
			unsigned long nn = parse_num(e, 0), k;
			char ob[48];

			for (k = 0; k < nn && k < 1024; k++) {
				if (peek(a + 4 * k, &v)) { wr(c, "error\n"); break; }
				hex32(b, v);
				snprintf(ob, sizeof(ob), "%08lx %s\n", a + 4 * k, b);
				wr(c, ob);
			}
		} else if (!strncmp(line, "memcat ", 7)) {
			/*
			 * memcat ADDR LEN: LEN raw bytes of physical memory (e.g. the
			 * framebuffer). mmap, not read(): arm64 /dev/mem read() only
			 * covers mapped RAM. The mapping is device memory, so copy
			 * with aligned 32-bit loads.
			 */
			static unsigned int mb[16384];
			const char *e;
			unsigned long a = parse_num(line + 7, &e);
			unsigned long nn = parse_num(e, 0);
			unsigned long base = a & ~4095UL, off = a - base;
			int fd = open("/dev/mem", O_RDONLY | O_SYNC);
			void *m = fd < 0 ? MAP_FAILED :
				mmap(0, off + nn, PROT_READ, MAP_SHARED, fd, base);

			if (m == MAP_FAILED || (a & 3)) {
				wr(c, "error\n");
			} else {
				volatile unsigned int *src = (volatile unsigned int *)((char *)m + off);
				unsigned long k, done = 0;

				while (done < nn) {
					unsigned long chunk = nn - done < sizeof(mb) ? nn - done : sizeof(mb);

					for (k = 0; k < (chunk + 3) / 4; k++)
						mb[k] = src[done / 4 + k];
					if (write(c, mb, chunk) != (ssize_t)chunk)
						break;
					done += chunk;
				}
				munmap(m, off + nn);
			}
			if (fd >= 0)
				close(fd);
		} else if (!strncmp(line, "poke ", 5)) {
			const char *e;
			unsigned long a = parse_num(line + 5, &e);
			unsigned long val = parse_num(e, 0);
			wr(c, poke(a, val) ? "error\n" : "ok\n");
		} else if (!strncmp(line, "cat ", 4)) {
			static char fb[8192];
			int fd = open(line + 4, O_RDONLY);
			if (fd < 0) wr(c, "error\n");
			else {
				while ((r = read(fd, fb, sizeof(fb))) > 0) {
					write(c, fb, r);
					if (wdt >= 0)	/* a long stream must not starve the watchdog */
						ioctl(wdt, WDIOC_KEEPALIVE, 0);
				}
				close(fd);
			}
		} else if (!strncmp(line, "put ", 4)) {
			/* put PATH LEN, then LEN raw bytes: upload a file into the initramfs */
			static char pb[16384];
			char *sp = strchr(line + 4, ' ');
			long len, got = 0;
			int fd, bad = 0;

			if (!sp) { wr(c, "usage: put PATH LEN\n"); goto prompt; }
			*sp++ = 0;
			len = parse_num(sp, 0);
			fd = open(line + 4, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			while (got < len) {
				int want = len - got > (long)sizeof(pb) ? (int)sizeof(pb) : (int)(len - got);
				int k = read(c, pb, want);
				if (k <= 0) break;
				/* read on after a failed write: the bytes are not commands */
				if (fd >= 0 && !bad && write(fd, pb, k) != k) bad = 1;
				got += k;
				if (wdt >= 0)	/* uploads of RECOVERY images take ~1 min */
					ioctl(wdt, WDIOC_KEEPALIVE, 0);
			}
			if (fd >= 0) {
				/* a disk says no only when the data gets there; tmpfs has no fsync to fail */
				if (fsync(fd) < 0 && errno != EINVAL) bad = 1;
				close(fd);
			}
			snprintf(fbuf, sizeof(fbuf), fd < 0 || bad ? "error\n" : "ok %ld\n", got);
			wr(c, fbuf);
		} else if (!strncmp(line, "evread ", 7)) {
			/*
			 * evread PATH [N] [SECS]: print up to N (default 64) input
			 * events from an evdev node, giving up after SECS (default 5)
			 * seconds without an event, so the console never blocks.
			 */
			char *sp = strchr(line + 7, ' ');
			struct input_event ie;
			struct pollfd pfd;
			long n = 64, secs = 5, k;
			const char *e;

			if (sp) {
				*sp++ = 0;
				n = parse_num(sp, &e);
				while (*e == ' ') e++;
				if (*e) secs = parse_num(e, 0);
			}
			pfd.fd = open(line + 7, O_RDONLY | O_NONBLOCK);
			pfd.events = POLLIN;
			if (pfd.fd < 0) { wr(c, "error\n"); goto prompt; }
			if (ioctl(pfd.fd, EVIOCGNAME(sizeof(fbuf)), fbuf) > 0) {
				fbuf[sizeof(fbuf) - 1] = 0;
				wr(c, "name: "); wr(c, fbuf); wr(c, "\n");
			}
			for (k = 0; k < n; ) {
				if (poll(&pfd, 1, secs * 1000) <= 0) { wr(c, "timeout\n"); break; }
				while (k < n && read(pfd.fd, &ie, sizeof(ie)) == sizeof(ie)) {
					char eb[64];

					snprintf(eb, sizeof(eb), "%ld.%06ld %x %x %d\n",
						 (long)ie.input_event_sec, (long)ie.input_event_usec,
						 ie.type, ie.code, ie.value);
					wr(c, eb);
					k++;
				}
			}
			close(pfd.fd);
		} else if (!strncmp(line, "ls ", 3)) {
			char db[4096];
			int fd = open(line + 3, O_RDONLY | O_DIRECTORY), nn;
			if (fd < 0) { wr(c, "error\n"); }
			else {
				while ((nn = __nolibc_syscall3(__NR_getdents64, fd, db, sizeof(db))) > 0) {
					for (int off = 0; off < nn;) {
						struct linux_dirent64 *d = (struct linux_dirent64 *)(db + off);
						if (d->d_name[0] != '.') { wr(c, d->d_name); wr(c, "\n"); }
						off += d->d_reclen;
					}
				}
				close(fd);
			}
		} else if (!strncmp(line, "write ", 6)) {
			char *val = strchr(line + 6, ' ');
			if (!val) { wr(c, "usage: write PATH VALUE\n"); }
			else { *val++ = 0; wr(c, writefile(line + 6, val) ? "error\n" : "ok\n"); }
		} else if (!strncmp(line, "run ", 4)) {
			/*
			 * run PATH [ARGS]: start a test program (uploaded with put),
			 * output to this connection, killed after 60 s.
			 */
			char *av[9], *p = line + 4;
			int na = 0, st = 0, pid, w = 0, t;

			while (*p && na < 8) {
				while (*p == ' ') *p++ = 0;
				if (!*p) break;
				av[na++] = p;
				while (*p && *p != ' ') p++;
			}
			av[na] = 0;
			if (!na) { wr(c, "usage: run PATH [ARGS]\n"); goto prompt; }
			chmod(av[0], 0755);
			pid = fork();
			if (pid == 0) {
				char *envp[] = { "PATH=/usr/sbin:/usr/bin:/sbin:/bin", 0 };

				dup2(c, 1);
				dup2(c, 2);
				execve(av[0], av, envp);
				_exit(127);
			}
			for (t = 0; pid > 0 && t < 600; t++) {
				w = waitpid(pid, &st, WNOHANG);
				if (w) break;
				usleep(100000);
			}
			if (pid > 0 && !w) {
				kill(pid, 9);
				waitpid(pid, &st, 0);
				wr(c, "run: killed after 60 s\n");
			}
			snprintf(fbuf, sizeof(fbuf), pid < 0 ? "run: fork failed\n" :
				 "run: exit %d signal %d\n", (st >> 8) & 0xff, st & 0x7f);
			wr(c, fbuf);
		} else if (!strncmp(line, "insmod ", 7) || !strncmp(line, "rmmod ", 6)) {
			/* a driver uploaded with put; its messages are in dmesg */
			char *arg = strchr(line, ' ') + 1, *par = strchr(arg, ' ');
			int fd = -1;

			if (line[0] == 'i') {
				if (par) *par++ = 0;
				fd = open(arg, O_RDONLY);
				r = fd < 0 ? fd : __nolibc_syscall3(__NR_finit_module, fd, par ? par : "", 0);
			} else {
				r = __nolibc_syscall2(__NR_delete_module, arg, O_NONBLOCK);
			}
			if (fd >= 0) close(fd);
			snprintf(fbuf, sizeof(fbuf), r < 0 ? "error %d\n" : "ok\n", r);
			wr(c, fbuf);
		} else if (!strncmp(line, "memtest ", 8)) {
			memtest(c, parse_num(line + 8, 0));
		} else if (!strncmp(line, "reboot", 6)) {
			const char *m = line[6] == ' ' ? line + 7 : "normal";
			wr(c, "rebooting\n");
			close(c);
			reboot_to(m);
		} else if (line[0]) {
			wr(c, "unknown command\n");
		}
prompt:
		wr(c, "> ");
	}
}

static int listen23(void)
{
	struct sockaddr_in6 a;
	int one = 1;
	int s = __nolibc_syscall3(__NR_socket, AF_INET6, 1 /* SOCK_STREAM */, 0);

	if (s < 0) return -1;
	__nolibc_syscall5(__NR_setsockopt, s, 1 /* SOL_SOCKET */, 2 /* SO_REUSEADDR */, &one, sizeof(one));
	memset(&a, 0, sizeof(a));
	a.sin6_family = AF_INET6;
	a.sin6_port = (23 >> 8) | ((23 & 0xff) << 8);
	if (__nolibc_syscall3(__NR_bind, s, &a, sizeof(a)) ||
	    __nolibc_syscall2(__NR_listen, s, 2)) {
		close(s);
		return -1;
	}
	return s;
}

static int usb_configured(const char *udc)
{
	char path[128], st[32] = "";

	snprintf(path, sizeof(path), "/sys/class/udc/%s/state", udc);
	readfile(path, st, sizeof(st));
	return strstr(st, "configured") != 0 && !strstr(st, "not");
}

int main(void)
{
	char udc[64] = "", path[128];
	int host_seen = 0;
	struct input_event ev;
	int keys, lsock, i, t = 30;

	mkdir("/proc", 0755); mkdir("/sys", 0755); mkdir("/dev", 0755);
	mount("proc", "/proc", "proc", 0, 0);
	mount("sysfs", "/sys", "sysfs", 0, 0);
	mount("devtmpfs", "/dev", "devtmpfs", 0, 0);

	i = open("/dev/tty0", O_WRONLY);
	if (i >= 0) con = i;
	kmsg = open("/dev/kmsg", O_WRONLY);

	out("\n\n==============================================\n");
	out("  Galaxy A51 - mainline Linux is alive\n");
	out("==============================================\n\n");

	arm_download_on_reset();
	wdt = open("/dev/watchdog0", O_WRONLY);
	if (wdt >= 0) {
		ioctl(wdt, WDIOC_SETTIMEOUT, &t);
		out("Watchdog armed (30 s).\n");
	} else {
		out("WARNING: no watchdog\n");
	}

	mkdir("/sys/fs/pstore", 0755);
	mount("pstore", "/sys/fs/pstore", "pstore", 0, 0);
	mount("debugfs", "/sys/kernel/debug", "debugfs", 0, 0);
	mount("configfs", "/sys/kernel/config", "configfs", 0, 0);

	cat("Kernel:   ", "/proc/version", 200);
	cat("CPUs:     ", "/sys/devices/system/cpu/online", 32);
	cat("Board:    ", "/sys/firmware/devicetree/base/model", 64);
	cat("Memory:   ", "/proc/meminfo", 28);

	out("\nUSB:\n");
	if (!setup_gadget(udc, sizeof(udc)))
		ifup("usb0");
	lsock = listen23();
	out(lsock < 0 ? "  debug console: FAILED\n" : "  debug console on port 23\n");
	out("\nVOLUME UP = restart into Download mode.\n");

	keys = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
	if (lsock >= 0)
		__nolibc_syscall3(__NR_fcntl, lsock, 4 /* F_SETFL */, O_NONBLOCK);

	for (i = 0;; i++) {
		int c;

		if (keys >= 0 && read(keys, &ev, sizeof(ev)) == sizeof(ev) &&
		    ev.type == EV_KEY && ev.value == 1 && ev.code == KEY_VOLUMEUP)
			reboot_to("download");
		if (lsock >= 0) {
			c = __nolibc_syscall4(__NR_accept4, lsock, 0, 0, 0);
			if (c >= 0) {
				int pid;

				out("Host connected to debug console.\n");
				host_seen = 1;
				/*
				 * Serve each connection in a child: a peek of a
				 * register that faults then only kills that
				 * child, not init.
				 */
				pid = fork();
				if (pid == 0) {
					close(lsock);
					serve(c);
					_exit(0);
				}
				if (pid < 0)
					serve(c);
				close(c);
			}
			while (waitpid(-1, 0, WNOHANG) > 0)
				;
		}
		/* not enumerated yet: drop and re-assert the D+ pull-up every 8 s */
		if (!host_seen && udc[0] && i && i % 80 == 0 && !usb_configured(udc)) {
			snprintf(path, sizeof(path), "/sys/class/udc/%s/soft_connect", udc);
			writefile(path, "disconnect");
			usleep(500000);
			writefile(path, "connect");
			out("  USB not enumerated, re-asserted pull-up\n");
		}
		/* no host after the timeout: hand back to the flashing loop */
		if (i == USB_TIMEOUT_S * 10 && !host_seen &&
		    !(udc[0] && usb_configured(udc))) {
			out("No USB host after the timeout.\n");
			reboot_to("download");
		}
		if (wdt >= 0 && i % 10 == 0)
			ioctl(wdt, WDIOC_KEEPALIVE, 0);
		usleep(100000);
	}
	return 0;
}
