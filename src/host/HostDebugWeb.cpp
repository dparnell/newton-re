/*
	File:		host/HostDebugWeb.cpp

	Contains:	The debugger's web server (HostDebugWeb.h).

	HTTP/1.1, a request to a connection:
		GET /			the page (HostDebugger.html)
		GET /events		a text/event-stream: {"state": n} now and at each change
		POST /ask		a form, answered with JSON by the newt task; 409 when
						no script is waiting for the page
	The last two want the key in X-Debugger-Key.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <mutex>
#include <atomic>
#include <chrono>
#include <deque>
#include <list>
#include <random>
#include <string>
#include "HostDebugWeb.h"
#include "HostSockets.h"
#include <stdio.h>
#include <string.h>

extern const char gHostDebuggerPage[];			// HostDebugger.html (HostDebuggerPage.cpp, generated)

typedef std::chrono::steady_clock	Clock;

enum
{
	kMaxConnections = 16,
	kMaxHead = 8 * 1024,
	kMaxBody = 48 * 1024,
	kRequestSeconds = 10,				// for a request to arrive whole, an answer to be taken
	kHeartbeatSeconds = 5				// a stream's: how a page that has gone is found out
};

struct Connection
{
	int					fHandle;
	long				fId;
	std::string			fIn;
	std::string			fOut;
	bool				fStream = false;		// /events
	bool				fAsking = false;		// its question is with the newt task
	bool				fClosing = false;		// closed once fOut has gone
	bool				fDead = false;
	Clock::time_point	fSince;
};

struct Question
{
	long		fConnection;
	std::string	fForm;
};

// shared between the server's thread and the newt task
static std::mutex				gLock;
static std::deque<Question>		gQuestions;
static long						gAnswering = 0;			// whose question the newt task has (0 none)
static std::deque<Question>		gAnswers;				// (fForm: the JSON)
static int						gState = kHostDebugWebRunning;
static std::atomic<int>			gPages(0);

static std::thread*				gThread = nullptr;
static std::atomic<bool>		gStopping(false);
static int						gListener = -1;
static bool						gForOthers = false;
static std::string				gAddress;
static std::string				gKey;


static std::string
Response(const char* status, const char* type, const std::string& body)
{
	char length[32];
	snprintf(length, sizeof(length), "%lu", (unsigned long) body.size());
	return std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + length
		+ "\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
		  "Referrer-Policy: no-referrer\r\n"
		  "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
		  "connect-src 'self'; img-src data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n\r\n" + body;
}

static void
Refuse(Connection& c, const char* status, const char* why)
{
	c.fOut += Response(status, "application/json", std::string("{\"error\":\"") + why + "\"}");
	c.fClosing = true;
}

static std::string
StateEvent(int state)
{
	char event[64];
	snprintf(event, sizeof(event), "data: {\"state\": %d}\n\n", state);
	return event;
}

static char
Lower(char c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

// A header's value, "" when it is not there.
static std::string
Header(const std::string& head, const char* name)
{
	size_t length = strlen(name);
	for (size_t at = head.find("\r\n"); at != std::string::npos; at = head.find("\r\n", at))
	{
		at += 2;
		size_t i = 0;
		while (i < length && at + i < head.size() && Lower(head[at + i]) == Lower(name[i]))
			i++;
		if (i < length || at + i >= head.size() || head[at + i] != ':')
			continue;
		size_t from = head.find_first_not_of(" \t", at + length + 1);
		size_t to = head.find("\r\n", at);
		if (to == std::string::npos)
			to = head.size();
		return from == std::string::npos || from >= to ? std::string() : head.substr(from, to - from);
	}
	return std::string();
}

static bool
SameKey(const std::string& given)
{
	unsigned char different = given.size() != gKey.size();
	for (size_t i = 0; i < gKey.size(); i++)
		different |= (unsigned char) (gKey[i] ^ (i < given.size() ? given[i] : 0));
	return different == 0;
}


// What has come in looked at: the request answered, or passed on, once it
// is all there.
static void
Request(Connection& c)
{
	size_t end = c.fIn.find("\r\n\r\n");
	if (end == std::string::npos)
	{
		if (c.fIn.size() > kMaxHead)
			Refuse(c, "431 Request Header Fields Too Large", "too long");
		return;
	}
	std::string head = c.fIn.substr(0, end);
	std::string line = head.substr(0, head.find("\r\n"));
	size_t space = line.find(' ');
	size_t space2 = space == std::string::npos ? space : line.find(' ', space + 1);
	if (space2 == std::string::npos)
		return Refuse(c, "400 Bad Request", "not a request");
	std::string method = line.substr(0, space);
	std::string path = line.substr(space + 1, space2 - space - 1);
	path = path.substr(0, path.find('?'));
	if (method == "GET" && path == "/")
	{
		c.fOut += Response("200 OK", "text/html; charset=utf-8", gHostDebuggerPage);
		c.fClosing = true;
		return;
	}
	if (!(method == "GET" && path == "/events") && !(method == "POST" && path == "/ask"))
		return Refuse(c, "404 Not Found", "nothing here");
	if (!SameKey(Header(head, "X-Debugger-Key")))
		return Refuse(c, "403 Forbidden", "key");
	if (method == "GET")
	{
		c.fStream = true;
		std::lock_guard<std::mutex> hold(gLock);
		c.fOut += "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
				  "Connection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n" + StateEvent(gState);
		return;
	}
	unsigned long length = 0;
	std::string given = Header(head, "Content-Length");
	if (given.empty() || given.size() > 6 || sscanf(given.c_str(), "%lu", &length) != 1)
		return Refuse(c, "411 Length Required", "no length");
	if (length > kMaxBody)
		return Refuse(c, "413 Content Too Large", "too long");
	if (c.fIn.size() < end + 4 + length)
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (gState != kHostDebugWebStopped)
		return Refuse(c, "409 Conflict", "running");
	c.fAsking = true;
	gQuestions.push_back({ c.fId, c.fIn.substr(end + 4, length) });
}


static void
Serve(void)
{
	std::list<Connection> connections;
	long nextId = 1;
	int told = -1;
	while (!gStopping.load())
	{
		bool busy = false;
		int handle;
		while (connections.size() < kMaxConnections && HostTCPAccept(gListener, &handle, nullptr, nullptr) == kHostSocketOK)
		{
			connections.emplace_back();
			connections.back().fHandle = handle;
			connections.back().fId = nextId++;
			connections.back().fSince = Clock::now();
			busy = true;
		}
		// the answers, and the state when it has changed (after them: the
		// answer that lets the script go comes before the news that it has)
		int state;
		{
			std::lock_guard<std::mutex> hold(gLock);
			state = gState;
			for (; !gAnswers.empty(); gAnswers.pop_front())
				for (Connection& c : connections)
					if (c.fId == gAnswers.front().fConnection)
					{
						if (gAnswers.front().fForm.empty())
							Refuse(c, "409 Conflict", "running");
						else
							c.fOut += Response("200 OK", "application/json", gAnswers.front().fForm);
						c.fAsking = false;
						c.fClosing = true;
						c.fSince = Clock::now();
					}
		}
		int pages = 0;
		Clock::time_point now = Clock::now();
		for (Connection& c : connections)
		{
			bool waited = now - c.fSince > std::chrono::seconds(c.fStream ? kHeartbeatSeconds : kRequestSeconds);
			if (c.fStream)
			{
				if (state != told)
					c.fOut += StateEvent(state);
				else if (waited)
				{
					if (!c.fOut.empty())
						c.fDead = true;				// (it has taken nothing since the last)
					c.fOut += ": here\n\n";
					c.fSince = now;
				}
			}
			else if (waited && !c.fAsking)
				c.fDead = true;
			char buffer[4096];
			size_t count;
			int result;
			while (!c.fDead && (result = HostSocketReceive(c.fHandle, buffer, sizeof(buffer), &count)) != kHostSocketWouldBlock)
			{
				busy = true;
				if (result != kHostSocketOK)
					c.fDead = true;
				else if (!c.fStream && !c.fAsking && !c.fClosing)
				{
					c.fIn.append(buffer, count);
					Request(c);
				}
			}
			while (!c.fDead && !c.fOut.empty())
			{
				result = HostSocketSend(c.fHandle, c.fOut.data(), c.fOut.size(), &count);
				if (result == kHostSocketWouldBlock)
					break;
				if (result != kHostSocketOK)
					c.fDead = true;
				else
					c.fOut.erase(0, count);
				busy = true;
			}
			if (c.fClosing && c.fOut.empty())
			{
				HostSocketShutdown(c.fHandle);
				c.fDead = true;
			}
			if (c.fStream && !c.fDead)
				pages++;
		}
		told = state;
		gPages = pages;
		for (std::list<Connection>::iterator c = connections.begin(); c != connections.end(); )
			if (c->fDead)
			{
				HostSocketClose(c->fHandle);
				c = connections.erase(c);
			}
			else
				++c;
		if (!busy)
			std::this_thread::sleep_for(std::chrono::milliseconds(15));
	}
	for (Connection& c : connections)
		HostSocketClose(c.fHandle);
	gPages = 0;
}


// Whether something answers at the port already.  (Asked, because on Windows
// a second program may bind a port that is in use, and would hear nothing.)
static bool
Taken(unsigned short port)
{
	int handle;
	if (HostTCPConnect(0x7F000001, port, &handle) != kHostSocketOK)
		return false;
	int result = kHostSocketWouldBlock;
	for (int i = 0; i < 20 && result == kHostSocketWouldBlock; i++)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		result = HostSocketConnected(handle);
	}
	HostSocketClose(handle);
	return result == kHostSocketOK;
}


// The address others would find this computer at: a home network's first.
static uint32_t
OwnAddress(void)
{
	uint32_t addresses[16];
	int count = 0;
	uint32_t best = 0x7F000001;
	int bestRank = 0;
	if (HostInterfaceAddresses(addresses, 16, &count) != kHostSocketOK)
		return best;
	for (int i = 0; i < count && i < 16; i++)
	{
		uint32_t a = addresses[i];
		int rank = (a >> 24) == 127 ? 0 : (a >> 16) == 0xA9FE ? 1 : (a >> 20) == 0xAC1 ? 2 : (a >> 24) == 10 ? 4 : (a >> 16) == 0xC0A8 ? 5 : 3;
		if (rank > bestRank)
		{
			best = a;
			bestRank = rank;
		}
	}
	return best;
}


bool
HostDebugWebStart(bool others, unsigned short port)
{
	HostDebugWebStop();
	HostSocketsInit();
	bool listening = false;
	for (int i = 0; i < 10 && !listening; i++)
	{
		uint16_t p = port == 0 ? 0 : (uint16_t) (port + i);
		if (p != 0 && Taken(p))
			continue;
		listening = HostTCPListen(others ? 0 : 0x7F000001, &p, &gListener) == kHostSocketOK;
		if (listening)
			port = p;
	}
	if (!listening)
		return false;
	uint32_t a = others ? OwnAddress() : 0x7F000001;
	char address[64];
	snprintf(address, sizeof(address), "http://%u.%u.%u.%u:%u/", (unsigned) (a >> 24), (unsigned) (a >> 16) & 255,
			 (unsigned) (a >> 8) & 255, (unsigned) a & 255, (unsigned) port);
	gAddress = address;
	gForOthers = others;
	// (short enough to type from the Newton's screen, with nothing in it
	// that looks like something else)
	static const char kLetters[] = "abcdefghjkmnpqrstuvwxyz23456789";
	std::random_device random;
	std::uniform_int_distribution<int> letter(0, (int) sizeof(kLetters) - 2);
	gKey.clear();
	for (int i = 0; i < 8; i++)
		gKey += kLetters[letter(random)];
	gStopping = false;
	gThread = new std::thread(Serve);
	return true;
}


void
HostDebugWebStop(void)
{
	if (gThread == nullptr)
		return;
	gStopping = true;
	gThread->join();
	delete gThread;
	gThread = nullptr;
	HostSocketClose(gListener);
	gListener = -1;
	gAddress.clear();
	gKey.clear();
	gForOthers = false;
	std::lock_guard<std::mutex> hold(gLock);
	gQuestions.clear();
	gAnswers.clear();
	gAnswering = 0;
}


const char*	HostDebugWebAddress(void)		{ return gAddress.c_str(); }
const char*	HostDebugWebKey(void)			{ return gKey.c_str(); }
bool		HostDebugWebForOthers(void)		{ return gForOthers; }
int			HostDebugWebPages(void)			{ return gPages.load(); }


void
HostDebugWebSetState(int state)
{
	std::lock_guard<std::mutex> hold(gLock);
	gState = state;
	if (state == kHostDebugWebStopped)
		return;
	// nobody is left to answer these
	if (gAnswering != 0)
		gAnswers.push_back({ gAnswering, "" });
	gAnswering = 0;
	for (; !gQuestions.empty(); gQuestions.pop_front())
		gAnswers.push_back({ gQuestions.front().fConnection, "" });
}


bool
HostDebugWebNext(char* form, long size)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (gQuestions.empty())
		return false;
	snprintf(form, size, "%s", gQuestions.front().fForm.c_str());
	gAnswering = gQuestions.front().fConnection;
	gQuestions.pop_front();
	return true;
}


void
HostDebugWebAnswer(const char* json)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (gAnswering != 0)
		gAnswers.push_back({ gAnswering, json });
	gAnswering = 0;
}
