/*
	File:		comms/host/mail/HostMailKey.cpp

	Contains:	The mail passwords' key and what is sealed with it
				(HostMailKey.h).  The file is one line, the key's 32 bytes in
				hex.

	Host only (DEVIATION, host addition).
*/

#include "HostMailKey.h"
#include "HostSeal.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static char				gKeyFile[1100] = "";
static unsigned char	gKey[kHostSealKeySize];
static bool				gHaveKey = false;


void
HostMailSetKeyFile(const char* storePath)
{
	gHaveKey = false;
	memset(gKey, 0, sizeof(gKey));
	if (storePath != NULL)
		snprintf(gKeyFile, sizeof(gKeyFile), "%s.key", storePath);
	else
		gKeyFile[0] = 0;
}


static int
Nibble(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}


static bool
ReadKey(void)
{
	FILE* f = gKeyFile[0] != 0 ? fopen(gKeyFile, "rb") : NULL;
	if (f == NULL)
		return false;
	char line[2 * kHostSealKeySize];
	bool ok = fread(line, 1, sizeof(line), f) == sizeof(line);
	fclose(f);
	for (int i = 0; ok && i < kHostSealKeySize; ++i)
	{
		int high = Nibble(line[2 * i]), low = Nibble(line[2 * i + 1]);
		ok = high >= 0 && low >= 0;
		gKey[i] = (unsigned char) (ok ? high << 4 | low : 0);
	}
	memset(line, 0, sizeof(line));
	if (!ok)
		fprintf(stderr, "[mail] %s is not a key\n", gKeyFile);
	return ok;
}


// the key written for its user alone
static bool
WriteKey(void)
{
#ifdef _WIN32
	FILE* f = fopen(gKeyFile, "wb");
#else
	// (a file that was there - not a key - goes first, with its permissions)
	remove(gKeyFile);
	int fd = open(gKeyFile, O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
	FILE* f = fd >= 0 ? fdopen(fd, "wb") : NULL;
#endif
	if (f == NULL)
		return false;
	for (unsigned char byte : gKey)
		fprintf(f, "%02x", byte);
	fputc('\n', f);
	bool ok = !ferror(f);
	return fclose(f) == 0 && ok;
}


// the key had: the file's, or (make) a new one
static bool
HaveKey(bool make)
{
	if (gHaveKey)
		return true;
	gHaveKey = ReadKey();
	if (!gHaveKey && make)
	{
		gHaveKey = HostSealRandom(gKey, sizeof(gKey)) != 0;
		if (gHaveKey && gKeyFile[0] != 0 && !WriteKey())
			fprintf(stderr, "[mail] the key could not be kept in %s: the passwords are to be written again at the next start\n", gKeyFile);
	}
	return gHaveKey;
}


size_t
HostMailSealPassword(const char* password, unsigned char* out, size_t room)
{
	size_t size = strlen(password);
	if (room < size + kHostSealExtra || !HaveKey(true)
		|| !HostSeal(gKey, (const unsigned char*) password, size, out))
		return 0;
	return size + kHostSealExtra;
}


bool
HostMailOpenPassword(const unsigned char* sealed, size_t size, char* out, size_t room)
{
	if (room > 0)
		out[0] = 0;
	if (size < kHostSealExtra || room < size - kHostSealExtra + 1 || !HaveKey(false)
		|| !HostUnseal(gKey, sealed, size, (unsigned char*) out))
		return false;
	out[size - kHostSealExtra] = 0;
	return true;
}
