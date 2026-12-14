// Host unit test for the mail passwords' sealing (comms/host/mail/
// HostMailKey.h, over print/host/tls/HostSeal.h): AES-256-GCM against a
// published vector, a password sealed and opened, the key kept in its file
// for its user alone, and nothing opened with another key or once changed.

#include "HostMailKey.h"
#include "HostSeal.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char* kStore = "test_HostMailKey.store";
static const char* kKey = "test_HostMailKey.store.key";


int
main()
{
	// the GCM specification's test case 14: a key and a nonce of noughts,
	// sixteen noughts sealed
	unsigned char key[kHostSealKeySize] = { 0 };
	unsigned char vector[12 + 16 + 16] = { 0 };
	static const unsigned char kSealed[32] = {
		0xce, 0xa7, 0x40, 0x3d, 0x4d, 0x60, 0x6b, 0x6e, 0x07, 0x4e, 0xc5, 0xd3, 0xba, 0xf3, 0x9d, 0x18,
		0xd0, 0xd1, 0xc8, 0xa7, 0x99, 0x99, 0x6b, 0xf0, 0x26, 0x5b, 0x98, 0xb5, 0xd4, 0x8a, 0xb9, 0x19 };
	memcpy(vector + 12, kSealed, sizeof(kSealed));
	unsigned char plain[16], noughts[16] = { 0 };
	memset(plain, 1, sizeof(plain));
	EXPECT(HostUnseal(key, vector, sizeof(vector), plain) && memcmp(plain, noughts, 16) == 0);

	remove(kKey);
	HostMailSetKeyFile(kStore);
	const char* password = "p\xc3\xa4ssword, tests only";
	unsigned char sealed[128], again[128];
	char opened[128];
	EXPECT(!HostMailOpenPassword(vector, sizeof(vector), opened, sizeof(opened)));		// (no key, and none made to open one)
	FILE* f = fopen(kKey, "rb");
	EXPECT(f == NULL);
	if (f != NULL)
		fclose(f);
	size_t size = HostMailSealPassword(password, sealed, sizeof(sealed));
	EXPECT(size == strlen(password) + kHostSealExtra);
	EXPECT(HostMailSealPassword(password, again, sizeof(again)) == size && memcmp(sealed, again, size) != 0);	// (a nonce of its own)
	EXPECT(HostMailOpenPassword(sealed, size, opened, sizeof(opened)) && strcmp(opened, password) == 0);
	EXPECT(HostMailSealPassword(password, again, 20) == 0);
	EXPECT(!HostMailOpenPassword(sealed, size, opened, 10));

	// newton started again: the key its file's
	HostMailSetKeyFile(kStore);
	EXPECT(HostMailOpenPassword(sealed, size, opened, sizeof(opened)) && strcmp(opened, password) == 0);
#ifndef _WIN32
	struct stat info;
	EXPECT(stat(kKey, &info) == 0 && (info.st_mode & 0777) == 0600);
#endif

	// changed, or cut
	sealed[14] ^= 1;
	EXPECT(!HostMailOpenPassword(sealed, size, opened, sizeof(opened)) && opened[0] == 0);
	sealed[14] ^= 1;
	EXPECT(!HostMailOpenPassword(sealed, size - 1, opened, sizeof(opened)));
	EXPECT(!HostMailOpenPassword(sealed, 5, opened, sizeof(opened)));

	// a store copied without the key, and then given one of its own
	remove(kKey);
	HostMailSetKeyFile(kStore);
	EXPECT(!HostMailOpenPassword(sealed, size, opened, sizeof(opened)));
	EXPECT(HostMailSealPassword(password, again, sizeof(again)) == size);
	EXPECT(!HostMailOpenPassword(sealed, size, opened, sizeof(opened)));
	EXPECT(HostMailOpenPassword(again, size, opened, sizeof(opened)) && strcmp(opened, password) == 0);

	// no store file: a key for as long as newton runs
	HostMailSetKeyFile(NULL);
	EXPECT(HostMailSealPassword(password, sealed, sizeof(sealed)) == size);
	EXPECT(HostMailOpenPassword(sealed, size, opened, sizeof(opened)) && strcmp(opened, password) == 0);

	remove(kKey);
	printf(failures == 0 ? "test_HostMailKey: all passed\n" : "test_HostMailKey: %d FAILED\n", failures);
	return failures != 0;
}
