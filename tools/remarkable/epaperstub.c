/*
 * epaperstub: stands in for the reMarkable's Qt and screen libraries, so that
 * src/host/remarkable/EpaperPanel.cpp can be run on another host
 * (docs/host-remarkable.md, "The panel without AppLoad").  Built for the host:
 *
 *     cc -shared -fPIC -o epaperstub.so tools/remarkable/epaperstub.c
 *     NEWTON_EPAPER_LIBRARY=$PWD/epaperstub.so NEWTON_RM_PANEL_DRIVER=epaper \
 *         NEWTON_RM_PANEL=954x1696 EPAPERSTUB_OUT=glass.pgm newton --scale 3 ...
 *
 * It says each update (its rectangle, waveform and flags) on stderr and, at
 * the shutdown, writes the picture to EPAPERSTUB_OUT.  The "QImage"s are the
 * addresses 0x98 and 0xb8 of the framebuffer, told apart by that.
 *
 * Preloaded as well (LD_PRELOAD), it makes the Move's input devices out of
 * the named pipes event0 (the power button), event2 (the Marker) and event3
 * (the glass) in the directory EPAPERSTUB_INPUT, which epaperstub.py writes
 * the events to; no other /dev/input/event* is opened then.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 954, ROW = 960, H = 1696 };
static uint32_t glass[ROW * H];
static char framebuffer[0x200];
typedef struct { int x1, y1, x2, y2; } Rect;

void _ZN16QCoreApplicationC1ERiPPci(void* self, int* argc, char** argv, int flags) { }
void _ZN16QCoreApplication13processEventsE6QFlagsIN10QEventLoop17ProcessEventsFlagEE(int flags) { }
const unsigned char* _ZNK6QImage9constBitsEv(const void* image) { return (unsigned char*) glass; }
long _ZNK6QImage12bytesPerLineEv(const void* image) { return ROW * 4; }
int _ZNK6QImage6formatEv(const void* image) { return image == framebuffer + 0x98 ? 4 : 24; }
int _ZNK6QImage5widthEv(const void* image) { return ROW; }
int _ZNK6QImage6heightEv(const void* image) { return H; }
void* _ZN13EPFramebuffer8instanceEv(void) { return framebuffer; }

void _ZN13EPFramebuffer11swapBuffersE5QRect12EPScreenMode6QFlagsINS_10UpdateFlagEE(void* self, Rect r, int mode, int flags)
{
	if (self != framebuffer || r.x1 < 0 || r.y1 < 0 || r.x2 >= W || r.y2 >= H || r.x1 > r.x2 || r.y1 > r.y2)
		{ fprintf(stderr, "epaperstub: BAD RECTANGLE %d,%d to %d,%d\n", r.x1, r.y1, r.x2, r.y2); abort(); }
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	fprintf(stderr, "epaperstub: %.0f ms: %d,%d %dx%d mode %d flags %d\n", t.tv_sec % 100000 * 1e3 + t.tv_nsec / 1e6, r.x1, r.y1, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, mode, flags);
}

void _ZN19EPFramebufferSwtcon8shutdownEv(void* self)
{
	const char* out = getenv("EPAPERSTUB_OUT");
	FILE* f = out ? fopen(out, "wb") : NULL;
	fprintf(stderr, "epaperstub: shut down\n");
	if (!f) return;
	fprintf(f, "P5\n%d %d\n255\n", W, H);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			fputc((glass[y * ROW + x] >> 8) & 255, f);
	fclose(f);
}

/* the input devices */
static int kinds[1024];			/* by descriptor: 1 + the event device's number */

static int Open(const char* name, const char* path, int flags, int mode)
{
	int (*real)(const char*, int, ...) = (int (*)(const char*, int, ...)) dlsym(RTLD_NEXT, name);
	const char* pipes = getenv("EPAPERSTUB_INPUT");
	if (pipes == NULL || strncmp(path, "/dev/input/event", 16) != 0)
		return real(path, flags, mode);
	char pipe[256];
	snprintf(pipe, sizeof(pipe), "%s/event%s", pipes, path + 16);
	int fd = real(pipe, O_RDWR | O_NONBLOCK);	/* (RDWR: no end of file between writers) */
	if (fd >= 0 && fd < 1024)
		kinds[fd] = 1 + atoi(path + 16);
	return fd;
}

int open(const char* path, int flags, ...)
{
	va_list list; va_start(list, flags); int mode = va_arg(list, int); va_end(list);
	return Open("open", path, flags, mode);
}

int open64(const char* path, int flags, ...)
{
	va_list list; va_start(list, flags); int mode = va_arg(list, int); va_end(list);
	return Open("open64", path, flags, mode);
}

static void Bit(void* bits, int bit) { ((unsigned long*) bits)[bit / 64] |= 1UL << (bit % 64); }

int ioctl(int fd, unsigned long request, ...)
{
	static int (*real)(int, unsigned long, ...);
	va_list list; va_start(list, request); void* into = va_arg(list, void*); va_end(list);
	if (!real) real = (int (*)(int, unsigned long, ...)) dlsym(RTLD_NEXT, "ioctl");
	int kind = fd >= 0 && fd < 1024 ? kinds[fd] : 0;
	if (kind == 0 || _IOC_TYPE(request) != 'E')
		return real(fd, request, into);
	unsigned nr = _IOC_NR(request);
	if (nr == _IOC_NR(EVIOCGNAME(0)))
		{ snprintf(into, _IOC_SIZE(request), "stand-in %d", kind - 1); return 0; }
	if (nr == 0x20 + EV_KEY)
	{
		if (kind == 1) Bit(into, KEY_POWER);
		if (kind == 3) { Bit(into, BTN_TOOL_PEN); Bit(into, BTN_TOUCH); }
		if (kind == 4) Bit(into, BTN_TOUCH);
		return 0;
	}
	int maximum = kind == 3 ? (nr == 0x40 + ABS_X ? 6760 : nr == 0x40 + ABS_Y ? 11960 : 0)
				: kind == 4 ? (nr == 0x40 + ABS_MT_POSITION_X ? 1248 : nr == 0x40 + ABS_MT_POSITION_Y ? 2208 : 0) : 0;
	if (maximum == 0)
		{ errno = EINVAL; return -1; }
	struct input_absinfo* info = into;
	memset(info, 0, sizeof(*info));
	info->maximum = maximum;
	return 0;
}
