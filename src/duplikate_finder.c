/*
 *  Leafpad - GTK+ based simple text editor
 *  Copyright (C) 2004-2005 Tarot Osuji
 *  
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *  
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *  
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include <gtk/gtk.h>
#include <string.h>
#include "i18n.h"
#include "dialog.h"
#include "view.h"
#include "undo.h"

typedef struct {
    gchar *line;
    gint count;
    gint first_line_number;
} DuplicateEntry;

static void duplicate_entry_free(gpointer data)
{
    DuplicateEntry *entry = (DuplicateEntry *)data;
    g_free(entry->line);
    g_free(entry);
}

static GList *find_duplicates_in_text(GtkTextBuffer *buffer)
{
    GtkTextIter start, end;
    gchar *text;
    gchar **lines;
    gchar **line;
    GHashTable *line_counts;
    GList *duplicates = NULL;
    
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    
    if (!text || strlen(text) == 0) {
        g_free(text);
        return NULL;
    }
    
    lines = g_strsplit(text, "\n", -1);
    line_counts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    
    for (line = lines; *line != NULL; line++) {
        gchar *current_line = *line;
        gpointer value;
        gint count;
        
        if (g_hash_table_lookup_extended(line_counts, current_line, NULL, &value)) {
            count = GPOINTER_TO_INT(value) + 1;
            g_hash_table_replace(line_counts, g_strdup(current_line), GINT_TO_POINTER(count));
        } else {
            g_hash_table_insert(line_counts, g_strdup(current_line), GINT_TO_POINTER(1));
        }
    }
    
    GHashTableIter iter;
    gpointer key, value;
    
    g_hash_table_iter_init(&iter, line_counts);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        gint count = GPOINTER_TO_INT(value);
        if (count > 1) {
            DuplicateEntry *entry = g_new(DuplicateEntry, 1);
            entry->line = g_strdup((gchar *)key);
            entry->count = count;
            entry->first_line_number = 0; /* Would need more complex tracking for exact line numbers */
            duplicates = g_list_append(duplicates, entry);
        }
    }
    
    g_hash_table_destroy(line_counts);
    g_strfreev(lines);
    g_free(text);
    
    return duplicates;
}

static void remove_duplicates_from_buffer(GtkTextBuffer *buffer)
{
    GtkTextIter start, end;
    gchar *text;
    gchar **lines;
    gchar **line;
    GHashTable *seen_lines;
    GString *result;
    gboolean first = TRUE;
    
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    
    if (!text || strlen(text) == 0) {
        g_free(text);
        return;
    }
    
    lines = g_strsplit(text, "\n", -1);
    seen_lines = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    result = g_string_new("");
    
    for (line = lines; *line != NULL; line++) {
        gchar *current_line = *line;
        
        if (!g_hash_table_lookup(seen_lines, current_line)) {
            if (!first) {
                g_string_append_c(result, '\n');
            }
            g_string_append(result, current_line);
            g_hash_table_insert(seen_lines, g_strdup(current_line), GINT_TO_POINTER(1));
            first = FALSE;
        }
    }
    
    g_signal_emit_by_name(G_OBJECT(buffer), "begin-user-action");
    gtk_text_buffer_set_text(buffer, result->str, -1);
    g_signal_emit_by_name(G_OBJECT(buffer), "end-user-action");
    
    g_hash_table_destroy(seen_lines);
    g_strfreev(lines);
    g_free(text);
    g_string_free(result, TRUE);
}

void run_dialog_duplikate_finder(GtkWidget *textview)
{
    GtkWidget *dialog;
    GtkWidget *vbox;
    GtkWidget *scrolled;
    GtkWidget *treeview;
    GtkListStore *store;
    GtkTreeIter iter;
    GtkWidget *label_info;
    GtkWidget *button_remove;
    GtkWidget *hbox;
    
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(textview));
    GList *duplicates = find_duplicates_in_text(buffer);
    GList *current;
    gint total_duplicates = 0;
    gint num_unique_duplicates = 0;
    
    dialog = gtk_dialog_new_with_buttons(_("Duplikate Finder"),
        GTK_WINDOW(gtk_widget_get_toplevel(textview)),
        GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_STOCK_CLOSE, GTK_RESPONSE_CLOSE,
        NULL);
    gtk_dialog_set_has_separator(GTK_DIALOG(dialog), FALSE);
    
    vbox = gtk_vbox_new(FALSE, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 8);
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(dialog)->vbox), vbox, TRUE, TRUE, 0);
    
    if (duplicates == NULL) {
        label_info = gtk_label_new(_("Keine Duplikate gefunden."));
        gtk_box_pack_start(GTK_BOX(vbox), label_info, FALSE, FALSE, 0);
    } else {
        for (current = duplicates; current != NULL; current = current->next) {
            DuplicateEntry *entry = (DuplicateEntry *)current->data;
            total_duplicates += entry->count - 1; /* Subtract 1 because one is "original" */
            num_unique_duplicates++;
        }
        
        gchar *info_text = g_strdup_printf(
            _("Gefunden: %d Duplikat(e) in %d Zeile(n)\nGesamtzahl der zu entfernenden Zeilen: %d"),
            num_unique_duplicates, num_unique_duplicates, total_duplicates);
        label_info = gtk_label_new(info_text);
        g_free(info_text);
        gtk_box_pack_start(GTK_BOX(vbox), label_info, FALSE, FALSE, 0);
        
        store = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_INT, G_TYPE_STRING);
        
        for (current = duplicates; current != NULL; current = current->next) {
            DuplicateEntry *entry = (DuplicateEntry *)current->data;
            gtk_list_store_append(store, &iter);
            gchar *count_text = g_strdup_printf("%d", entry->count);
            gtk_list_store_set(store, &iter,
                0, entry->line,
                1, entry->count,
                2, count_text,
                -1);
            g_free(count_text);
        }
        
        treeview = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
        gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(treeview), TRUE);
        
        GtkCellRenderer *renderer = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *column;
        
        column = gtk_tree_view_column_new_with_attributes(_("Zeile"), renderer, "text", 0, NULL);
        gtk_tree_view_append_column(GTK_TREE_VIEW(treeview), column);
        
        column = gtk_tree_view_column_new_with_attributes(_("Anzahl"), renderer, "text", 2, NULL);
        gtk_tree_view_append_column(GTK_TREE_VIEW(treeview), column);
        
        scrolled = gtk_scrolled_window_new(NULL, NULL);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
            GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
        gtk_container_add(GTK_CONTAINER(scrolled), treeview);
        gtk_widget_set_size_request(scrolled, 500, 300);
        gtk_box_pack_start(GTK_BOX(vbox), scrolled, TRUE, TRUE, 0);
        
        hbox = gtk_hbutton_box_new();
        gtk_button_box_set_layout(GTK_BUTTON_BOX(hbox), GTK_BUTTONBOX_END);
        button_remove = gtk_button_new_with_mnemonic(_("Duplikate _entfernen"));
        gtk_box_pack_start(GTK_BOX(hbox), button_remove, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);
        
        g_signal_connect_swapped(G_OBJECT(button_remove), "clicked",
            G_CALLBACK(remove_duplicates_from_buffer), buffer);
        g_signal_connect_swapped(G_OBJECT(button_remove), "clicked",
            G_CALLBACK(gtk_widget_destroy), dialog);
        
        g_object_unref(store);
    }
    
    gtk_widget_show_all(dialog);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    
    if (duplicates) {
        g_list_foreach(duplicates, (GFunc)duplicate_entry_free, NULL);
        g_list_free(duplicates);
    }
}
