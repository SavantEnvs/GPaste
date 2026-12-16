// GPaste SQLite history database (G_PASTE_STORAGE_SQLITE): gpaste-sqlite-backend.c's
// open/meta/schema checks and row -> item reconstruction, then its write side.
#include "fuzz_storage.h"

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    return fuzz_storage_one (G_PASTE_STORAGE_SQLITE, data, size);
}
