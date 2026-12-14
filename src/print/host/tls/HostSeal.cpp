/*
	File:		print/host/tls/HostSeal.cpp

	Contains:	HostSeal.h over BCrypt (Windows) or OpenSSL.

	Host only.
*/

#include "HostSeal.h"
#include <string.h>

enum { kNonceSize = 12, kTagSize = 16 };		// (GCM's usual ones; kHostSealExtra their sum)


#if defined(_WIN32)

#include <windows.h>
#include <bcrypt.h>

int
HostSealRandom(unsigned char* bytes, size_t size)
{
	return BCryptGenRandom(NULL, bytes, (ULONG) size, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}


// from turned into to, the tag written (seal) or checked
static int
Crypt(bool seal, const unsigned char* key, const unsigned char* nonce, const unsigned char* from, size_t size,
	unsigned char* to, unsigned char* tag)
{
	BCRYPT_ALG_HANDLE algorithm = NULL;
	BCRYPT_KEY_HANDLE handle = NULL;
	int ok = 0;
	if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, NULL, 0) != 0)
		return 0;
	if (BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE, (PUCHAR) BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) == 0
		&& BCryptGenerateSymmetricKey(algorithm, &handle, NULL, 0, (PUCHAR) key, kHostSealKeySize, 0) == 0)
	{
		BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
		BCRYPT_INIT_AUTH_MODE_INFO(info);
		info.pbNonce = (PUCHAR) nonce;
		info.cbNonce = kNonceSize;
		info.pbTag = tag;
		info.cbTag = kTagSize;
		ULONG done = 0;
		ok = (seal ? BCryptEncrypt(handle, (PUCHAR) from, (ULONG) size, &info, NULL, 0, to, (ULONG) size, &done, 0)
				   : BCryptDecrypt(handle, (PUCHAR) from, (ULONG) size, &info, NULL, 0, to, (ULONG) size, &done, 0)) == 0
			&& done == size;
	}
	if (handle != NULL)
		BCryptDestroyKey(handle);
	BCryptCloseAlgorithmProvider(algorithm, 0);
	return ok;
}

#elif defined(HOST_TLS_OPENSSL)

#include <openssl/evp.h>
#include <openssl/rand.h>

int
HostSealRandom(unsigned char* bytes, size_t size)
{
	return RAND_bytes(bytes, (int) size) == 1;
}


static int
Crypt(bool seal, const unsigned char* key, const unsigned char* nonce, const unsigned char* from, size_t size,
	unsigned char* to, unsigned char* tag)
{
	EVP_CIPHER_CTX* context = EVP_CIPHER_CTX_new();
	if (context == NULL)
		return 0;
	int done = 0, last = 0;
	unsigned char none[kTagSize];
	// (the 12 byte nonce is GCM's own size; opening, the tag is given before the end)
	int ok = EVP_CipherInit_ex(context, EVP_aes_256_gcm(), NULL, key, nonce, seal ? 1 : 0) == 1
		&& (size == 0 || EVP_CipherUpdate(context, to, &done, from, (int) size) == 1)
		&& (seal || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_TAG, kTagSize, tag) == 1)
		&& EVP_CipherFinal_ex(context, none, &last) == 1
		&& (!seal || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_GET_TAG, kTagSize, tag) == 1);
	EVP_CIPHER_CTX_free(context);
	return ok && (size_t) done == size;
}

#else

int
HostSealRandom(unsigned char*, size_t)
{
	return 0;
}


static int
Crypt(bool, const unsigned char*, const unsigned char*, const unsigned char*, size_t, unsigned char*, unsigned char*)
{
	return 0;
}

#endif


int
HostSeal(const unsigned char key[kHostSealKeySize], const unsigned char* plain, size_t size, unsigned char* out)
{
	return HostSealRandom(out, kNonceSize)
		&& Crypt(true, key, out, plain, size, out + kNonceSize, out + kNonceSize + size);
}


int
HostUnseal(const unsigned char key[kHostSealKeySize], const unsigned char* sealed, size_t size, unsigned char* out)
{
	if (size < kHostSealExtra)
		return 0;
	size_t plain = size - kHostSealExtra;
	unsigned char tag[kTagSize];
	memcpy(tag, sealed + kNonceSize + plain, kTagSize);
	if (Crypt(false, key, sealed, sealed + kNonceSize, plain, out, tag))
		return 1;
	memset(out, 0, plain);			// (never what did not prove itself)
	return 0;
}
