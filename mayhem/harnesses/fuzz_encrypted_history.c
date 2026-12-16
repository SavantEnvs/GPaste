// GPaste encrypted history (G_PASTE_STORAGE_ENCRYPTED_FILE) opened with the fixed
// passphrase "fuzz": the GPSTENC1 header parser and secretstream framing in
// gpaste-secret-stream-converter.c, passphrase refutation, and the XML parser
// behind it. Key derivation runs at libsodium's minimum Argon2 cost through
// upstream's own tests/gpaste-test-pwhash.c, linked in beside this file (it
// replaces libsodium's crypto_pwhash, a dependency, not GPaste code): the cost
// parameters come from the input's header and are bounded by the library.
#define FUZZ_PASSPHRASE "fuzz"
#include "fuzz_storage.h"

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    return fuzz_storage_one (G_PASTE_STORAGE_ENCRYPTED_FILE, data, size);
}
