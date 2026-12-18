/*
	File:		host/remarkable/QTFBPanel.cpp

	Contains:	The Paper Pro's panel as AppLoad lends it to a program it
				started: a qtfb framebuffer (QTFB.h).  newton asks for one
				exactly the size of its scaled display - AppLoad shows it in
				the middle of the screen (or scaled, as its window settings
				say) and hands back the pen in the framebuffer's own pixels,
				so no coordinates need translating here.
*/

#include "Panel.h"
#include "QTFB.h"
#include "Folio.h"

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <time.h>
#include "PenFit.h"
#include "PalmGuard.h"


// now, in milliseconds of the monotonic clock (the window's steady_clock)
static long long
NowMs(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long) now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

#define nil 0

/*------------------------------------------------------------------------------
	A key as Qt names it (Qt::Key - what AppLoad forwards from the type
	folio and its own keyboard) as a Windows virtual key code.  Qt's
	letters and digits are their capitals' ASCII, as the virtual codes are.
	AppLoad sends QKeyEvent::key(), which for a shifted key is the symbol
	typed (Shift+1 is Qt::Key_Exclam), with the Shift key's own press and
	release around it - so each symbol is the US key that types it, and
	the Shift the Newton was told of makes it the shifted one.
------------------------------------------------------------------------------*/

static long
VirtualKeyForQtKey(long key)
{
	if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
		return key;
	if (key >= 'a' && key <= 'z')
		return key - 'a' + 'A';
	switch (key)
	{
	case 0x20:			return 0x20;		// space
	case ',': case '<':	return 0xbc;
	case '.': case '>':	return 0xbe;
	case '/': case '?':	return 0xbf;
	case '-': case '_':	return 0xbd;
	case '=': case '+':	return 0xbb;
	case '[': case '{':	return 0xdb;
	case ']': case '}':	return 0xdd;
	case '\\': case '|':	return 0xdc;
	case ';': case ':':	return 0xba;
	case '\'': case '"':	return 0xde;
	case '`': case '~':	return 0xc0;
	case '!':			return '1';
	case '@':			return '2';
	case '#':			return '3';
	case '$':			return '4';
	case '%':			return '5';
	case '^':			return '6';
	case '&':			return '7';
	case '*':			return '8';
	case '(':			return '9';
	case ')':			return '0';
	case 0x01000000:	return 0x1b;		// Escape
	case 0x01000001:	return 0x09;		// Tab
	case 0x01000002:	return 0x09;		// Backtab
	case 0x01000003:	return 0x08;		// Backspace
	case 0x01000004:
	case 0x01000005:	return 0x0d;		// Return, Enter
	case 0x01000007:	return 0x2e;		// Delete
	case 0x01000010:	return 0x24;		// Home
	case 0x01000011:	return 0x23;		// End
	case 0x01000012:	return 0x25;		// Left
	case 0x01000013:	return 0x26;		// Up
	case 0x01000014:	return 0x27;		// Right
	case 0x01000015:	return 0x28;		// Down
	case 0x01000016:	return 0x21;		// PageUp
	case 0x01000017:	return 0x22;		// PageDown
	case 0x01000020:	return 0x10;		// Shift
	case 0x01000021:	return 0x11;		// Control
	case 0x01000022:	return 0x12;		// Meta (the folio's command key): the Newton's command key, as Alt is
	case 0x01000023:	return 0x12;		// Alt
	case 0x01000024:	return 0x14;		// CapsLock
	case 0x0100100a:							// PowerOff
	case 0x010000b7:	return 0x7b;		// PowerDown: F12, the Newton's power switch (host/HostKeyboard.cpp)
	}
	return -1;
}


class QTFBPanel : public RemarkablePanel
{
public:
						QTFBPanel() : fSocket(-1), fWakeFd(-1), fShm(nil), fShmSize(0), fWidth(0), fHeight(0), fPanelWidth(0), fPanelHeight(0), fLeft(0), fTop(0),
										 fLaneCount(-1), fMode(-1), fPenDown(false), fTouchId(-1), fPenFd(-1), fPenMaxX(1), fPenMaxY(1), fPenX(0), fPenY(0),
										 fPenTouch(false), fPenWasDown(false), fPenMoved(false), fFlipX(false), fFlipY(false), fSwapXY(false),
										 fGlassWidth(1620), fGlassHeight(2160), fRawDownU(0), fRawDownV(0), fRawUpU(0), fRawUpV(0),
										 fRawDownAt(0), fRawUpAt(0), fStroke(kNoStroke), fTouchFd(-1), fPenInRange(false), fRubberInRange(false) {}
	virtual				~QTFBPanel() { Close(); }
	virtual const char*	Name(void) { return "qtfb"; }
	virtual bool		NativeSize(long* width, long* height);
	virtual bool		Open(long width, long height);
	virtual void		Close(void);
	virtual uint16_t*	Pixels(void) { return (uint16_t*) fShm + fTop * fPanelWidth + fLeft; }
	virtual long		RowWords(void) { return fPanelWidth; }
	virtual void		Origin(long* left, long* top) { *left = fLeft; *top = fTop; }
	virtual void		Update(long left, long top, long right, long bottom, RemarkableRefresh how);
	virtual bool		Poll(RemarkableEvent* event, long timeoutMs);
	virtual bool		HasPenInk(void) { return true; }		// (AppLoad's ufast)
	virtual bool		HasDirectPen(void) { return true; }		// (its points mapped by the ones AppLoad gives: PenFit.h)
	virtual void		SetPenInk(bool pen) { fPenInk = pen; }
	virtual bool		PenInk(void) { return fPenInk; }
	virtual void		SetDirectPen(bool direct);
	virtual bool		DirectPen(void) { return fPenFd >= 0; }
	virtual void		SetWakeFd(int fd) { fWakeFd = fd; }
	virtual const char*	TouchRefused(long holdoffMs);
	virtual long		TouchContacts(void) { ReadTouch(); return fTouchFd >= 0 ? fGuard.Contacts() : -1; }

private:
	bool				Connect(void);
	void				Send(const QTFBClientMessage& message);
	bool				SendSlow(const QTFBClientMessage& message);
	void				OpenLanes(void);
	void				OpenPenDevice(bool asked = false);
	bool				ReadPen(RemarkableEvent* event);
	void				OpenTouchDevice(void);
	void				ReadTouch(void);

	int					fSocket;
	int					fWakeFd;			// the window's wake pipe (-1 none): readable, Poll's wait ends
	unsigned char*		fShm;
	size_t				fShmSize;
	long				fWidth, fHeight;		// the image
	long				fPanelWidth, fPanelHeight;	// the framebuffer: the whole panel
	long				fLeft, fTop;			// the image's place on it
	// the Marker read from its own input device instead of from AppLoad's
	// qtfb messages (NEWTON_RM_PEN=evdev; docs/host-remarkable.md)
	int					fPenFd;
	long				fPenMaxX, fPenMaxY;
	long				fPenX, fPenY;
	bool				fPenTouch, fPenWasDown, fPenMoved;
	bool				fFlipX, fFlipY, fSwapXY;
	// the device's points mapped into the framebuffer by what AppLoad's pen
	// events show (PenFit.h): each stroke is the device's once the map is
	// learnt, AppLoad's until then
	PenFit				fFit;
	long				fGlassWidth, fGlassHeight;	// the panel itself (the framebuffer may be another size)
	double				fRawDownU, fRawDownV, fRawUpU, fRawUpV;	// the device's last stroke's ends, in the panel's pixels
	long long			fRawDownAt, fRawUpAt;		// when (ms)
	enum { kNoStroke, kStrokeFromAppLoad, kStrokeFromDevice } fStroke;
	void				Pair(double u, double v, long long at, long x, long y);
	// AppLoad's thread for a connection sleeps a second after a refresh mode
	// or a full refresh asked for on it, and the updates sent behind one wait
	// as long (rm-appload's safetyWaitForEventLoopToCatchUp).  A framebuffer
	// may have several connections, each with its thread, so those two go
	// over connections of their own - an idle one each time, so that no two
	// are ever taken out of order (docs/host-remarkable.md, "The pen's
	// waveform for the pen alone")
	enum { kLanes = 6, kLaneBusyMs = 1200 };
	int					fLanes[kLanes];		// (-1: none)
	long long			fLaneAsked[kLanes];	// when it was last used, ms
	int					fLaneCount;			// how many there are (-1: not tried yet)
	QTFBClientMessage	fInitialize;		// what the framebuffer was asked for with: theirs must be the same
	int					fMode;				// the refresh mode last set (-1: none yet)
	bool				fPenDown;
	int					fTouchId;			// the touch acting as the pen (NEWTON_RM_TOUCH=pen), -1 if none
	RemarkableFolio		fFolio;				// the type folio's keys, read from its own device (Folio.h)
	// the writing hand told from a finger (PalmGuard.h): the Marker's
	// hovering from its own device (read directly only), the contacts'
	// sizes from the touch device's, read alongside AppLoad's touches
	PalmGuard			fGuard;
	int					fTouchFd;
	bool				fPenInRange, fRubberInRange;
	bool				fPenInk = getenv("NEWTON_RM_INK_MODE") != nil && strcmp(getenv("NEWTON_RM_INK_MODE"), "ufast") == 0;
};


static const char*
SocketPath(void)
{
	const char* path = getenv("NEWTON_QTFB_SOCKET");
	return path != nil ? path : QTFB_SOCKET_PATH;
}


bool
QTFBPanel::Connect(void)
{
	if (fSocket >= 0)
		return true;
	int s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
	if (s < 0)
		return false;
	struct sockaddr_un address;
	memset(&address, 0, sizeof(address));
	address.sun_family = AF_UNIX;
	strncpy(address.sun_path, SocketPath(), sizeof(address.sun_path) - 1);
	if (connect(s, (struct sockaddr*) &address, sizeof(address)) != 0)
	{
		close(s);
		return false;
	}
	fSocket = s;
	return true;
}


/*------------------------------------------------------------------------------
	The panel's size: NEWTON_RM_PANEL=WxH if it is given, else the device
	tree's model - the Paper Pro Move's is smaller - else the Paper Pro's.
	(The model strings are the community's names for the boards, and want
	checking on a device: docs/host-remarkable.md.)
------------------------------------------------------------------------------*/

void
RemarkablePanelSize(long* width, long* height)
{
	*width = 1620;
	*height = 2160;
	const char* panel = getenv("NEWTON_RM_PANEL");
	long w, h;
	if (panel != nil && sscanf(panel, "%ldx%ld", &w, &h) == 2 && w > 0 && h > 0)
	{
		*width = w;
		*height = h;
		return;
	}
	FILE* f = fopen("/proc/device-tree/model", "r");
	if (f != nil)
	{
		char model[128];
		size_t n = fread(model, 1, sizeof(model) - 1, f);
		model[n] = 0;
		fclose(f);
		if (strstr(model, "Chiappa") != nil || strstr(model, "Move") != nil)
			{ *width = 954; *height = 1696; }
		else if (strstr(model, "reMarkable 2") != nil)
			{ *width = 1404; *height = 1872; }
	}
}


bool
QTFBPanel::NativeSize(long* width, long* height)
{
	if (getenv("QTFB_KEY") == nil && getenv("NEWTON_QTFB_SOCKET") == nil)
		return false;						// not started by AppLoad (nor by its stand-in)
	if (!Connect())
		return false;
	RemarkablePanelSize(width, height);
	fPanelWidth = fGlassWidth = *width;
	fPanelHeight = fGlassHeight = *height;
	return true;
}


bool
QTFBPanel::Open(long width, long height)
{
	if (!Connect())
		return false;
	const char* keyText = getenv("QTFB_KEY");
	int key = keyText != nil ? (int) strtol(keyText, nil, 10) : 245209899;	// (AppLoad's own default framebuffer)
	QTFBClientMessage message;
	memset(&message, 0, sizeof(message));
	message.type = kQTFBCustomInitialize;
	message.customInit.key = key;
	message.customInit.format = kQTFBFormatRMPP_RGB565;	// (a custom size: only the pixel's size matters)
	// the whole panel, the image centred on it by newton: then AppLoad has
	// nothing to scale or move, and a point on the glass is a point of the
	// framebuffer whichever way the pen reaches newton
	if (fPanelWidth < width || fPanelHeight < height)
	{
		fPanelWidth = width;
		fPanelHeight = height;
	}
	message.customInit.width = (uint16_t) fPanelWidth;
	message.customInit.height = (uint16_t) fPanelHeight;
	fInitialize = message;
	Send(message);
	QTFBServerMessage answer;
	memset(&answer, 0, sizeof(answer));
	if (recv(fSocket, &answer, sizeof(answer), 0) < 1 || answer.type != kQTFBInitialize)
	{
		fprintf(stderr, "[host] qtfb: the framebuffer was refused\n");
		return false;
	}
	char name[32];
	snprintf(name, sizeof(name), QTFB_SHM_NAME_FORMAT, answer.init.shmKey);
	int fd = shm_open(name, O_RDWR, 0);
	if (fd < 0)
	{
		fprintf(stderr, "[host] qtfb: no shared memory %s (%d)\n", name, errno);
		return false;
	}
	fShmSize = answer.init.shmSize;
	void* memory = mmap(nil, fShmSize, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (memory == MAP_FAILED || fShmSize < (size_t) (fPanelWidth * fPanelHeight * 2))
	{
		fprintf(stderr, "[host] qtfb: the shared memory could not be mapped\n");
		return false;
	}
	fShm = (unsigned char*) memory;
	fWidth = width;
	fHeight = height;
	fLeft = (fPanelWidth - width) / 2;
	fTop = (fPanelHeight - height) / 2;
	for (size_t i = 0; i < (size_t) (fPanelWidth * fPanelHeight); i++)
		((uint16_t*) fShm)[i] = 0xffff;				// white round the image
	fprintf(stderr, "[host] qtfb: framebuffer %ld x %ld (key %d, %s)\n", fPanelWidth, fPanelHeight, key, name);
	// the panel's own size: AppLoad shows it 1:1, and the Marker's points
	// are the framebuffer's (PenFit.h; NEWTON_RM_PEN_LEARN=1 learns the map
	// all the same)
	const char* learn = getenv("NEWTON_RM_PEN_LEARN");
	if (fPanelWidth == fGlassWidth && fPanelHeight == fGlassHeight && (learn == nil || strcmp(learn, "1") != 0))
	{
		fFit.SetIdentity();
		fprintf(stderr, "[host] qtfb: the pen's map is 1:1 (the framebuffer is the panel's size)\n");
	}
	OpenPenDevice();
	OpenTouchDevice();
	return true;
}


void
QTFBPanel::Close(void)
{
	// (a lane AppLoad is still asleep over is left until it wakes: it would
	// go on writing the pen's events to a closed socket)
	for (int i = 0; i < fLaneCount; i++)
	{
		long long left = fLaneAsked[i] + kLaneBusyMs - NowMs();
		if (left > 0)
			usleep((useconds_t) left * 1000);
		QTFBClientMessage message;
		memset(&message, 0, sizeof(message));
		message.type = kQTFBTerminate;
		send(fLanes[i], &message, sizeof(message), MSG_NOSIGNAL);
		close(fLanes[i]);
		fLanes[i] = -1;
	}
	fLaneCount = 0;
	if (fSocket >= 0)
	{
		QTFBClientMessage message;
		memset(&message, 0, sizeof(message));
		message.type = kQTFBTerminate;
		Send(message);
		close(fSocket);
		fSocket = -1;
	}
	if (fPenFd >= 0)
	{
		close(fPenFd);
		fPenFd = -1;
	}
	if (fTouchFd >= 0)
	{
		close(fTouchFd);
		fTouchFd = -1;
	}
	if (fShm != nil)
	{
		munmap(fShm, fShmSize);
		fShm = nil;
	}
}


void
QTFBPanel::Send(const QTFBClientMessage& message)
{
	if (fSocket >= 0)
		send(fSocket, &message, sizeof(message), MSG_NOSIGNAL);
}


void
QTFBPanel::OpenLanes(void)
{
	fLaneCount = 0;
	while (fLaneCount < kLanes)
	{
		int s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
		if (s < 0)
			break;
		struct sockaddr_un address;
		memset(&address, 0, sizeof(address));
		address.sun_family = AF_UNIX;
		strncpy(address.sun_path, SocketPath(), sizeof(address.sun_path) - 1);
		struct timeval patience = { 0, 500000 };
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
		QTFBServerMessage answer;
		memset(&answer, 0, sizeof(answer));
		if (connect(s, (struct sockaddr*) &address, sizeof(address)) != 0
		 || send(s, &fInitialize, sizeof(fInitialize), MSG_NOSIGNAL) < 1
		 || recv(s, &answer, sizeof(answer), 0) < 1 || answer.type != kQTFBInitialize)
		{
			close(s);
			break;
		}
		fLanes[fLaneCount] = s;
		fLaneAsked[fLaneCount] = NowMs() - kLaneBusyMs;
		fLaneCount++;
	}
	fprintf(stderr, "[host] qtfb: %d connections more for the refresh modes\n", fLaneCount);
}


// a message AppLoad sleeps a second after: ==> false, not sent, when every
// lane is still asleep over its last.  (With no lanes it goes the way of the
// updates, which wait for it.)
bool
QTFBPanel::SendSlow(const QTFBClientMessage& message)
{
	if (fLaneCount < 0)
		OpenLanes();
	if (fLaneCount == 0)
	{
		Send(message);
		return true;
	}
	for (int i = 0; i < fLaneCount; i++)
	{
		// (AppLoad tells every connection of the pen and the touches: theirs
		// are the first one's already)
		QTFBServerMessage heard;
		while (recv(fLanes[i], &heard, sizeof(heard), MSG_DONTWAIT) > 0)
			;
	}
	long long now = NowMs();
	for (int i = 0; i < fLaneCount; i++)
		if (now - fLaneAsked[i] >= kLaneBusyMs)
		{
			send(fLanes[i], &message, sizeof(message), MSG_NOSIGNAL);
			fLaneAsked[i] = now;
			usleep(4000);				// (into AppLoad's event queue before the update that follows on the first)
			return true;
		}
	return false;
}


void
QTFBPanel::Update(long left, long top, long right, long bottom, RemarkableRefresh how)
{
	QTFBClientMessage message;
	memset(&message, 0, sizeof(message));
	bool whole = left <= 0 && top <= 0 && right >= fWidth && bottom >= fHeight;
	left += fLeft;
	right += fLeft;
	top += fTop;
	bottom += fTop;
	if (how == kRefreshContent && whole)
	{
		// everything shown again, the panel cleared of its ghosts (a flash)
		message.type = kQTFBRequestFullRefresh;
		if (!SendSlow(message))
			Send(message);
		return;
	}
	// the fast waveform is qtfb's "fast" unless NEWTON_RM_INK_MODE=ufast asks
	// for its "ufast" - the first of AppLoad's five modes, which by the order
	// of xochitl's EPScreenModeItem modes (Pen, Mono, Animation, Content, UI;
	// docs/host-remarkable.md) is likely the pen's own
	// (the Host preferences panel switches it while newton runs: SetPenInk)
	// (one that cannot be asked for yet - every lane busy - is left for the
	// next update: this one goes out as the last did)
	int mode = how == kRefreshInk ? (fPenInk ? kQTFBRefreshUFast : kQTFBRefreshFast)
			 : how == kRefreshUI ? kQTFBRefreshUI : kQTFBRefreshContent;
	if (mode != fMode)
	{
		message.type = kQTFBSetRefreshMode;
		message.refreshMode = mode;
		if (fMode < 0)
		{
			Send(message);				// (the first: nothing is behind it)
			fMode = mode;
		}
		else if (SendSlow(message))
			fMode = mode;
	}
	memset(&message, 0, sizeof(message));
	message.type = kQTFBUpdate;
	message.update.type = kQTFBUpdatePartial;
	message.update.x = (int32_t) left;
	message.update.y = (int32_t) top;
	message.update.w = (int32_t) (right - left);
	message.update.h = (int32_t) (bottom - top);
	Send(message);
}


bool
QTFBPanel::Poll(RemarkableEvent* event, long timeoutMs)
{
	event->kind = RemarkableEvent::kNone;
	event->key = -1;
	event->id = 0;
	if (fSocket < 0)
		return false;
	if (fPenFd >= 0 && ReadPen(event))
		return true;
	fFolio.Look();
	if (fFolio.Read(event))
		return true;
	ReadTouch();
	struct pollfd p[5];
	p[4].fd = fTouchFd;					// (-1: poll passes over it; read only for PalmGuard's state)
	p[4].events = POLLIN;
	p[4].revents = 0;
	p[0].fd = fSocket;
	p[0].events = POLLIN;
	p[0].revents = 0;
	p[3].fd = fWakeFd;					// (-1: poll passes over it)
	p[3].events = POLLIN;
	p[3].revents = 0;
	p[1].fd = fPenFd;					// (-1: poll passes over it)
	p[1].events = POLLIN;
	p[1].revents = 0;
	p[2].fd = fFolio.Fd();
	p[2].events = POLLIN;
	p[2].revents = 0;
	if (fFolio.Fd() < 0 && timeoutMs > 1000)
		timeoutMs = 1000;				// (to look for the folio again)
	if (poll(p, 5, (int) timeoutMs) <= 0)
		return false;
	if (p[3].fd >= 0 && (p[3].revents & POLLIN) != 0)
	{
		// (woken: the pipe emptied, and the window told nothing came - it
		// looks at what woke it; an event that came with it waits for the
		// next Poll)
		char drained[64];
		while (read(p[3].fd, drained, sizeof(drained)) > 0)
			;
		bool other = (p[0].revents | p[1].revents | p[2].revents | p[4].revents) != 0;
		if (!other)
			return false;
	}
	if (p[4].fd >= 0 && (p[4].revents & POLLIN) != 0)
		ReadTouch();
	if (fPenFd >= 0 && (p[1].revents & POLLIN) != 0 && ReadPen(event))
		return true;
	if (p[2].fd >= 0 && (p[2].revents & (POLLIN | POLLHUP | POLLERR)) != 0 && fFolio.Read(event))
		return true;
	if ((p[0].revents & (POLLIN | POLLHUP | POLLERR)) == 0)
		return false;
	QTFBServerMessage message;
	memset(&message, 0, sizeof(message));
	ssize_t got = recv(fSocket, &message, sizeof(message), MSG_DONTWAIT);
	if (got == 0 || (got < 0 && errno != EAGAIN && errno != EINTR))
	{
		// AppLoad closed the application (the drag down from the top)
		close(fSocket);
		fSocket = -1;
		event->kind = RemarkableEvent::kClosed;
		return true;
	}
	if (got >= 1 && (message.type == kQTFBDeviceStateInit || message.type == kQTFBDeviceStateChanged))
	{
		// how the device is held (the manifest's supportsRotation: AppLoad
		// then shows the framebuffer square on the glass however the tablet
		// is turned, and says which way it is - docs/host-remarkable.md,
		// "Rotation"); reason 0 is a rotation, the only one there is
		if (message.deviceState.reason == 0)
		{
			event->kind = RemarkableEvent::kRotated;
			event->x = message.deviceState.rotation;
		}
		return true;
	}
	if (got < 1 || message.type != kQTFBUserInput)
		return got > 0;
	event->x = message.userInput.x;
	event->y = message.userInput.y;
	event->id = message.userInput.devId;
	switch (message.userInput.inputType)
	{
	case kQTFBPenPress:
		if (fPenFd >= 0)
		{
			// the device's stroke began here: a pair for the map
			Pair(fRawDownU, fRawDownV, fRawDownAt, event->x, event->y);
			if (fStroke != kNoStroke)
				{ event->kind = RemarkableEvent::kNone; break; }
			fStroke = kStrokeFromAppLoad;
		}
		event->kind = RemarkableEvent::kPenDown;
		break;
	case kQTFBPenUpdate:
		event->kind = fPenFd < 0 || fStroke == kStrokeFromAppLoad ? RemarkableEvent::kPenMove : RemarkableEvent::kNone;
		break;
	case kQTFBPenRelease:
		if (fPenFd >= 0)
		{
			Pair(fRawUpU, fRawUpV, fRawUpAt, event->x, event->y);
			if (fStroke != kStrokeFromAppLoad)
				{ event->kind = RemarkableEvent::kNone; break; }
			fStroke = kNoStroke;
		}
		event->kind = RemarkableEvent::kPenUp;
		break;
	case kQTFBTouchPress:	event->kind = RemarkableEvent::kTouchDown; break;
	case kQTFBTouchUpdate:	event->kind = RemarkableEvent::kTouchMove; break;
	case kQTFBTouchRelease:	event->kind = RemarkableEvent::kTouchUp; break;
	case kQTFBButtonPress:
	case kQTFBVirtualKeyPress:
	case kQTFBButtonRelease:
	case kQTFBVirtualKeyRelease:
		event->key = VirtualKeyForQtKey(message.userInput.x);
		event->kind = (message.userInput.inputType == kQTFBButtonPress || message.userInput.inputType == kQTFBVirtualKeyPress)
					? RemarkableEvent::kKeyDown : RemarkableEvent::kKeyUp;
		break;
	}
	return true;
}


/*------------------------------------------------------------------------------
	The Marker straight from its input device, read alongside xochitl (not
	grabbed: AppLoad's full-screen window keeps xochitl from acting on it).
	The device's axes run the panel's way - ABS_X 0..11180 across, ABS_Y
	0..15340 down on the Paper Pro, as AppLoad's qtfb-shim maps them - and
	NEWTON_RM_PEN_AXES=[x][y][s] flips x, flips y or swaps them should a
	tablet (or a turned screen) say otherwise.  A pen-down is BTN_TOUCH; the
	point is sent at each SYN_REPORT.
------------------------------------------------------------------------------*/

// (asked: the Host preferences panel's "Read the Marker directly";
// otherwise only with NEWTON_RM_PEN=evdev)
void
QTFBPanel::OpenPenDevice(bool asked)
{
	const char* how = getenv("NEWTON_RM_PEN");
	if (!asked && (how == nil || strcmp(how, "evdev") != 0))
		return;							// (AppLoad's qtfb hands on the Marker: its events are the default)
	for (int i = 0; i < 16 && fPenFd < 0; i++)
	{
		char path[32];
		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		const size_t bits = 8 * sizeof(long);
		unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
		memset(keys, 0, sizeof(keys));
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
		struct input_absinfo ax, ay;
		if (((keys[BTN_TOOL_PEN / bits] >> (BTN_TOOL_PEN % bits)) & 1) == 0
		 || ioctl(fd, EVIOCGABS(ABS_X), &ax) != 0 || ioctl(fd, EVIOCGABS(ABS_Y), &ay) != 0 || ax.maximum <= 0 || ay.maximum <= 0)
		{
			close(fd);
			continue;
		}
		fPenFd = fd;
		fPenMaxX = ax.maximum;
		fPenMaxY = ay.maximum;
		const char* axes = getenv("NEWTON_RM_PEN_AXES");
		if (axes != nil)
		{
			fFlipX = strchr(axes, 'x') != nil;
			fFlipY = strchr(axes, 'y') != nil;
			fSwapXY = strchr(axes, 's') != nil;
		}
		char name[128] = "";
		ioctl(fd, EVIOCGNAME(sizeof(name)), name);
		fprintf(stderr, "[host] qtfb: the pen from %s '%s' (%ld x %ld)\n", path, name, fPenMaxX, fPenMaxY);
	}
}


bool
QTFBPanel::ReadPen(RemarkableEvent* event)
{
	struct input_event e;
	while (read(fPenFd, &e, sizeof(e)) == (ssize_t) sizeof(e))
	{
		if (e.type == EV_ABS && e.code == ABS_X)
			{ fPenX = e.value; fPenMoved = true; }
		else if (e.type == EV_ABS && e.code == ABS_Y)
			{ fPenY = e.value; fPenMoved = true; }
		else if (e.type == EV_KEY && e.code == BTN_TOUCH)
			fPenTouch = e.value != 0;
		else if (e.type == EV_KEY && (e.code == BTN_TOOL_PEN || e.code == BTN_TOOL_RUBBER))
		{
			// the Marker (either end) in range of the glass, or out of it
			(e.code == BTN_TOOL_PEN ? fPenInRange : fRubberInRange) = e.value != 0;
			fGuard.MarkerRange(fPenInRange || fRubberInRange, NowMs());
		}
		else if (e.type == EV_SYN && e.code == SYN_REPORT)
		{
			bool down = fPenTouch;
			if (!down && !fPenWasDown)
				{ fPenMoved = false; continue; }			// hovering
			if (down && fPenWasDown && !fPenMoved)
				continue;
			double u = (double) fPenX / (double) fPenMaxX, v = (double) fPenY / (double) fPenMaxY;
			if (fSwapXY) { double t = u; u = v; v = t; }
			if (fFlipX) u = 1.0 - u;
			if (fFlipY) v = 1.0 - v;
			u *= fGlassWidth - 1;				// the panel's pixels
			v *= fGlassHeight - 1;
			RemarkableEvent::Kind kind = down && !fPenWasDown ? RemarkableEvent::kPenDown
									   : down ? RemarkableEvent::kPenMove : RemarkableEvent::kPenUp;
			fPenWasDown = down;
			fPenMoved = false;
			struct timespec now;
			clock_gettime(CLOCK_MONOTONIC, &now);
			long long ms = (long long) now.tv_sec * 1000 + now.tv_nsec / 1000000;
			if (kind == RemarkableEvent::kPenDown)
			{
				fRawDownU = u; fRawDownV = v; fRawDownAt = ms;
				if (fStroke == kNoStroke && fFit.Ready())
					fStroke = kStrokeFromDevice;
			}
			fRawUpU = u; fRawUpV = v; fRawUpAt = ms;
			if (fStroke != kStrokeFromDevice)
				continue;						// (AppLoad's stroke: its own points are the pen)
			if (kind == RemarkableEvent::kPenUp)
				fStroke = kNoStroke;
			double x, y;
			fFit.Map(u, v, &x, &y);
			event->x = (long) floor(x + 0.5);
			event->y = (long) floor(y + 0.5);
			event->key = -1;
			event->kind = kind;
			return true;
		}
	}
	return false;
}


// The Marker read directly, or not, from now on (the window's thread).  A
// stroke under way is ended where it is; the map learnt is kept, since the
// geometry has not changed.
void
QTFBPanel::SetDirectPen(bool direct)
{
	if (direct == (fPenFd >= 0))
		return;
	if (direct)
		OpenPenDevice(true);
	else
	{
		close(fPenFd);
		fPenFd = -1;
		fPenWasDown = fPenTouch = fPenMoved = false;
	}
	fStroke = kNoStroke;
	fprintf(stderr, "[host] qtfb: the Marker %s\n", fPenFd >= 0 ? "read directly" : "through AppLoad");
}


/*------------------------------------------------------------------------------
	The touch device read alongside AppLoad's touches, for what they do not
	carry: each contact's size and tool type, which tell the writing hand
	from a finger (PalmGuard.h, docs/host-remarkable.md "Palm rejection").
	The touches themselves are still AppLoad's.  It is the device with
	multitouch positions and no pen tool ("Elan touch input"); not grabbed.
	NEWTON_RM_PALM=off leaves it closed, NEWTON_RM_PALM_MAJOR the size that
	is a palm (21).
------------------------------------------------------------------------------*/

void
QTFBPanel::OpenTouchDevice(void)
{
	const char* palm = getenv("NEWTON_RM_PALM");
	if (palm != nil && strcmp(palm, "off") == 0)
		return;
	const char* major = getenv("NEWTON_RM_PALM_MAJOR");
	if (major != nil && atol(major) > 0)
		fGuard.fPalmMajor = atol(major);
	for (int i = 0; i < 16 && fTouchFd < 0; i++)
	{
		char path[32];
		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		const size_t bits = 8 * sizeof(long);
		unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
		unsigned long abs[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
		memset(keys, 0, sizeof(keys));
		memset(abs, 0, sizeof(abs));
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
		ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
		bool pen = ((keys[BTN_TOOL_PEN / bits] >> (BTN_TOOL_PEN % bits)) & 1) != 0;
		bool multitouch = ((abs[ABS_MT_TRACKING_ID / bits] >> (ABS_MT_TRACKING_ID % bits)) & 1) != 0
					   && ((abs[ABS_MT_POSITION_X / bits] >> (ABS_MT_POSITION_X % bits)) & 1) != 0;
		if (pen || !multitouch)
		{
			close(fd);
			continue;
		}
		fTouchFd = fd;
		bool sizes = ((abs[ABS_MT_TOUCH_MAJOR / bits] >> (ABS_MT_TOUCH_MAJOR % bits)) & 1) != 0;
		char name[128] = "";
		ioctl(fd, EVIOCGNAME(sizeof(name)), name);
		fprintf(stderr, "[host] qtfb: the touches' sizes from %s '%s'%s, a palm from %ld\n", path, name,
				sizes ? "" : " (it gives none: only its palm tool)", fGuard.fPalmMajor);
	}
}


void
QTFBPanel::ReadTouch(void)
{
	if (fTouchFd < 0)
		return;
	struct input_event e;
	ssize_t got;
	while ((got = read(fTouchFd, &e, sizeof(e))) == (ssize_t) sizeof(e))
	{
		if (e.type == EV_SYN && e.code == SYN_DROPPED)
		{
			// the kernel's buffer overflowed: the contacts are not known -
			// forgotten, rather than a palm kept on the glass for ever
			PalmGuard fresh;
			fresh.fHoldoffMs = fGuard.fHoldoffMs;
			fresh.fPalmMajor = fGuard.fPalmMajor;
			fresh.fMarkerNear = fGuard.fMarkerNear;
			fresh.fMarkerLeftAt = fGuard.fMarkerLeftAt;
			fGuard = fresh;
		}
		else if (e.type == EV_ABS && e.code == ABS_MT_SLOT)
			fGuard.Slot(e.value);
		else if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID)
			fGuard.TrackingId(e.value, NowMs());
		else if (e.type == EV_ABS && e.code == ABS_MT_TOUCH_MAJOR)
			fGuard.Major(e.value);
		else if (e.type == EV_ABS && e.code == ABS_MT_TOOL_TYPE)
			fGuard.ToolType(e.value);
	}
	if (got < 0 && errno == ENODEV)
	{
		close(fTouchFd);
		fTouchFd = -1;
	}
}


const char*
QTFBPanel::TouchRefused(long holdoffMs)
{
	ReadTouch();						// (AppLoad's touch came by way of xochitl: the device's is here already)
	fGuard.fHoldoffMs = holdoffMs;
	PalmGuard::Reason reason = fGuard.Refuses(NowMs());
	return reason == PalmGuard::kNotRefused ? nil : PalmGuard::ReasonName(reason);
}


// A point of the device's stroke and the one AppLoad gave for it (its
// first or last): the map learnt from them, if they are of the same moment
void
QTFBPanel::Pair(double u, double v, long long at, long x, long y)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	long long ms = (long long) now.tv_sec * 1000 + now.tv_nsec / 1000000;
	if (at == 0 || ms - at > 500)
		return;
	bool was = fFit.Ready(), wasFixed = fFit.Fixed();
	bool agreed = fFit.Add(u, v, (double) x, (double) y);
	if (wasFixed && !fFit.Fixed())
		fprintf(stderr, "[host] qtfb: the pen's 1:1 map disagreed with AppLoad %d times in a row (the panel's %.0f,%.0f is AppLoad's %ld,%ld): learning it\n",
				(int) PenFit::kFixedMisses, u, v, x, y);
	else if (!agreed)
		fprintf(stderr, "[host] qtfb: the pen's map dropped (the panel's %.0f,%.0f is AppLoad's %ld,%ld): AppLoad's points until it is learnt again\n", u, v, x, y);
	else if (!was && fFit.Ready())
		fprintf(stderr, "[host] qtfb: the pen's map learnt: x = %.4f u + %.4f v + %.1f, y = %.4f u + %.4f v + %.1f - the device's points from now on\n",
				fFit.fA, fFit.fB, fFit.fC, fFit.fD, fFit.fE, fFit.fF);
}


RemarkablePanel*
NewQTFBPanel(void)
{
	return new QTFBPanel;
}
