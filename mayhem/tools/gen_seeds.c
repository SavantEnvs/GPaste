// Seed generator (not a fuzz target): writes one small history holding an item of
// every kind through each storage backend's own write_history, and copies the
// resulting documents to argv[1]/<kind>.<ext>. The committed seeds under
// mayhem/fuzz_*/testsuite/ were produced with it.
#include "fuzz_env.h"

#include <gpaste-daemon/gpaste-color-item.h>
#include <gpaste-daemon/gpaste-image-item.h>
#include <gpaste-daemon/gpaste-uris-item.h>
#include <gpaste-daemon/gpaste-text-item.h>
#include <gpaste-daemon/gpaste-password-item.h>

int
main (int argc, char **argv)
{
    if (argc != 2)
        return 2;
    fuzz_env_setup ();
    fuzz_reset_history_dir ();

    guchar pixels[4 * 2 * 2] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 };
    g_autoptr (GBytes) pix = g_bytes_new (pixels, sizeof pixels);
    g_autoptr (GdkTexture) texture = gdk_memory_texture_new (2, 2, GDK_MEMORY_R8G8B8A8, pix, 8);

    GList *history = NULL;
    history = g_list_append (history, g_paste_text_item_new ("hello, GPaste <&> \"world\"\n"));
    history = g_list_append (history, g_paste_uris_item_new_from_str ("file:///tmp/a.txt\nfile:///tmp/b%20c.png"));
    history = g_list_append (history, g_paste_password_item_new ("bank", "hunter2", 0));
    history = g_list_append (history, g_paste_color_item_new_from_str ("rgba(255,128,0,0.5)"));
    GPasteItem *image = g_paste_image_item_new (texture);
    if (image)
        history = g_list_append (history, image);

    struct { GPasteStorage kind; const gchar *name; const gchar *passphrase; } kinds[] = {
        { G_PASTE_STORAGE_FILE, "file", NULL },
        { G_PASTE_STORAGE_SQLITE, "sqlite", NULL },
        { G_PASTE_STORAGE_ENCRYPTED_FILE, "encrypted", "fuzz" },
    };
    for (guint i = 0; i < G_N_ELEMENTS (kinds); ++i)
    {
        g_autoptr (GPasteStorageBackend) backend = kinds[i].passphrase
            ? g_paste_storage_backend_new_with_passphrase (kinds[i].kind, fuzz_settings, kinds[i].passphrase)
            : g_paste_storage_backend_new (kinds[i].kind, fuzz_settings);
        if (!g_paste_storage_backend_write_history (backend, "seed", history))
            g_error ("write_history failed for %s", kinds[i].name);
        g_autofree gchar *path = g_paste_storage_backend_get_history_file_path (backend, "seed");
        g_autofree gchar *contents = NULL;
        gsize len = 0;
        if (!g_file_get_contents (path, &contents, &len, NULL))
            g_error ("no document at %s", path);
        g_autofree gchar *out = g_strdup_printf ("%s/%s.%s", argv[1], kinds[i].name,
                                                 g_paste_storage_get_extension (kinds[i].kind));
        if (!g_file_set_contents (out, contents, (gssize) len, NULL))
            g_error ("could not write %s", out);
        g_print ("%s: %" G_GSIZE_FORMAT " bytes\n", out, len);
    }

    /* Then one SQLite history per item kind, and an empty one, so the fuzzer starts
     * from a database whose rows hold each kind on its own (fuzz_sqlite_history). */
    const gchar *item_names[] = { "text", "uris", "password", "color", "image" };
    for (guint i = 0; i <= g_list_length (history); ++i)
    {
        GList *one = (i < g_list_length (history)) ? g_list_nth (history, i) : NULL;
        if (one && G_PASTE_IS_PASSWORD_ITEM (one->data))
            continue; /* write_history does not persist passwords: it would be the empty one */
        GList single = { one ? one->data : NULL, NULL, NULL };
        g_autoptr (GPasteStorageBackend) backend = g_paste_storage_backend_new (G_PASTE_STORAGE_SQLITE, fuzz_settings);
        fuzz_reset_history_dir ();
        if (!g_paste_storage_backend_write_history (backend, "seed", one ? &single : NULL))
            g_error ("write_history failed for sqlite #%u", i);
        g_autofree gchar *path = g_paste_storage_backend_get_history_file_path (backend, "seed");
        g_autofree gchar *contents = NULL;
        gsize len = 0;
        if (!g_file_get_contents (path, &contents, &len, NULL))
            g_error ("no document at %s", path);
        g_autofree gchar *out = g_strdup_printf ("%s/sqlite-%s.%s", argv[1],
                                                 one ? item_names[i] : "empty",
                                                 g_paste_storage_get_extension (G_PASTE_STORAGE_SQLITE));
        if (!g_file_set_contents (out, contents, (gssize) len, NULL))
            g_error ("could not write %s", out);
        g_print ("%s: %" G_GSIZE_FORMAT " bytes\n", out, len);
    }

    g_list_free_full (history, g_object_unref);
    fuzz_reset_history_dir ();
    return 0;
}
