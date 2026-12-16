// The daemon's history model and its D-Bus method handlers, in process: a
// GPasteHistory loaded the way the daemon loads one at startup
// (g_paste_history_load_async), and the GPasteDaemonMethods the generated
// org.gnome.GPaste3 skeleton dispatches to. No skeleton (the handlers only use it
// to emit signals) and no display: a clipboards manager with no clipboard added,
// as upstream's tests/history/test-history.c builds one.
#pragma once

#include "fuzz_env.h"

#include <gpaste-daemon/gpaste-clipboards-manager.h>
#include <gpaste-daemon/gpaste-daemon-methods.h>

int LLVMFuzzerInitialize (int *argc, char ***argv);
int LLVMFuzzerTestOneInput (const uint8_t *data, size_t size);

int
LLVMFuzzerInitialize (int *argc G_GNUC_UNUSED, char ***argv G_GNUC_UNUSED)
{
    fuzz_env_setup ();
    return 0;
}

/* Dispatch whatever is ready on the default main context, without blocking. */
static void
fuzz_pump_pending (void)
{
    while (g_main_context_iteration (NULL, FALSE))
        ;
}

/* Load @name into a new history and wait (blocking on the main context, as the
 * daemon's loop would) until the load is over. */
static GPasteHistory *
fuzz_history_load (const gchar *name)
{
    GPasteHistory *history = g_paste_history_new (fuzz_settings);

    g_paste_history_load_async (history, name);
    while (g_paste_history_is_loading (history))
        g_main_context_iteration (NULL, TRUE);
    return history;
}

static void
fuzz_on_search (GObject *source G_GNUC_UNUSED, GAsyncResult *result, gpointer user_data)
{
    gboolean *done = user_data;
    GVariant *found = g_paste_daemon_methods_search_finish (result, NULL);

    if (found)
        g_variant_unref (g_variant_ref_sink (found));
    *done = TRUE;
}

/* What a client asks of a loaded history: its listing, every item by uuid, the
 * uris and image of each, and a search. */
static void
fuzz_query_history (const GPasteDaemonMethods *methods)
{
    GVariant *v = g_paste_daemon_methods_get_history (methods);
    if (v)
        g_variant_unref (g_variant_ref_sink (v));
    (void) g_paste_daemon_methods_get_history_size (methods);

    const GPtrArray *items = g_paste_history_get_history (methods->history);
    for (guint i = 0; items && i < items->len; ++i)
    {
        GPasteItem *item = g_ptr_array_index (items, i);
        const gchar *uuid = g_paste_item_get_uuid (item);
        GList one = { item, NULL, NULL };

        fuzz_touch_items (&one);
        if (!uuid)
            continue;
        g_autoptr (GError) e1 = NULL, e2 = NULL, e3 = NULL;
        GVariant *iv = g_paste_daemon_methods_get_item (methods, uuid, &e1);
        if (iv)
            g_variant_unref (g_variant_ref_sink (iv));
        GVariant *im = g_paste_daemon_methods_get_image (methods, uuid, &e2);
        if (im)
            g_variant_unref (g_variant_ref_sink (im));
        g_auto (GStrv) uris = g_paste_daemon_methods_get_uris (methods, uuid, &e3);
    }

    gboolean done = FALSE;
    g_paste_daemon_methods_search_async (methods, "gpaste|[0-9]+", fuzz_on_search, &done);
    while (!done)
        g_main_context_iteration (NULL, TRUE);
}

static void
fuzz_history_close (GPasteHistory *history)
{
    g_paste_history_flush (history);
    fuzz_pump_pending ();
    g_object_unref (history);
    fuzz_pump_pending ();
}
