// GPaste XML history file (G_PASTE_STORAGE_FILE): gpaste-file-backend.c's GMarkup
// parser and the item constructors it feeds (text, uris, password, color, image).
#include "fuzz_storage.h"

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    return fuzz_storage_one (G_PASTE_STORAGE_FILE, data, size);
}
