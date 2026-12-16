// Shared fixture for the GPaste harnesses: a private XDG tree under $TMPDIR, the
// in-memory GSettings backend over GPaste's compiled schema, no session bus.
// Mirrors what upstream's tests/gpaste-test-env.c sets up for every test.
// Kept across inputs: the GPasteSettings object (read-only here) and the XDG
// directories; the history directory is emptied before and after every input.
#pragma once

#include <gpaste-daemon.h>
#include <gpaste-daemon/gpaste-daemon-util.h>
#include <glib/gstdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef FUZZ_SCHEMA_DIR
#error "FUZZ_SCHEMA_DIR must name the directory holding gschemas.compiled"
#endif

static GPasteSettings *fuzz_settings;
static gchar *fuzz_root;

static void
fuzz_rm_rf_contents (const gchar *dir_path)
{
    GDir *dir = g_dir_open (dir_path, 0, NULL);
    const gchar *name;

    if (!dir)
        return;
    while ((name = g_dir_read_name (dir)))
    {
        g_autofree gchar *path = g_build_filename (dir_path, name, NULL);

        if (g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK))
        {
            fuzz_rm_rf_contents (path);
            g_rmdir (path);
        }
        else
            g_unlink (path);
    }
    g_dir_close (dir);
}

static void
fuzz_env_setup (void)
{
    const gchar *tmp = g_getenv ("TMPDIR");
    gchar *tmpl = g_build_filename (tmp && *tmp ? tmp : "/tmp", "gpaste-fuzz-XXXXXX", NULL);

    fuzz_root = g_mkdtemp (tmpl);
    if (!fuzz_root)
        abort ();

    const gchar *subdirs[] = { "data", "cache", "config", "runtime" };
    const gchar *vars[] = { "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_CONFIG_HOME", "XDG_RUNTIME_DIR" };
    for (guint i = 0; i < G_N_ELEMENTS (subdirs); ++i)
    {
        g_autofree gchar *d = g_build_filename (fuzz_root, subdirs[i], NULL);
        g_mkdir_with_parents (d, 0700);
        g_setenv (vars[i], d, TRUE);
    }
    g_setenv ("GSETTINGS_BACKEND", "memory", TRUE);
    g_setenv ("GSETTINGS_SCHEMA_DIR", FUZZ_SCHEMA_DIR, TRUE);
    g_setenv ("GIO_USE_VFS", "local", TRUE);
    /* No session bus: nothing here may reach a keyring or a desktop service. */
    g_setenv ("DBUS_SESSION_BUS_ADDRESS", "disabled:", TRUE);
    g_unsetenv ("DISPLAY");
    g_unsetenv ("WAYLAND_DISPLAY");

    fuzz_settings = g_paste_settings_new ();
    if (!fuzz_settings)
        abort ();
}

/* Everything an input left in the history directory goes, so the next one starts
 * from the same empty store. */
static void
fuzz_reset_history_dir (void)
{
    g_autofree gchar *dir = g_paste_util_get_history_dir_path ();

    fuzz_rm_rf_contents (dir);
    g_mkdir_with_parents (dir, 0700);
}

static void
fuzz_touch_items (GList *history)
{
    for (GList *l = history; l; l = l->next)
    {
        GPasteItem *item = l->data;
        const gchar *v = g_paste_item_get_value (item);
        const gchar *d = g_paste_item_get_display_string (item);
        const gchar *r = g_paste_item_get_real_value (item);
        volatile gsize sink = (v ? strlen (v) : 0) + (d ? strlen (d) : 0) + (r ? strlen (r) : 0);
        (void) sink;
        (void) g_paste_item_get_kind (item);
        (void) g_paste_item_get_size (item);
        (void) g_paste_item_get_uuid (item);
        (void) g_paste_item_get_special_values (item);
    }
}
