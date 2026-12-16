// One history document of a given storage kind, read back through the storage
// backend's public API: what the daemon does with the store it finds at startup.
#pragma once

#include "fuzz_env.h"

#ifdef G_PASTE_ENABLE_ENCRYPTION
#include <gpaste-daemon/gpaste-secret-stream-converter.h>
#endif

#ifndef FUZZ_PASSPHRASE
#define FUZZ_PASSPHRASE NULL
#endif

int LLVMFuzzerInitialize (int *argc, char ***argv);
int LLVMFuzzerTestOneInput (const uint8_t *data, size_t size);

int
LLVMFuzzerInitialize (int *argc G_GNUC_UNUSED, char ***argv G_GNUC_UNUSED)
{
    fuzz_env_setup ();
    return 0;
}

static int
fuzz_storage_one (GPasteStorage kind, const uint8_t *data, size_t size)
{
    fuzz_reset_history_dir ();

    g_autoptr (GPasteStorageBackend) backend = (FUZZ_PASSPHRASE)
        ? g_paste_storage_backend_new_with_passphrase (kind, fuzz_settings, FUZZ_PASSPHRASE)
        : g_paste_storage_backend_new (kind, fuzz_settings);
    if (!backend)
        abort ();

    g_autofree gchar *path = g_paste_storage_backend_get_history_file_path (backend, "fuzz");
    if (!g_file_set_contents (path, (const gchar *) data, (gssize) size, NULL))
        abort ();

#ifdef G_PASTE_ENABLE_ENCRYPTION
    if (g_paste_storage_backend_is_encrypted (backend))
    {
        (void) g_paste_secret_stream_file_has_frame (path);
        (void) g_paste_storage_backend_refutes_passphrase (backend, "fuzz");
    }
#endif

    g_auto (GStrv) names = g_paste_storage_backend_list_histories (backend, NULL);
    (void) g_paste_storage_backend_count_history (backend, "fuzz");

    GList *history = NULL;
    gsize history_size = 0;
    if (g_paste_storage_backend_read_history (backend, "fuzz", NULL, &history, &history_size))
    {
        fuzz_touch_items (history);
        /* Round-trip what was read: the write side of the same format
         * (encoding, the size policy for items too large to store). */
        (void) g_paste_storage_backend_write_history (backend, "fuzz-out", history);
        GList *again = NULL;
        gsize again_size = 0;
        if (g_paste_storage_backend_read_history (backend, "fuzz-out", NULL, &again, &again_size))
            g_list_free_full (again, g_object_unref);
    }
    g_list_free_full (history, g_object_unref);

    fuzz_reset_history_dir ();
    return 0;
}
