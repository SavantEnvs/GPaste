// Clipboard payloads, as a clipboard backend hands them over once read: the bytes of
// a text, a text/uri-list or a colour, classified and turned into the item the
// history keeps (gpaste-clipboard-content.c, the text/uris/password/color items).
// The first byte picks the payload kind (low 2 bits), may_reselect (0x40) and the
// owner's "sensitive" mark (0x80); the rest is the payload.
#include "fuzz_env.h"

#include <gpaste-daemon/gpaste-clipboard-content.h>
#include <gpaste-daemon/gpaste-color-item.h>
#include <gpaste-daemon/gpaste-uris-item.h>

int LLVMFuzzerInitialize (int *argc, char ***argv);
int LLVMFuzzerTestOneInput (const uint8_t *data, size_t size);

int
LLVMFuzzerInitialize (int *argc G_GNUC_UNUSED, char ***argv G_GNUC_UNUSED)
{
    fuzz_env_setup ();
    return 0;
}

static void
fuzz_item (GPasteItem *item)
{
    if (!item)
        return;
    GList one = { item, NULL, NULL };
    fuzz_touch_items (&one);
    g_object_unref (item);
}

int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;

    guint8 selector = data[0];

    /* The colour/uris-as-text payload goes to the string constructors, which take
     * UTF-8 only: g_paste_uris_item_new_from_str () refuses anything else with a
     * critical (gpaste-uris-item.c:126, g_return_val_if_fail (g_utf8_validate ...)).
     * Every caller in GPaste checks first: the SQLite backend validates the value
     * over its whole length before building the item (gpaste-sqlite-backend.c:1552),
     * and the XML backend only gets GMarkup text, which is UTF-8. Do the same. */
    if ((selector & 0x3) >= 2 && !g_utf8_validate_len ((const gchar *) data + 1, size - 1, NULL))
        return -1;

    gboolean sensitive = (selector & 0x80) != 0;
    GBytes *bytes = g_bytes_new (data + 1, size - 1);
    GPasteBinaryData *special[G_PASTE_SPECIAL_MIME_LAST] = { 0 };

    switch (selector & 0x3)
    {
    case 0: /* text/plain */
    {
        gboolean not_utf8 = FALSE;
        gchar *text = g_paste_clipboard_text_from_bytes (bytes, &not_utf8);
        if (!text)
            break;
        GPasteClipboardContent content = { .kind = CLIPBOARD_CONTENT_NONE };
        gchar *out = NULL;
        GPasteClipboardTextAction action = g_paste_clipboard_content_classify_text (&content, fuzz_settings,
                                                                                    (selector & 0x40) != 0,
                                                                                    text, sensitive, &out);
        if (action == G_PASTE_CLIPBOARD_TEXT_SET || action == G_PASTE_CLIPBOARD_TEXT_RESELECT)
        {
            const gchar *value = out ? out : text;
            g_paste_clipboard_content_set_text (&content, value);
            (void) g_paste_clipboard_content_get_text (&content);
            /* The next selection, the same text again: what the classifier
             * answers for a selection standing still. */
            gchar *again = NULL;
            (void) g_paste_clipboard_content_classify_text (&content, fuzz_settings, FALSE, value, sensitive, &again);
            g_free (again);
            fuzz_item (g_paste_clipboard_content_to_item (fuzz_settings, CLIPBOARD_CONTENT_TEXT, value,
                                                          NULL, NULL, NULL, sensitive, special));
            g_paste_clipboard_content_clear (&content);
        }
        g_free (out);
        g_free (text);
        break;
    }
    case 1: /* text/uri-list */
    {
        GdkFileList *list = g_paste_clipboard_file_list_from_bytes (bytes);
        if (!list)
            break;
        g_auto (GStrv) uris = g_paste_clipboard_file_list_get_uris (list);
        fuzz_item (g_paste_clipboard_content_to_item (fuzz_settings, CLIPBOARD_CONTENT_FILE_LIST, NULL,
                                                      NULL, list, NULL, FALSE, special));
        g_boxed_free (GDK_TYPE_FILE_LIST, list);
        break;
    }
    default: /* a colour, or a uri list, as the text of one */
    {
        gchar *str = g_strndup ((const gchar *) data + 1, size - 1);
        fuzz_item (g_paste_color_item_new_from_str (str));
        fuzz_item (g_paste_uris_item_new_from_str (str));
        GdkRGBA rgba;
        if (gdk_rgba_parse (&rgba, str))
            fuzz_item (g_paste_clipboard_content_to_item (fuzz_settings, CLIPBOARD_CONTENT_COLOR, NULL,
                                                          NULL, NULL, &rgba, FALSE, special));
        g_free (str);
        break;
    }
    }

    for (guint i = 0; i < G_N_ELEMENTS (special); ++i)
        g_clear_object (&special[i]);
    g_bytes_unref (bytes);
    return 0;
}
