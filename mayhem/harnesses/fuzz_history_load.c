// The configured history (XML file storage, the default) as the daemon finds it at
// startup: loaded by GPasteHistory (gpaste-history.c: size/memory policy, dedup,
// password and image items), then queried through the D-Bus method handlers
// (gpaste-daemon-methods.c: GetHistory, GetElement, GetImage, GetUris, Search) and
// written back by the history's own saver.
#include "fuzz_daemon.h"

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    fuzz_reset_history_dir ();
    {
        g_autofree gchar *path = g_paste_util_get_history_file_path ("fuzz", "xml");
        if (!g_file_set_contents (path, (const gchar *) data, (gssize) size, NULL))
            abort ();
    }

    GPasteHistory *history = fuzz_history_load ("fuzz");
    GPasteClipboardsManager *manager = g_paste_clipboards_manager_new (history, fuzz_settings);
    const GPasteDaemonMethods methods = { .history = history, .settings = fuzz_settings, .clipboards_manager = manager };

    fuzz_query_history (&methods);

    g_object_unref (manager);
    fuzz_history_close (history);
    fuzz_reset_history_dir ();
    return 0;
}
