// The cellular engine's parsing (hal/host/HostCellular.h): UCS2 message bodies
// to and from UTF-8, the module's time stamps, and +CMGR's header - each
// against a line as the A7682E gives it (lilyphone1's notes) or a value
// worked out by hand.  The engine's conversation with a module is
// tools/modem/fakecell.py's (ctest host.NewtonCellular), but for what that
// one cannot time: the last call's end told only when the next is dialled.

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <mutex>
#include <chrono>
#include <string>

#include "HostCellular.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)


static void
TestUCS2()
{
	char out[128];
	EXPECT(HostCellularUCS2ToUTF8("004C0069006B00650064", out, sizeof(out)) && strcmp(out, "Liked") == 0);
	// a curly quote (U+201C), an e acute (U+00E9), and an emoji above the
	// BMP (U+1F600) as its surrogate pair
	EXPECT(HostCellularUCS2ToUTF8("201C00E9D83DDE00", out, sizeof(out)) && strcmp(out, "\xE2\x80\x9C\xC3\xA9\xF0\x9F\x98\x80") == 0);
	EXPECT(!HostCellularUCS2ToUTF8("004", out, sizeof(out)));			// not a whole unit
	EXPECT(!HostCellularUCS2ToUTF8("DE00", out, sizeof(out)));			// a trailing surrogate alone
	EXPECT(!HostCellularUCS2ToUTF8("D83D0041", out, sizeof(out)));		// a leading one without its pair
	EXPECT(!HostCellularUCS2ToUTF8("00G1", out, sizeof(out)));

	EXPECT(HostCellularUTF8ToUCS2("Hi", out, sizeof(out)) && strcmp(out, "00480069") == 0);
	EXPECT(HostCellularUTF8ToUCS2("\xE2\x80\x9C\xF0\x9F\x98\x80", out, sizeof(out)) && strcmp(out, "201CD83DDE00") == 0);
	EXPECT(HostCellularUTF8ToUCS2("+61412345678", out, sizeof(out)) && strcmp(out, "002B00360031003400310032003300340035003600370038") == 0);
	EXPECT(!HostCellularUTF8ToUCS2("\xC3", out, sizeof(out)));			// cut short
	EXPECT(!HostCellularUTF8ToUCS2("abcdef", out, 9));					// no room

	// a round trip
	char back[128];
	const char* text = "caf\xC3\xA9 \xE2\x80\x94 \xF0\x9F\x91\x8D";
	EXPECT(HostCellularUTF8ToUCS2(text, out, sizeof(out)) && HostCellularUCS2ToUTF8(out, back, sizeof(back)) && strcmp(back, text) == 0);
}


static void
TestStamps()
{
	long long seconds;
	long offset;
	bool hasOffset;
	// 2025-09-04 10:22:33 at UTC+10 (+40 quarter hours) is 00:22:33 UTC:
	// 20335 days after 1970-01-01
	EXPECT(HostCellularParseStamp("25/09/04,10:22:33+40", &seconds, &offset, &hasOffset));
	EXPECT(seconds == 20335LL * 86400 + 22 * 60 + 33 && offset == 600 && hasOffset);
	// across midnight backwards: 2025-01-01 05:00 at UTC+9:30 (+38) is
	// 2024-12-31 19:30 UTC
	EXPECT(HostCellularParseStamp("25/01/01,05:00:00+38", &seconds, &offset, &hasOffset));
	EXPECT(seconds == 20088LL * 86400 + 19 * 3600 + 30 * 60 && offset == 570);
	// west of Greenwich
	EXPECT(HostCellularParseStamp("26/10/12,08:00:00-28", &seconds, &offset, &hasOffset));
	EXPECT(offset == -420 && seconds == 20738LL * 86400 + 15 * 3600);
	// no zone given
	EXPECT(HostCellularParseStamp("26/10/12,08:00:00", &seconds, &offset, &hasOffset));
	EXPECT(!hasOffset && offset == 0 && seconds == 20738LL * 86400 + 8 * 3600);
	EXPECT(!HostCellularParseStamp("garbage", &seconds, &offset, &hasOffset));
	EXPECT(!HostCellularParseStamp("26/13/12,08:00:00", &seconds, &offset, &hasOffset));
}


static void
TestCMGR()
{
	char number[32], stamp[40];
	long dcs;
	// with AT+CSDH=1: <tooa>,<fo>,<pid>,<dcs> after the stamp, then the
	// service centre's number quoted
	HostCellularParseCMGR("+CMGR: \"REC UNREAD\",\"+61412345678\",,\"25/09/04,10:22:33+40\",145,4,0,8,\"+61418706700\",145,7",
						  number, sizeof(number), stamp, sizeof(stamp), &dcs);
	EXPECT(strcmp(number, "+61412345678") == 0 && strcmp(stamp, "25/09/04,10:22:33+40") == 0 && dcs == 8);
	// the sender in the SIM's phone book: an <alpha> quoted before the stamp
	HostCellularParseCMGR("+CMGR: \"REC READ\",\"+61412345678\",\"Mum\",\"25/09/04,10:22:33+40\",145,4,0,0,\"+61418706700\",145,5",
						  number, sizeof(number), stamp, sizeof(stamp), &dcs);
	EXPECT(strcmp(number, "+61412345678") == 0 && strcmp(stamp, "25/09/04,10:22:33+40") == 0 && dcs == 0);
	// without AT+CSDH: no coding scheme
	HostCellularParseCMGR("+CMGR: \"REC READ\",\"+61412345678\",,\"25/09/04,10:22:33+40\"",
						  number, sizeof(number), stamp, sizeof(stamp), &dcs);
	EXPECT(strcmp(stamp, "25/09/04,10:22:33+40") == 0 && dcs == -1);
}


// A module on the engine's link: every command is OK, the network is home
static std::mutex	gModuleLock;
static std::string	gToRead, gWritten;
static bool			gInCall = false;			// (a call the module lists)
static std::string	gBeforeOK;					// said before the next dial's answer
static bool			gRefuse = false;			// the next dial is an ERROR

static long
ModuleRead(void*, unsigned char* bytes, long size, long timeoutMs)
{
	for (long waited = 0;; waited++)
	{
		{
			std::lock_guard<std::mutex> hold(gModuleLock);
			long n = (long) gToRead.size() < size ? (long) gToRead.size() : size;
			memcpy(bytes, gToRead.data(), (size_t) n);
			gToRead.erase(0, (size_t) n);
			if (n > 0 || waited >= timeoutMs)
				return n;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

static void
ModuleWrite(void*, const void* bytes, long size)
{
	std::lock_guard<std::mutex> hold(gModuleLock);
	gWritten.append((const char*) bytes, (size_t) size);
	size_t end;
	while ((end = gWritten.find('\r')) != std::string::npos)
	{
		std::string command = gWritten.substr(0, end);
		gWritten.erase(0, end + 1);
		const char* result = "OK";
		if (command.find("+CPIN?") != std::string::npos)
			gToRead += "\r\n+CPIN: READY\r\n";
		else if (command.find("+CREG?") != std::string::npos)
			gToRead += "\r\n+CREG: 0,1\r\n";
		else if (command.find("+CLCC") != std::string::npos && gInCall)
			gToRead += "\r\n+CLCC: 1,0,2,0,0,\"5551234\",145\r\n";
		else if (command.find("+CHUP") != std::string::npos)
			gInCall = false;
		else if (command.find("ATD") != std::string::npos)
		{
			gToRead += gBeforeOK;
			gBeforeOK.clear();
			gInCall = !gRefuse;
			if (gRefuse)
				result = "ERROR";
			gRefuse = false;
		}
		gToRead += std::string("\r\n") + result + "\r\n";
	}
}

static HostCellStatusInfo
Status()
{
	HostCellStatusInfo status;
	HostCellularStatus(&status);
	return status;
}

// Within five seconds
template <class Test> static bool
Soon(Test test)
{
	for (int i = 0; i < 500; i++)
	{
		if (test())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return false;
}

static int
EndsTold()
{
	int ends = 0;
	HostCellEvent event;
	while (HostCellularNextEvent(&event, kHostCellReaderTool))
		ends += event.kind == kHostCellEventEnded;
	return ends;
}

static void
TestRedial()
{
	static const HostCellularLink link = { nullptr, ModuleRead, ModuleWrite, nullptr };
	std::thread(HostCellularRun, &link).detach();
	EXPECT(Soon([] { return Status().state == kHostCellHome; }));
	auto listed = [] { std::lock_guard<std::mutex> hold(gModuleLock); return gInCall; };

	// asked for, it is dialling at once, whatever the module is doing
	EXPECT(HostCellularDial("5551234"));
	EXPECT(Status().call == kHostCellCallDialing && strcmp(Status().number, "5551234") == 0);
	EXPECT(Soon(listed));

	// hung up, and the end told only when the next call is dialled: that
	// call goes on, and nothing says it has ended
	EXPECT(HostCellularHangUp());
	EXPECT(Soon([] { return Status().call == kHostCellCallIdle; }));
	EXPECT(EndsTold() == 1);
	{
		std::lock_guard<std::mutex> hold(gModuleLock);
		gBeforeOK = "\r\nVOICE CALL: END: 0\r\n";
	}
	EXPECT(HostCellularDial("5556789"));
	EXPECT(Status().call == kHostCellCallDialing && strcmp(Status().number, "5556789") == 0);
	EXPECT(Soon(listed));
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	EXPECT(Status().call == kHostCellCallDialing && EndsTold() == 0);

	// its own end is told
	{
		std::lock_guard<std::mutex> hold(gModuleLock);
		gInCall = false;
		gToRead += "\r\nVOICE CALL: END: 0\r\n";
	}
	EXPECT(Soon([] { return Status().call == kHostCellCallIdle; }));
	EXPECT(EndsTold() == 1);

	// and so is that of one the module refuses
	{
		std::lock_guard<std::mutex> hold(gModuleLock);
		gRefuse = true;
	}
	EXPECT(HostCellularDial("5551234"));
	EXPECT(Soon([] { return Status().call == kHostCellCallIdle; }));
	EXPECT(EndsTold() == 1);
}


int
main()
{
	TestUCS2();
	TestStamps();
	TestCMGR();
	TestRedial();
	if (failures == 0)
		printf("test_HostCellular: all passed\n");
	fflush(stdout);
	_Exit(failures == 0 ? 0 : 1);		// (the engine's thread never ends)
}
