/*
	File:		stores/flash/host/HostWipe.cpp

	Contains:	HostWipeDeletedObjects (FlashStore.h): what is left on the
				flash of objects deleted or replaced, blanked.

				The ROM's store marks an object deleted (TFlashBlock::
				ZapObject clears a bit of its header) and leaves its bytes
				until its block is compacted, which may be never: a password
				replaced by a sealed one could still be read in the store's
				file.  The header keeps the size, so the bytes can be zapped
				where they lie - flash takes a nought over anything - and the
				store reads, compacts and mounts as before.

	Host only (DEVIATION, host addition).
*/

#include "FlashStore.h"
#include "MuxStore.h"
#include "HostFlash.h"


static Boolean
Blank(TFlashStore* store, ULong at, ULong size)
{
	UChar bytes[0x100];
	while (size > 0)
	{
		ULong some = size < sizeof(bytes) ? size : (ULong) sizeof(bytes);
		if (store->BasicRead(at, bytes, some) != noErr)
			return true;				// (not to be read: let alone)
		for (ULong i = 0; i < some; ++i)
			if (bytes[i] != 0)
				return false;
		at += some;
		size -= some;
	}
	return true;
}


long
HostWipeDeletedObjects(TFlashStore* store)
{
	// (in a transaction an object may yet come back)
	Boolean readOnly = true;
	if (store->fIsSRAM || store->InTransaction() || store->IsReadOnly(&readOnly) != noErr || readOnly)
		return -1;
	long wiped = 0;
	store->VppOn();
	for (ULong n = 0, base = 0; n < store->fBlockCount; ++n, base += store->fBlockSize)
	{
		TFlashBlock* block = store->fBlocks[n];
		if (block == nil || block->fPhysOffset == 0xFFFFFFFF || block->fLogicalOffset != base
			|| block->IsVirgin() || block->IsReserved())
			continue;
		ULong offset = base;
		while (block->NextObject(offset, &offset, true) == noErr)
		{
			SObject object;
			if (block->ReadObjectAt(offset, &object) != noErr)
				break;
			Boolean deleted = (store->fZapWord & 1) == ((object.fWord0 & 0x7FFFFFFF) >> 30);
			Boolean inPlace = (store->fZapWord & 1) == ((object.fWord1 & 0xFF) >> 7);	// (a package's: its pages may still be mapped)
			ULong size = (object.Size() + 3) & ~3;
			ULong at = store->Translate(offset + 8);
			if (!deleted || inPlace || size == 0 || offset + 8 + size > block->EndOffset() || Blank(store, at, size))
				continue;
			if (store->Zap(at, size) == noErr)
				wiped += size;
		}
	}
	store->VppOff();
	return wiped;
}


long
HostWipeInternalStore(TStore* internalStore)
{
	// (the internal store on the flash is a TFlashStore in a TMuxStore,
	// InitPSSManager's; the one kept in memory leaves nothing behind)
	if (!HostFlashIsOpen() || internalStore == nil)
		return -1;
	TMuxStore* mux = (TMuxStore*) internalStore;
	if (mux->Acquire() != noErr)
		return -1;
	long wiped = HostWipeDeletedObjects((TFlashStore*) mux->GetStore());
	mux->Release();
	return wiped;
}
