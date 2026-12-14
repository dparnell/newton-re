// Host unit test for the flash store (src/stores/flash/FlashStore.h) on the
// internal flash (Flash.h) over the host's flash chips (hal/host/HostFlash.h):
// formatting, objects made, written, resized, replaced and deleted under
// the store's transactions (committed by the last unlock, undone by
// Abort), separate transactions, enough churn to make the store compact
// its blocks into the spare, and the store read back from the file.
//
// Runs as the kernel services task of a booted OS, as test_Flash does.

#include "FlashStore.h"
#include "MuxStore.h"
#include "MemoryAllocator.h"
#include "HostFlash.h"
#include "Host.h"
#include "Boot.h"
#include "UserBoot.h"
#include "OSErrors.h"
#include "host/TaskRuntime.h"
#include "host/RomBugs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char*	kFlashFile = "test_FlashStore.flash";


static Boolean
Holds(TStore* store, PSSId id, const char* text, long length = -1)
{
	if (length < 0)
		length = (long) strlen(text);
	long size = 0;
	if (store->GetObjectSize(id, &size) != noErr || size != length)
		return false;
	char buffer[256];
	if (size > (long) sizeof(buffer))
		return false;
	if (store->Read(id, 0, buffer, size) != noErr)
		return false;
	return memcmp(buffer, text, size) == 0;
}


static TNewInternalFlash*	gFlash;

static TFlashStore*
OpenStore(void)
{
	alignas(TNewInternalFlash) char memory[sizeof(TNewInternalFlash)];
	TNewInternalFlash::ClassInfo()->MakeAt(memory);
	TNewInternalFlash* boot = (TNewInternalFlash*) memory;
	boot->InitForReservedBlock(THeapAllocator::GetGlobalAllocator(), TNewInternalFlash::kMapWindows);
	boot->CleanUp();

	gFlash = (TNewInternalFlash*) TFlash::New("TNewInternalFlash");
	gFlash->Init(THeapAllocator::GetGlobalAllocator());
	TFlashStore* store = (TFlashStore*) TStore::New("TFlashStore");
	EXPECT(store != nil);
	EXPECT(store->Init(nil, gInternalFlashStoreSize, 0, 0, kFlashStoreUsesTFlash, gFlash) == noErr);
	return store;
}


static void
CloseStore(TFlashStore* store)
{
	store->Delete();
	gFlash->Delete();
}


static void
TestObjects(TFlashStore* store, PSSId* kept)
{
	Boolean flag = false;
	EXPECT(store->NeedsFormat(&flag) == noErr && flag);
	EXPECT(store->Format() == noErr);
	EXPECT(store->NeedsFormat(&flag) == noErr && !flag);
	EXPECT(store->IsReadOnly(&flag) == noErr && !flag);
	EXPECT(strcmp(store->StoreKind(), "Internal") == 0);
	EXPECT(store->fBlockSize == 0x20000 && store->fBlockCount == 30);
	PSSId root = 0;
	long size = -1;
	EXPECT(store->GetRootId(&root) == noErr && root == kFlashRootObjectId);
	EXPECT(store->GetObjectSize(root, &size) == noErr && size == 0);

	// (every change locks the store itself: one made with no lock of the
	// caller's commits at once)
	PSSId a = 0, b = 0;

	// made and committed
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->NewObject((char*) "hello", 5, &a) == noErr && a != 0);
	EXPECT(store->NewObject(8, &b) == noErr && b != a);
	EXPECT(store->InTransaction());
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(!store->InTransaction());
	EXPECT(Holds(store, a, "hello"));
	char buffer[64];
	memset(buffer, 0, sizeof(buffer));
	EXPECT(store->Read(b, 0, buffer, 8) == noErr && (unsigned char) buffer[0] == 0xFF);	// never written: blank flash

	// a change undone by Abort ...
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(a, 0, (char*) "HE", 2) == noErr);
	EXPECT(Holds(store, a, "HEllo"));
	EXPECT(store->Abort() == noErr);
	EXPECT(Holds(store, a, "hello"));
	// ... and kept by the last unlock
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(a, 0, (char*) "HE", 2) == noErr);
	EXPECT(store->Write(a, 3, (char*) "LO", 2) == noErr);
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(Holds(store, a, "HElLO"));

	// overruns
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(a, 4, (char*) "abc", 3) == kSError_ObjectOverRun);
	EXPECT(store->Read(a, 3, buffer, 5) == kSError_ObjectOverRun);
	EXPECT(store->UnlockStore() == noErr);

	// resized, replaced, deleted
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->SetObjectSize(a, 8) == noErr);
	EXPECT(store->GetObjectSize(a, &size) == noErr && size == 8);
	EXPECT(store->SetObjectSize(a, 2) == noErr);
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(Holds(store, a, "HE"));
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->ReplaceObject(a, (char*) "goodbye", 7) == noErr);
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(Holds(store, a, "goodbye"));
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->DeleteObject(b) == noErr);
	EXPECT(store->Abort() == noErr);
	EXPECT(store->GetObjectSize(b, &size) == noErr && size == 8);
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->DeleteObject(b) == noErr);
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(store->GetObjectSize(b, &size) == kSError_ObjectNotFound);
	EXPECT(store->GetObjectSize(0, &size) == kSError_BadPSSID);

	// a separate transaction outlives the store's abort, and its own
	// abort undoes it
	PSSId c = 0;
	EXPECT(store->NewWithinTransaction(4, &c) == noErr && c != 0);
	EXPECT(store->InSeparateTransaction(c));
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(c, 0, (char*) "four", 4) == noErr);
	EXPECT(store->Write(a, 0, (char*) "G", 1) == noErr);
	EXPECT(store->Abort() == noErr);
	EXPECT(Holds(store, a, "goodbye"));
	EXPECT(Holds(store, c, "four"));
	EXPECT(store->SeparatelyAbort(c) == noErr);
	EXPECT(store->GetObjectSize(c, &size) == kSError_ObjectNotFound);
	// or joins the store's
	EXPECT(store->NewWithinTransaction(2, &c) == noErr);
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(c, 0, (char*) "hi", 2) == noErr);
	EXPECT(store->AddToCurrentTransaction(c) == noErr);
	EXPECT(store->UnlockStore() == noErr);
	EXPECT(!store->InSeparateTransaction(c));
	EXPECT(Holds(store, c, "hi"));

	long total = 0, used = 0;
	EXPECT(store->GetStoreSizes(&total, &used) == noErr && total > 0x300000 && used > 0 && used < total);
	kept[0] = a;
	kept[1] = c;
}


// Objects made and deleted until the store has been round every block and
// had to compact some: the ones kept all along must still read back.
static void
TestCompaction(TFlashStore* store, PSSId* kept)
{
	static char data[0x1000];
	for (int i = 0; i < (int) sizeof(data); i++)
		data[i] = (char) (i * 7);
	ULong erasesBefore = gHostFlashErases;
	PSSId survivors[16];
	int count = 0;
	for (int round = 0; round < 1200; round++)
	{
		EXPECT(store->LockStore() == noErr);
		PSSId id = 0;
		NewtonErr err = store->NewObject(data, sizeof(data), &id);
		EXPECT(err == noErr);
		EXPECT(store->UnlockStore() == noErr);
		if (err != noErr)
			break;
		if (round % 100 == 0 && count < 16)
			survivors[count++] = id;
		else
		{
			EXPECT(store->LockStore() == noErr);
			EXPECT(store->DeleteObject(id) == noErr);
			EXPECT(store->UnlockStore() == noErr);
		}
	}
	EXPECT(gHostFlashErases > erasesBefore);		// it compacted
	for (int i = 0; i < count; i++)
	{
		long size = 0;
		EXPECT(store->GetObjectSize(survivors[i], &size) == noErr && size == (long) sizeof(data));
		char back[0x100];
		EXPECT(store->Read(survivors[i], 0x800, back, sizeof(back)) == noErr && memcmp(back, data + 0x800, sizeof(back)) == 0);
	}
	EXPECT(Holds(store, kept[0], "goodbye"));
	EXPECT(Holds(store, kept[1], "hi"));
	kept[2] = count > 0 ? survivors[count - 1] : 0;
}


// The flash store wrapped as every task sees it: a TMuxStore, whose
// changes go through its monitor.
static void
TestMuxStore(PSSId* kept)
{
	EXPECT(HostFlashOpen(kFlashFile) == noErr);
	TFlashStore* flash = OpenStore();
	TMuxStore* store = (TMuxStore*) TStore::New("TMuxStore");
	EXPECT(store != nil);
	EXPECT(store->SetStore(flash, 0) == noErr);
	EXPECT(store->GetStore() == flash);
	EXPECT(strcmp(store->StoreKind(), "Internal") == 0);
	EXPECT(Holds(store, kept[0], "goodbye"));
	PSSId id = 0;
	EXPECT(store->NewObject((char*) "through the monitor", 19, &id) == noErr && id != 0);
	EXPECT(Holds(store, id, "through the monitor"));
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(id, 0, (char*) "THROUGH", 7) == noErr);
	EXPECT(store->Abort() == noErr);
	EXPECT(Holds(store, id, "through the monitor"));
	EXPECT(store->DeleteObject(id) == noErr);
	long size = 0;
	EXPECT(store->GetObjectSize(id, &size) == kSError_ObjectNotFound);
	store->Delete();		// the flash store with it
	gFlash->Delete();
	HostFlashClose();
}


// The lookup cache's sets: the ROM masks the hash with ~fWays (ROM bug),
// so a set can start anywhere bit 3 is clear and the sets overlap; fixed,
// a set starts on a boundary of eight.
static void
TestLookupCache(void)
{
	Boolean misaligned = false;
	for (int fixed = 0; fixed < 2; fixed++)
	{
		SetRomBugFixed(fixed != 0);
		for (PSSId id = 1; id < 64; id++)
		{
			TFlashStoreLookupCache cache;
			EXPECT(cache.Init(64) == noErr);
			cache.Add(id, 0x100 + id, kFlashObjCommitted);
			EXPECT(cache.Lookup(id, kFlashObjCommitted) == 0x100 + id);
			for (ULong i = 0; i < cache.fSize; i++)
				if (cache.fEntries[i].fId == id)
				{
					if (fixed)
						EXPECT((i & 7) == 0);		// the first way of an aligned set
					else if ((i & 7) != 0)
						misaligned = true;
				}
			cache.Destroy();
		}
	}
	EXPECT(misaligned);			// the ROM's sets do overlap
	SetRomBugFixed(true);
}


// A RAM store's memory (TStoreDriver): 0x40 persistent offsets held a byte
// a word in lane 3 (of plane 0), then 0x40 of plain memory.
static void
TestStoreDriver(void)
{
	alignas(4) static char persistent[0x40 * 4];
	alignas(4) static char plain[0x40];
	memset(persistent, 0, sizeof(persistent));
	memset(plain, 0, sizeof(plain));
	TStoreDriver driver;
	memset(&driver, 0, sizeof(driver));
	driver.Init(plain, sizeof(plain), persistent, 0x40);
	EXPECT(driver.fTotalSize == 0x80);
	UChar linear = 2;
	EXPECT(driver.AddressOf(5, &linear) == persistent + 5 * 4 + 3 && !linear);
	EXPECT(driver.AddressOfAligned(5, &linear) == persistent + 5 * 4 && !linear);
	EXPECT(driver.AddressOf(0x45, &linear) == plain + 5 && linear);
	TStoreDriver planes;
	planes.Init(plain, sizeof(plain), persistent, 0x80000);
	EXPECT(planes.AddressOf(0x20005, nil) == persistent + 5 * 4 + 2);	// plane 1: lane 2

	// read and write either part
	driver.Write((char*) "hello", 2, 5);
	EXPECT(persistent[2 * 4 + 3] == 'h' && persistent[6 * 4 + 3] == 'o' && persistent[2 * 4] == 0);
	char buffer[8] = { 0 };
	driver.Read(buffer, 2, 5);
	EXPECT(memcmp(buffer, "hello", 5) == 0);
	driver.Write((char*) "world", 0x42, 5);
	EXPECT(memcmp(plain + 2, "world", 5) == 0);
	driver.Set(0x50, 3, 0x1AB);
	EXPECT((UChar) plain[0x10] == 0xAB && (UChar) plain[0x12] == 0xAB && plain[0x13] == 0);
	driver.Set(0x10, 2, 0x7F);
	EXPECT(persistent[0x10 * 4 + 3] == 0x7F && persistent[0x11 * 4 + 3] == 0x7F && persistent[0x12 * 4 + 3] == 0);

	// copies: overlapping upwards and downwards, within and across the parts
	driver.Copy(2, 3, 5);
	driver.Read(buffer, 2, 6);
	EXPECT(memcmp(buffer, "hhello", 6) == 0);
	driver.Copy(3, 2, 5);
	driver.Read(buffer, 2, 5);
	EXPECT(memcmp(buffer, "hello", 5) == 0);
	driver.Copy(0x42, 0x44, 5);
	EXPECT(memcmp(plain + 2, "wowor", 5) == 0 && plain[7] == 'l' && plain[8] == 'd');
	driver.Copy(2, 0x60, 5);						// persistent to plain
	EXPECT(memcmp(plain + 0x20, "hello", 5) == 0);
	driver.Copy(0x60, 0x30, 5);						// plain to persistent
	driver.Read(buffer, 0x30, 5);
	EXPECT(memcmp(buffer, "hello", 5) == 0);

	// a persistent copy, in words in plain memory and kept going by Continue
	memcpy(plain + 0x20, "ABCDEFGH", 8);
	driver.PersistentCopy(0x60, 0x64, 8);			// upwards, overlapping: from the end
	EXPECT(driver.fOverlapping && driver.fCopying && driver.fCopyCount == 2 && driver.fCopyIndex == 0);
	EXPECT(memcmp(plain + 0x20, "ABCDABCDEFGH", 12) == 0);
	driver.PersistentCopy(2, 0x20, 5);				// persistent, apart: bytes
	EXPECT(!driver.fOverlapping && driver.fCopyCount == 5);
	driver.Read(buffer, 0x20, 5);
	EXPECT(memcmp(buffer, "hello", 5) == 0);
	driver.Write((char*) "HELLO", 2, 5);
	driver.ContinuePersistentCopy();				// done again from the start
	driver.Read(buffer, 0x20, 5);
	EXPECT(memcmp(buffer, "HELLO", 5) == 0);
	driver.PersistentCopy(3, 2, 4);					// downwards, overlapping
	driver.Read(buffer, 2, 5);
	EXPECT(memcmp(buffer, "ELLOO", 5) == 0 && driver.fCopyIndex == 3);
}


// A flash kept by a backing (hal/host/HostFlash.h: the ESP32-S3 host's
// partition, read in place): its bytes change only through the backing's
// write and erase, as a flash read through a memory mapping does
static unsigned char*	gBacked = nil;
static ULong			gBackedWrites = 0, gBackedLongest = 0;

static void
BackedWrite(ULong offset, const unsigned char* bytes, ULong size)
{
	memcpy(gBacked + offset, bytes, size);
	gBackedWrites++;
	if (size > gBackedLongest)
		gBackedLongest = size;
}

static void
BackedErase(ULong offset, ULong size, ULong lanes)
{
	for (ULong i = offset; i < offset + size; i++)
		if ((lanes >> (8 * (3 - i % 4))) & 0xFF)
			gBacked[i] = 0xFF;
}


// how many times the store's blocks hold the text, whoever's it is
static int
CountOnFlash(TFlashStore* store, const char* text)
{
	ULong length = strlen(text), end = store->fBlockSize * store->fBlockCount;
	char* bytes = (char*) malloc(end);
	for (ULong at = 0; at < end; at += 0x1000)
		store->BasicRead(at, bytes + at, 0x1000);
	int count = 0;
	for (ULong at = 0; at + length <= end; ++at)
		if (memcmp(bytes + at, text, length) == 0)
			++count;
	free(bytes);
	return count;
}


// HostWipeDeletedObjects: what replaced and deleted objects left behind
// blanked, the others as they were
static void
TestWipe(TFlashStore* store, PSSId* kept)
{
	const char* secret = "an old password";
	PSSId a = 0, b = 0, c = 0;
	EXPECT(store->NewObject((char*) secret, (long) strlen(secret), &a) == noErr);
	EXPECT(store->NewObject((char*) secret, (long) strlen(secret), &b) == noErr);
	EXPECT(store->NewObject((char*) secret, (long) strlen(secret), &c) == noErr);
	EXPECT(CountOnFlash(store, secret) == 3);
	EXPECT(store->ReplaceObject(a, (char*) "sealed", 6) == noErr);
	EXPECT(store->DeleteObject(b) == noErr);
	EXPECT(CountOnFlash(store, secret) == 3);			// (as the ROM leaves them)
	// not while a transaction may still bring one back
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->DeleteObject(c) == noErr);
	EXPECT(HostWipeDeletedObjects(store) == -1);
	EXPECT(store->Abort() == noErr);
	EXPECT(HostWipeDeletedObjects(store) >= 2 * 16);
	EXPECT(CountOnFlash(store, secret) == 1 && Holds(store, c, secret));
	EXPECT(Holds(store, a, "sealed") && Holds(store, kept[0], "goodbye") && Holds(store, kept[1], "hi"));
	EXPECT(HostWipeDeletedObjects(store) == 0);			// (nothing left to do)
	EXPECT(store->DeleteObject(c) == noErr && store->DeleteObject(a) == noErr);
	EXPECT(HostWipeDeletedObjects(store) > 0 && CountOnFlash(store, secret) == 0);
}


static void
Scenario(void)
{
	remove(kFlashFile);
	EXPECT(HostFlashOpen(kFlashFile) == noErr);
	HostClearSections();

	PSSId kept[3] = { 0, 0, 0 };
	TFlashStore* store = OpenStore();
	TestObjects(store, kept);
	TestCompaction(store, kept);
	CloseStore(store);
	HostFlashClose();

	// the store as the file left it
	EXPECT(HostFlashOpen(kFlashFile) == noErr);
	store = OpenStore();
	Boolean needsFormat = true;
	EXPECT(store->NeedsFormat(&needsFormat) == noErr && !needsFormat);
	EXPECT(Holds(store, kept[0], "goodbye"));
	EXPECT(Holds(store, kept[1], "hi"));
	long size = 0;
	EXPECT(kept[2] == 0 || (store->GetObjectSize(kept[2], &size) == noErr && size == 0x1000));
	// a transaction left under way when the "power went" is undone at the next start
	EXPECT(store->LockStore() == noErr);
	EXPECT(store->Write(kept[0], 0, (char*) "G", 1) == noErr);
	CloseStore(store);
	HostFlashClose();
	EXPECT(HostFlashOpen(kFlashFile) == noErr);
	store = OpenStore();
	EXPECT(Holds(store, kept[0], "goodbye"));
	TestWipe(store, kept);
	CloseStore(store);
	HostFlashClose();
	EXPECT(HostFlashOpen(kFlashFile) == noErr);
	store = OpenStore();
	EXPECT(store->NeedsFormat(&needsFormat) == noErr && !needsFormat);
	EXPECT(Holds(store, kept[0], "goodbye") && Holds(store, kept[1], "hi"));
	CloseStore(store);
	HostFlashClose();
	TestMuxStore(kept);
	remove(kFlashFile);
}


static void
FlashStoreScenario(void)
{
	TNewInternalFlash::ClassInfo()->Register();
	TFlashStore::ClassInfo()->Register();
	TMuxStore::ClassInfo()->Register();
	TMuxStoreMonitor::ClassInfo()->Register();
	TestLookupCache();
	TestStoreDriver();
	Scenario();
	// the same on a backing's flash
	static HostFlashBacking backing;
	gBacked = (unsigned char*) malloc(kHostFlashBankSize);
	memset(gBacked, 0xFF, kHostFlashBankSize);
	backing.bytes = gBacked;
	backing.size = kHostFlashBankSize;
	backing.existed = false;
	backing.write = BackedWrite;
	backing.erase = BackedErase;
	HostFlashSetBacking(&backing);
	ULong words = gHostFlashWrites;
	Scenario();
	words = gHostFlashWrites - words;
	// (a driver's run of words given to the backing in one write: HostFlashBeginRun)
	printf("test_FlashStore: %lu backing writes for %lu words, the longest %lu bytes\n", (unsigned long) gBackedWrites, (unsigned long) words, (unsigned long) gBackedLongest);
	EXPECT(gBackedWrites > 0 && gBackedWrites < words && gBackedLongest > 4);
	HostFlashSetBacking(nil);
	free(gBacked);
	HostStopTasks();
}


int
main()
{
	gHostKernelServicesTask = FlashStoreScenario;
	OsBoot();
	if (failures == 0)
		printf("test_FlashStore: all passed\n");
	else
		printf("test_FlashStore: %d failures\n", failures);
	return failures != 0;
}
