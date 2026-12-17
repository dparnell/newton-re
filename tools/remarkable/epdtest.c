/*
 * epdtest: draws on a reMarkable Paper Pro Move's panel through the vendor's
 * own screen library (libqsgepaper.so), without xochitl and AppLoad, to see
 * on the glass which waveform leaves the fewest ghosts (docs/host-remarkable.md,
 * "Below AppLoad").  Run by epdtest.py, which stops xochitl and starts it again.
 *
 *     epdtest DIR SECONDS [bench]
 *
 * With "bench" nobody writes: a window is opened and closed by itself in each
 * waveform, and once more after the panel has lain still for 45 s, and for
 * each is printed when the panel's power came on and went off after the swap
 * (/sys/class/drm/card0-LVDS-1/dpms), which is how long the glass took.
 *
 * DIR holds page.raw, menu.raw and text0.raw ... text3.raw (954 x 1696 gray
 * bytes each, by epdtest.py).  The page has four strips to write in, each
 * with the ink in one waveform and, 1.5 s after the pen lifts, "recognised":
 * the ink taken off and text put in its place in another; two buttons that
 * open and close a menu over them in two waveforms; Clean and Quit.
 *
 * The library is used through dlsym and its C++ names, with no Qt headers:
 * EPFramebuffer::instance() wants a QCoreApplication on this thread and the
 * lock /tmp/epframebuffer.lock to be free; the picture is drawn into the
 * QImage the object holds (at 0x98 or 0xb8: the one of 16 or 32 bits a pixel),
 * and swapBuffers(rectangle, mode, flags) puts it on the glass.  The offsets
 * are the library's of system 3.29.1: looked for, and the test given up if
 * they are not images of the panel's size.  (The Move's are 960 wide, the
 * glass 954: a row of the library's is a multiple of 8.)
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum { W = 954, H = 1696, PIXELS = W * H };
enum { kPen = 0, kMono = 1, kAnimation = 2, kUI = 3, kContent = 4 };
enum { kComplete = 1 };		/* swapBuffers' flags: a full refresh (2: "pen" rather than "pen (ui)") */

typedef struct { int x1, y1, x2, y2; } QRect;	/* (inclusive) */

static void* (*Instance)(void);
static void (*Swap)(void* self, QRect r, int mode, int flags);
static void (*GhostControl)(void* self, int mode);
static void (*ProcessEvents)(int flags);
static const unsigned char* (*ConstBits)(const void*);
static long (*BytesPerLine)(const void*);
static int (*Format)(const void*);
static int (*Width)(const void*);
static int (*Height)(const void*);

static void* gFB;
static unsigned char* gBits;
static long gRow;
static int gDeep;						/* bytes a pixel: 2 or 4 */
static unsigned char gPage[PIXELS], gMenu[PIXELS], gBlank[PIXELS], gText[4][PIXELS];
static int gMenuOpen = 0;

/* the strips' rows are the page's (epdtest.py).  All have the ink in the pen's
 * waveform as AppLoad's ufast gives it, "pen (ui)": the first test (2026-12-17)
 * had kPenOwn in A and B, whose ink was not to be seen at all, and kMono in D,
 * slower and less clear */
static const struct { int top, bottom, ink, inkFlags, text, clean; const char* name; } kStrips[4] = {
	{ 200, 480, kPen, 0, kUI, 0, "A: pen (ui), then UI" },
	{ 490, 770, kPen, 0, kContent, 0, "B: pen (ui), then content" },
	{ 780, 1060, kPen, 0, kMono, 0, "C: pen (ui), then mono" },
	{ 1070, 1350, kPen, 0, kContent, 1, "D: pen (ui), then content and the soft ghost removal" },
};
enum { kButtonsTop = 1400 };
static int kMenuTop = 300, kMenuBottom = 1200, kMenuLeft = 150, kMenuRight = 800;	/* (the drawer's, with `drawer`) */

static double Now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static void Put(const unsigned char* from, int l, int t, int r, int b)
{
	for (int y = t; y < b; y++)
		for (int x = l; x < r; x++)
		{
			unsigned g = from[y * W + x];
			if (gDeep == 4)
				((uint32_t*) (gBits + y * gRow))[x] = 0xff000000u | g << 16 | g << 8 | g;
			else
				((uint16_t*) (gBits + y * gRow))[x] = (uint16_t) ((g >> 3) << 11 | (g >> 2) << 5 | g >> 3);
		}
}

static void Show(int l, int t, int r, int b, int mode, int flags)
{
	if (l < 0) l = 0;
	if (t < 0) t = 0;
	if (r > W) r = W;
	if (b > H) b = H;
	if (l >= r || t >= b)
		return;
	Put(gPage, l, t, r, b);
	if (gMenuOpen)
		Put(gMenu, l > kMenuLeft ? l : kMenuLeft, t > kMenuTop ? t : kMenuTop, r < kMenuRight ? r : kMenuRight, b < kMenuBottom ? b : kMenuBottom);
	QRect q = { l, t, r - 1, b - 1 };
	double start = Now();
	Swap(gFB, q, mode, flags);
	double took = Now() - start;
	if (took > 20 || flags & kComplete)
		printf("swap %d,%d %dx%d mode %d flags %d: %.1f ms\n", l, t, r - l, b - t, mode, flags, took);
}

static void Line(int x0, int y0, int x1, int y1, int top, int bottom)
{
	int steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
	for (int i = 0; i <= steps; i++)
	{
		int x = steps ? x0 + (x1 - x0) * i / steps : x0, y = steps ? y0 + (y1 - y0) * i / steps : y0;
		for (int dy = -2; dy <= 2; dy++)
			for (int dx = -2; dx <= 2; dx++)
				if (dx * dx + dy * dy <= 5 && x + dx >= 0 && x + dx < W && y + dy >= top && y + dy < bottom)
					gPage[(y + dy) * W + x + dx] = 0;
	}
}

static int Load(const char* dir, const char* name, unsigned char* into)
{
	char path[256];
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	FILE* f = fopen(path, "rb");
	size_t n = f ? fread(into, 1, PIXELS, f) : 0;
	if (f) fclose(f);
	if (n != PIXELS) printf("epdtest: %s is not the panel's size\n", path);
	return n == PIXELS;
}

static void* Symbol(void* library, const char* name)
{
	void* p = dlsym(library, name);
	if (!p) { printf("epdtest: no %s\n", name); exit(3); }
	return p;
}

static int OpenPen(int* maxX, int* maxY)
{
	for (int i = 0; i < 16; i++)
	{
		char path[32], name[80] = "";
		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		struct input_absinfo x, y;
		if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) > 0 && strstr(name, "marker")
		 && ioctl(fd, EVIOCGABS(ABS_X), &x) == 0 && ioctl(fd, EVIOCGABS(ABS_Y), &y) == 0)
		{
			*maxX = x.maximum;
			*maxY = y.maximum;
			printf("epdtest: the pen %s, %s, %d x %d\n", path, name, x.maximum, y.maximum);
			return fd;
		}
		close(fd);
	}
	return -1;
}

/* until the panel has been off for quietMs: when it came on and went off */
static void Watch(const char* what, int l, int t, int r, int b, int mode, int flags, int open)
{
	int fd = openat(AT_FDCWD, "/sys/class/drm/card0-LVDS-1/dpms", O_RDONLY), was = 0, changes = 0;
	char line[200] = "";
	gMenuOpen = open;
	double start = Now(), off = start;
	Show(l, t, r, b, mode, flags);
	double swap = Now() - start;
	while (Now() - start < 8000 && (Now() - off < 1500 || was))
	{
		char state[8] = "";
		ProcessEvents(0);
		if (pread(fd, state, sizeof(state) - 1, 0) < 1)
			break;
		int on = state[0] == 'O' && state[1] == 'n';
		if (on != was)
		{
			was = on;
			off = Now();
			if (changes++ < 12)
				snprintf(line + strlen(line), sizeof(line) - strlen(line), " %s %.0f", on ? "on" : "off", Now() - start);
		}
		usleep(1000);
	}
	close(fd);
	printf("bench: %s, mode %d flags %d: swap %.1f ms; panel%s\n", what, mode, flags, swap, line);
}

static void Bench(void)
{
	static const int kModes[] = { kContent, kUI, kMono, kAnimation };
	usleep(1500000);
	for (int round = 0; round < 2; round++)
		for (int i = 0; i < 4; i++)
		{
			Watch("window opens", kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, kModes[i], 0, 1);
			Watch("window closes", kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, kModes[i], 0, 0);
		}
	double still = Now();
	while (Now() - still < 45000)
	{
		ProcessEvents(0);
		usleep(20000);
	}
	Watch("window opens after 45 s still", kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, kContent, 0, 1);
	Watch("window closes", kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, kContent, 0, 0);
}

/* `drawer`: page.raw is the Newton's notepad with five buttons at the top,
 * menu.raw its Extras Drawer open, text0.raw that with its grays as dots.
 * Each button opens the drawer its own way and closes it the same way */
static int DrawerButton(int x, int y)
{
	static const struct { int mode, dots; const char* name; } kWays[4] = {
		{ kContent, 0, "A: content" }, { kUI, 0, "B: UI" }, { kAnimation, 0, "C: animation" }, { kContent, 1, "D: content, grays as dots" },
	};
	static unsigned char grays[PIXELS];
	static int kept = 0, way = 0;
	if (y < 90 || y >= 290)
		return 0;
	int button = x * 5 / W;
	if (button == 4)
		return 1;
	if (!kept++)
		memcpy(grays, gMenu, PIXELS);
	if (!gMenuOpen)
	{
		way = button;
		memcpy(gMenu, kWays[way].dots ? gText[0] : grays, PIXELS);
	}
	gMenuOpen = !gMenuOpen;
	double start = Now();
	Show(kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, kWays[way].mode, 0);
	printf("drawer %s, %s: swap %.1f ms\n", gMenuOpen ? "opens" : "closes", kWays[way].name, Now() - start);
	return 0;
}

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (argc < 3) { printf("usage: epdtest DIR SECONDS\n"); return 2; }
	double seconds = atof(argv[2]);
	if (!Load(argv[1], "page.raw", gPage) || !Load(argv[1], "menu.raw", gMenu))
		return 2;
	memcpy(gBlank, gPage, PIXELS);
	for (int i = 0; i < 4; i++)
	{
		char name[16];
		snprintf(name, sizeof(name), "text%d.raw", i);
		if (!Load(argv[1], name, gText[i]))
			return 2;
	}

	void* core = dlopen("libQt6Core.so.6", RTLD_NOW | RTLD_GLOBAL);
	void* gui = dlopen("libQt6Gui.so.6", RTLD_NOW | RTLD_GLOBAL);
	void* epd = dlopen("/usr/lib/plugins/scenegraph/libqsgepaper.so", RTLD_NOW | RTLD_GLOBAL);
	if (!core || !gui || !epd) { printf("epdtest: %s\n", dlerror()); return 3; }
	void (*application)(void*, int*, char**, int) = Symbol(core, "_ZN16QCoreApplicationC1ERiPPci");
	ProcessEvents = Symbol(core, "_ZN16QCoreApplication13processEventsE6QFlagsIN10QEventLoop17ProcessEventsFlagEE");
	ConstBits = Symbol(gui, "_ZNK6QImage9constBitsEv");
	BytesPerLine = Symbol(gui, "_ZNK6QImage12bytesPerLineEv");
	Format = Symbol(gui, "_ZNK6QImage6formatEv");
	Width = Symbol(gui, "_ZNK6QImage5widthEv");
	Height = Symbol(gui, "_ZNK6QImage6heightEv");
	Instance = Symbol(epd, "_ZN13EPFramebuffer8instanceEv");
	Swap = Symbol(epd, "_ZN13EPFramebuffer11swapBuffersE5QRect12EPScreenMode6QFlagsINS_10UpdateFlagEE");
	GhostControl = Symbol(epd, "_ZN18EPFramebufferAcep212ghostControlEN13EPFramebuffer16GhostControlModeE");

	static int count = 1;
	static char* arguments[] = { "epdtest", NULL };
	static long app[64];
	application(app, &count, arguments, 0x60a00);
	gFB = Instance();
	if (!gFB) { printf("epdtest: no framebuffer\n"); return 4; }
	const void* image = NULL;
	for (int i = 0; i < 2; i++)
	{
		const void* each = (char*) gFB + (i ? 0xb8 : 0x98);
		int format = Format(each);
		printf("epdtest: image at 0x%x: %d x %d, format %d, %ld a row\n", i ? 0xb8 : 0x98, Width(each), Height(each), format, BytesPerLine(each));
		if (!image && Width(each) >= W && Width(each) < W + 16 && Height(each) == H && (format == 4 || format == 5 || format == 6 || format == 7))
		{
			image = each;
			gDeep = format == 7 ? 2 : 4;
		}
	}
	if (!image) { printf("epdtest: neither image is the panel's\n"); return 4; }
	gBits = (unsigned char*) ConstBits(image);
	gRow = BytesPerLine(image);

	int maxX = 1, maxY = 1, pen = OpenPen(&maxX, &maxY);
	if (pen < 0) { printf("epdtest: no pen\n"); return 5; }
	Show(0, 0, W, H, kContent, kComplete);

	double started = Now(), restAt[4] = { 0, 0, 0, 0 };
	if (argc > 3 && strcmp(argv[3], "bench") == 0)
	{
		Bench();
		seconds = 0;
	}
	const int drawer = argc > 3 && strcmp(argv[3], "drawer") == 0;
	if (drawer)
	{
		kMenuLeft = 0;					/* (where newton sends it: epaperstub) */
		kMenuTop = 899;
		kMenuRight = W;
		kMenuBottom = 1553;
	}
	int x = 0, y = 0, touch = 0, down = 0, strip = -1, quit = 0;
	long lines = 0;
	while (!quit && Now() - started < seconds * 1000)
	{
		ProcessEvents(0);				/* (the library's own timer: its soft ghost removal) */
		struct pollfd p = { pen, POLLIN, 0 };
		poll(&p, 1, 4);
		struct input_event e;
		int l = W, t = H, r = 0, b = 0;
		while (read(pen, &e, sizeof(e)) == sizeof(e))
		{

			if (e.type == EV_ABS && e.code == ABS_X) { x = (int) ((long) e.value * W / (maxX + 1)); continue; }
			if (e.type == EV_ABS && e.code == ABS_Y) { y = (int) ((long) e.value * H / (maxY + 1)); continue; }
			if (e.type == EV_KEY && e.code == BTN_TOUCH) { touch = e.value; continue; }
			if (e.type != EV_SYN)
				continue;
			static int lastX, lastY;

			if (touch && !down)
			{
				down = 1;
				strip = -1;
				if (drawer)
				{
					quit = DrawerButton(x, y);
					continue;
				}
				if (!gMenuOpen)
					for (int i = 0; i < 4; i++)
						if (y >= kStrips[i].top && y < kStrips[i].bottom)
							strip = i;
				if (y >= kButtonsTop)
				{
					int button = x * 4 / W;
					printf("button %d\n", button);
					if (button < 2)
					{
						gMenuOpen = !gMenuOpen;
						Show(kMenuLeft, kMenuTop, kMenuRight, kMenuBottom, button == 0 ? kUI : kContent, 0);
					}
					else if (button == 2)
						GhostControl(gFB, 2);
					else
						quit = 1;
				}
				lastX = x;
				lastY = y;
			}
			if (touch && strip >= 0)
			{
				Line(lastX, lastY, x, y, kStrips[strip].top, kStrips[strip].bottom);
				if (x < l) l = x;
				if (lastX < l) l = lastX;
				if (y < t) t = y;
				if (lastY < t) t = lastY;
				if (x > r) r = x;
				if (lastX > r) r = lastX;
				if (y > b) b = y;
				if (lastY > b) b = lastY;
				lastX = x;
				lastY = y;
			}
			if (!touch && down)
			{
				down = 0;
				if (strip >= 0)
					restAt[strip] = Now() + 1500;
			}
		}
		if (strip >= 0 && l <= r && t <= b)
		{
			Show(l - 3, t - 3, r + 4, b + 4, kStrips[strip].ink, kStrips[strip].inkFlags);
			lines++;
		}
		for (int i = 0; i < 4; i++)
			if (restAt[i] != 0 && Now() >= restAt[i] && !(down && strip == i) && !gMenuOpen)
			{
				/* recognised: the text where the ink was, or none the next time */
				static int turn[4];
				const unsigned char* from = turn[i]++ % 2 ? gBlank : gText[i];
				memcpy(gPage + kStrips[i].top * W, from + kStrips[i].top * W, (size_t) ((kStrips[i].bottom - kStrips[i].top) * W));
				Show(0, kStrips[i].top, W, kStrips[i].bottom, kStrips[i].text, 0);
				if (kStrips[i].clean)
					GhostControl(gFB, 2);
				printf("%s: recognised\n", kStrips[i].name);
				restAt[i] = 0;
			}
	}
	printf("epdtest: done, %ld ink updates\n", lines);
	memset(gPage, 255, PIXELS);
	gMenuOpen = 0;
	Show(0, 0, W, H, kContent, kComplete);
	double end = Now();
	while (Now() - end < 1500)
	{
		ProcessEvents(0);
		usleep(5000);
	}
	fflush(stdout);
	exit(0);						/* (the library puts the panel away in its own atexit hooks) */
}
