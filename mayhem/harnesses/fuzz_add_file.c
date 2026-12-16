// The daemon's AddFile D-Bus method on an arbitrary file: the size checks, the
// text-or-image sniffing and decode (gpaste-daemon-methods.c), the text / image
// item it makes and the history it lands in (dedup, size policy), then that
// history written by the saver and read back from disk by a fresh history.
#include "fuzz_daemon.h"

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    fuzz_reset_history_dir ();

    g_autofree gchar *history_dir = g_paste_util_get_history_dir_path ();
    g_autofree gchar *path = g_build_filename (history_dir, "added-file", NULL);
    if (!g_file_set_contents (path, (const gchar *) data, (gssize) size, NULL))
        abort ();

    GPasteHistory *history = fuzz_history_load ("fuzz");
    GPasteClipboardsManager *manager = g_paste_clipboards_manager_new (history, fuzz_settings);
    const GPasteDaemonMethods methods = { .history = history, .settings = fuzz_settings, .clipboards_manager = manager };

    g_autoptr (GError) error = NULL;
    g_autofree gchar *uuid = g_paste_daemon_methods_add_file (&methods, path, &error);
    fuzz_query_history (&methods);

    g_object_unref (manager);
    fuzz_history_close (history);

    /* What the saver wrote, as the next start reads it. */
    if (uuid)
    {
        GPasteHistory *reloaded = fuzz_history_load ("fuzz");
        fuzz_history_close (reloaded);
    }

    fuzz_reset_history_dir ();
    return 0;
}
