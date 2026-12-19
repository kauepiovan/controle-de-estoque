#include "gui.h"
#include "storage.h"

#include <ctype.h>
#include <gtk/gtk.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Inventory *inv;
    const char *startup_message;
    GCancellable *cancellable;
    GtkWidget *window;
    GtkWidget *list_box;
    GtkWidget *search_entry;
    GtkWidget *summary_label;
    GtkWidget *status_label;
    GtkWidget *btn_edit;
    GtkWidget *btn_delete;
    GtkWidget *btn_purchase;
    GtkWidget *btn_sale;
    uint32_t selected_id;
} GuiApp;

typedef enum {
    FORM_CREATE = 0,
    FORM_EDIT,
    FORM_PURCHASE,
    FORM_SALE
} FormMode;

typedef struct {
    GuiApp *app;
    GtkWidget *dialog;
    GtkWidget *entry_primary;
    GtkWidget *entry_secondary;
    GtkWidget *error_label;
    FormMode mode;
    uint32_t product_id;
} FormDialogCtx;

typedef enum {
    CONFIRM_DELETE = 0,
    CONFIRM_RESET
} ConfirmMode;

typedef struct {
    GuiApp *app;
    ConfirmMode mode;
    uint32_t product_id;
} ConfirmCtx;

typedef enum {
    FILE_SAVE_TXT = 0,
    FILE_LOAD_TXT,
    FILE_SAVE_BIN,
    FILE_LOAD_BIN
} FileOpMode;

typedef struct {
    GuiApp *app;
    FileOpMode mode;
} FileOpCtx;

static int contains_ignore_case(const char *haystack, const char *needle) {
    if (needle == NULL || needle[0] == '\0') {
        return 1;
    }
    if (haystack == NULL) {
        return 0;
    }

    size_t needle_len = strlen(needle);
    for (const char *h = haystack; *h != '\0'; h++) {
        size_t matched = 0;
        while (matched < needle_len && h[matched] != '\0' &&
               tolower((unsigned char)h[matched]) == tolower((unsigned char)needle[matched])) {
            matched++;
        }
        if (matched == needle_len) {
            return 1;
        }
    }
    return 0;
}

static int is_blank_text(const char *text) {
    if (text == NULL) {
        return 1;
    }
    while (*text != '\0') {
        if (!isspace((unsigned char)*text)) {
            return 0;
        }
        text++;
    }
    return 1;
}

static void gui_set_status(GuiApp *app, const char *message, int is_error) {
    if (app == NULL || app->status_label == NULL) {
        return;
    }

    gtk_label_set_text(GTK_LABEL(app->status_label), message);
    gtk_widget_remove_css_class(app->status_label, "status-ok");
    gtk_widget_remove_css_class(app->status_label, "status-err");
    gtk_widget_add_css_class(app->status_label, is_error ? "status-err" : "status-ok");
}

static void gui_set_modal_error(FormDialogCtx *ctx, const char *message) {
    if (ctx == NULL || ctx->error_label == NULL) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(ctx->error_label), message);
    gtk_widget_set_visible(ctx->error_label, TRUE);
    gui_set_status(ctx->app, message, 1);
}

static void gui_update_action_sensitivity(GuiApp *app) {
    if (app == NULL || app->window == NULL) {
        return;
    }

    gboolean has_selection = (app->selected_id != 0 &&
                              inventory_find_by_id_const(app->inv, app->selected_id) != NULL);

    gtk_widget_set_sensitive(app->btn_edit, has_selection);
    gtk_widget_set_sensitive(app->btn_delete, has_selection);
    gtk_widget_set_sensitive(app->btn_purchase, has_selection);
    gtk_widget_set_sensitive(app->btn_sale, has_selection);
}

static GtkWidget *make_cell_label(const char *text, int width_chars, float xalign, int is_mono) {
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_width_chars(GTK_LABEL(label), width_chars);
    gtk_label_set_max_width_chars(GTK_LABEL(label), width_chars);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(label), xalign);
    if (is_mono) {
        gtk_widget_add_css_class(label, "mono");
    }
    return label;
}

static GtkWidget *build_table_header(void) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(row, "table-header");
    gtk_widget_set_margin_start(row, 8);
    gtk_widget_set_margin_end(row, 8);
    gtk_widget_set_margin_top(row, 6);
    gtk_widget_set_margin_bottom(row, 6);

    gtk_box_append(GTK_BOX(row), make_cell_label("ID", 4, 1.0f, 1));

    GtkWidget *name_hdr = make_cell_label("Produto", 20, 0.0f, 0);
    gtk_widget_set_hexpand(name_hdr, TRUE);
    gtk_box_append(GTK_BOX(row), name_hdr);

    gtk_box_append(GTK_BOX(row), make_cell_label("Estoque", 9, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Pr. Medio", 11, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Vl. Estoque", 12, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Margem", 8, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Pr. Venda", 11, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Faturado", 12, 1.0f, 1));
    gtk_box_append(GTK_BOX(row), make_cell_label("Ult. Op", 8, 0.5f, 0));

    return row;
}

static GtkWidget *build_product_row(const Product *p) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_margin_start(box, 8);
    gtk_widget_set_margin_end(box, 8);
    gtk_widget_set_margin_top(box, 6);
    gtk_widget_set_margin_bottom(box, 6);

    char id_buf[16];
    char qty_buf[24];
    char avg_buf[24];
    char val_buf[24];
    char margin_buf[16];
    char sale_buf[24];
    char rev_buf[24];

    snprintf(id_buf, sizeof(id_buf), "%u", p->id);
    snprintf(qty_buf, sizeof(qty_buf), "%.2f", p->stock_qty);
    snprintf(avg_buf, sizeof(avg_buf), "R$ %.2f", p->avg_cost);
    snprintf(val_buf, sizeof(val_buf), "R$ %.2f", p->stock_value);
    snprintf(margin_buf, sizeof(margin_buf), "%.1f%%", p->profit_margin * 100.0);
    snprintf(sale_buf, sizeof(sale_buf), "R$ %.2f", p->sale_price);
    snprintf(rev_buf, sizeof(rev_buf), "R$ %.2f", p->total_revenue);

    gtk_box_append(GTK_BOX(box), make_cell_label(id_buf, 4, 1.0f, 1));

    GtkWidget *name_lbl = make_cell_label(p->name, 20, 0.0f, 0);
    gtk_widget_set_hexpand(name_lbl, TRUE);
    gtk_box_append(GTK_BOX(box), name_lbl);

    gtk_box_append(GTK_BOX(box), make_cell_label(qty_buf, 9, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(avg_buf, 11, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(val_buf, 12, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(margin_buf, 8, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(sale_buf, 11, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(rev_buf, 12, 1.0f, 1));
    gtk_box_append(GTK_BOX(box), make_cell_label(inventory_tx_type_str(p->last_tx_type), 8, 0.5f, 0));

    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    g_object_set_data(G_OBJECT(row), "product-id", GUINT_TO_POINTER(p->id));
    return row;
}

static void gui_refresh_table(GuiApp *app) {
    if (app == NULL || app->window == NULL) {
        return;
    }

    const char *query = gtk_editable_get_text(GTK_EDITABLE(app->search_entry));
    uint32_t previous_id = app->selected_id;
    GtkListBoxRow *row_to_reselect = NULL;

    gtk_list_box_remove_all(GTK_LIST_BOX(app->list_box));

    for (size_t i = 0; i < app->inv->count; i++) {
        const Product *p = &app->inv->items[i];
        char id_str[16];
        snprintf(id_str, sizeof(id_str), "%u", p->id);

        if (!contains_ignore_case(p->name, query) && !contains_ignore_case(id_str, query)) {
            continue;
        }

        GtkWidget *row = build_product_row(p);
        gtk_list_box_append(GTK_LIST_BOX(app->list_box), row);
        if (p->id == previous_id) {
            row_to_reselect = GTK_LIST_BOX_ROW(row);
        }
    }

    if (row_to_reselect != NULL) {
        gtk_list_box_select_row(GTK_LIST_BOX(app->list_box), row_to_reselect);
        app->selected_id = previous_id;
    } else {
        app->selected_id = 0;
    }

    InventoryTotals totals;
    InventoryStatus tot_st = inventory_compute_totals(app->inv, &totals);
    if (tot_st == INV_OK) {
        char summary[192];
        snprintf(
            summary,
            sizeof(summary),
            "Produtos: %zu   |   Qtd. Total: %.2f   |   Valor em Estoque: R$ %.2f   |   Faturamento: R$ %.2f",
            totals.product_count,
            totals.total_stock_qty,
            totals.total_stock_value,
            totals.total_revenue
        );
        gtk_label_set_text(GTK_LABEL(app->summary_label), summary);
    } else {
        gtk_label_set_text(GTK_LABEL(app->summary_label), "Resumo indisponivel (overflow numerico).");
    }

    gui_update_action_sensitivity(app);
}

static void on_main_window_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    GuiApp *app = (GuiApp *)user_data;
    if (app->cancellable != NULL) {
        g_cancellable_cancel(app->cancellable);
        g_object_unref(app->cancellable);
        app->cancellable = NULL;
    }
    app->window = NULL;
    app->list_box = NULL;
    app->search_entry = NULL;
    app->summary_label = NULL;
    app->status_label = NULL;
    app->btn_edit = NULL;
    app->btn_delete = NULL;
    app->btn_purchase = NULL;
    app->btn_sale = NULL;
    app->selected_id = 0;
}

static void on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    GuiApp *app = (GuiApp *)user_data;
    if (row != NULL) {
        app->selected_id = (uint32_t)GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(row), "product-id"));
    } else {
        app->selected_id = 0;
    }
    gui_update_action_sensitivity(app);
}

static void on_search_changed(GtkSearchEntry *entry, gpointer user_data) {
    (void)entry;
    gui_refresh_table((GuiApp *)user_data);
}

static void on_form_cancel(GtkButton *button, gpointer user_data) {
    (void)button;
    FormDialogCtx *ctx = (FormDialogCtx *)user_data;
    gtk_window_destroy(GTK_WINDOW(ctx->dialog));
}

static gboolean on_dialog_key_pressed(
    GtkEventControllerKey *controller,
    guint keyval,
    guint keycode,
    GdkModifierType state,
    gpointer user_data
) {
    (void)controller;
    (void)keycode;
    (void)state;
    if (keyval == GDK_KEY_Escape) {
        FormDialogCtx *ctx = (FormDialogCtx *)user_data;
        gtk_window_destroy(GTK_WINDOW(ctx->dialog));
        return TRUE;
    }
    return FALSE;
}

static void on_entry_next(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    FormDialogCtx *ctx = (FormDialogCtx *)user_data;
    gtk_widget_grab_focus(ctx->entry_secondary);
}

static void on_form_submit(GtkButton *button, gpointer user_data);

static void on_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    on_form_submit(NULL, user_data);
}

static void on_form_submit(GtkButton *button, gpointer user_data) {
    (void)button;
    FormDialogCtx *ctx = (FormDialogCtx *)user_data;
    GuiApp *app = ctx->app;

    const char *text1 = gtk_editable_get_text(GTK_EDITABLE(ctx->entry_primary));
    const char *text2 = gtk_editable_get_text(GTK_EDITABLE(ctx->entry_secondary));
    char msg[256];

    if (ctx->mode == FORM_CREATE || ctx->mode == FORM_EDIT) {
        double margin_pct = DEFAULT_PROFIT_MARGIN * 100.0;
        if (ctx->mode == FORM_EDIT) {
            const Product *current = inventory_find_by_id_const(app->inv, ctx->product_id);
            if (current != NULL) {
                margin_pct = current->profit_margin * 100.0;
            }
        }
        if (!is_blank_text(text2) && !inventory_parse_decimal(text2, &margin_pct)) {
            gui_set_modal_error(ctx, "[Erro] Margem invalida. Informe um numero valido (ex.: 20 ou 25,5).");
            return;
        }

        InventoryStatus st = INV_OK;
        if (ctx->mode == FORM_CREATE) {
            uint32_t created_id = 0;
            st = inventory_create_product(app->inv, text1, margin_pct / 100.0, &created_id);
            if (st == INV_OK) {
                app->selected_id = created_id;
                snprintf(msg, sizeof(msg), "[OK] Produto cadastrado com ID %u.", created_id);
            }
        } else {
            st = inventory_update_product(app->inv, ctx->product_id, text1, margin_pct / 100.0);
            if (st == INV_OK) {
                snprintf(msg, sizeof(msg), "[OK] Produto #%u atualizado com sucesso.", ctx->product_id);
            }
        }

        if (st != INV_OK) {
            snprintf(msg, sizeof(msg), "[Erro] %s.", inventory_status_str(st));
            gui_set_modal_error(ctx, msg);
            return;
        }

        gui_refresh_table(app);
        gui_set_status(app, msg, 0);
        gtk_window_destroy(GTK_WINDOW(ctx->dialog));
        return;
    }

    double qty = 0.0;
    double price = 0.0;
    if (!inventory_parse_decimal(text1, &qty) || !inventory_parse_decimal(text2, &price)) {
        gui_set_modal_error(ctx, "[Erro] Quantidade ou preco invalido. Use numeros (ex.: 10 ou 15,50).");
        return;
    }

    InventoryStatus st = (ctx->mode == FORM_PURCHASE)
        ? inventory_register_purchase(app->inv, ctx->product_id, qty, price)
        : inventory_register_sale(app->inv, ctx->product_id, qty, price);

    if (st != INV_OK) {
        snprintf(msg, sizeof(msg), "[Erro] %s.", inventory_status_str(st));
        gui_set_modal_error(ctx, msg);
        return;
    }

    const Product *updated = inventory_find_by_id_const(app->inv, ctx->product_id);
    if (ctx->mode == FORM_PURCHASE && updated != NULL) {
        snprintf(
            msg,
            sizeof(msg),
            "[OK] Compra registrada para '%s' | Novo estoque: %.2f | Preco medio: R$ %.2f.",
            updated->name,
            updated->stock_qty,
            updated->avg_cost
        );
    } else if (updated != NULL) {
        snprintf(
            msg,
            sizeof(msg),
            "[OK] Venda registrada para '%s' | Novo estoque: %.2f | Faturamento: R$ %.2f.",
            updated->name,
            updated->stock_qty,
            updated->total_revenue
        );
    } else {
        snprintf(msg, sizeof(msg), "[OK] Operacao concluida.");
    }

    gui_refresh_table(app);
    gui_set_status(app, msg, 0);
    gtk_window_destroy(GTK_WINDOW(ctx->dialog));
}

static void open_form_dialog(
    GuiApp *app,
    FormMode mode,
    const char *title,
    const char *subtitle,
    const char *label1,
    const char *default1,
    const char *label2,
    const char *default2,
    const char *submit_label,
    uint32_t product_id
) {
    GtkWidget *dlg = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dlg), title);
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(app->window));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(dlg), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 400, -1);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 16);
    gtk_widget_set_margin_end(root, 16);

    if (subtitle != NULL && subtitle[0] != '\0') {
        GtkWidget *sub_lbl = gtk_label_new(subtitle);
        gtk_label_set_xalign(GTK_LABEL(sub_lbl), 0.0f);
        gtk_label_set_wrap(GTK_LABEL(sub_lbl), TRUE);
        gtk_widget_add_css_class(sub_lbl, "dim-label");
        gtk_box_append(GTK_BOX(root), sub_lbl);
    }

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    GtkWidget *lbl1 = gtk_label_new(label1);
    gtk_label_set_xalign(GTK_LABEL(lbl1), 0.0f);
    GtkWidget *entry1 = gtk_entry_new();
    gtk_widget_set_hexpand(entry1, TRUE);
    if (default1 != NULL) {
        gtk_editable_set_text(GTK_EDITABLE(entry1), default1);
    }

    GtkWidget *lbl2 = gtk_label_new(label2);
    gtk_label_set_xalign(GTK_LABEL(lbl2), 0.0f);
    GtkWidget *entry2 = gtk_entry_new();
    gtk_widget_set_hexpand(entry2, TRUE);
    if (default2 != NULL) {
        gtk_editable_set_text(GTK_EDITABLE(entry2), default2);
    }

    gtk_grid_attach(GTK_GRID(grid), lbl1, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), entry1, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lbl2, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), entry2, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(root), grid);

    GtkWidget *err_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(err_lbl), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(err_lbl), TRUE);
    gtk_widget_add_css_class(err_lbl, "status-err");
    gtk_widget_set_visible(err_lbl, FALSE);
    gtk_box_append(GTK_BOX(root), err_lbl);

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);

    GtkWidget *btn_cancel = gtk_button_new_with_label("Cancelar");
    GtkWidget *btn_ok = gtk_button_new_with_label(submit_label);
    gtk_widget_add_css_class(btn_ok, "suggested-action");

    gtk_box_append(GTK_BOX(btn_box), btn_cancel);
    gtk_box_append(GTK_BOX(btn_box), btn_ok);
    gtk_box_append(GTK_BOX(root), btn_box);

    gtk_window_set_child(GTK_WINDOW(dlg), root);

    FormDialogCtx *ctx = g_new0(FormDialogCtx, 1);
    ctx->app = app;
    ctx->dialog = dlg;
    ctx->entry_primary = entry1;
    ctx->entry_secondary = entry2;
    ctx->error_label = err_lbl;
    ctx->mode = mode;
    ctx->product_id = product_id;

    g_object_set_data_full(G_OBJECT(dlg), "form-ctx", ctx, g_free);
    g_signal_connect(btn_cancel, "clicked", G_CALLBACK(on_form_cancel), ctx);
    g_signal_connect(btn_ok, "clicked", G_CALLBACK(on_form_submit), ctx);
    g_signal_connect(entry1, "activate", G_CALLBACK(on_entry_next), ctx);
    g_signal_connect(entry2, "activate", G_CALLBACK(on_entry_activate), ctx);

    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_dialog_key_pressed), ctx);
    gtk_widget_add_controller(dlg, key_ctrl);

    gtk_window_present(GTK_WINDOW(dlg));
}

static void on_new_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    open_form_dialog(
        (GuiApp *)user_data,
        FORM_CREATE,
        "Novo Produto",
        "Cadastre um novo item no catalogo de estoque.",
        "Nome:",
        "",
        "Margem (%):",
        "20",
        "Cadastrar",
        0
    );
}

static void on_edit_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    GuiApp *app = (GuiApp *)user_data;
    const Product *p = inventory_find_by_id_const(app->inv, app->selected_id);
    if (p == NULL) {
        gui_set_status(app, "[Erro] Selecione um produto para editar.", 1);
        return;
    }

    char margin_buf[32];
    snprintf(margin_buf, sizeof(margin_buf), "%.1f", p->profit_margin * 100.0);

    open_form_dialog(
        app,
        FORM_EDIT,
        "Editar Produto",
        "O preco de venda sera recalculado automaticamente.",
        "Nome:",
        p->name,
        "Margem (%):",
        margin_buf,
        "Salvar",
        p->id
    );
}

static void on_purchase_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    GuiApp *app = (GuiApp *)user_data;
    const Product *p = inventory_find_by_id_const(app->inv, app->selected_id);
    if (p == NULL) {
        gui_set_status(app, "[Erro] Selecione um produto para registrar compra.", 1);
        return;
    }

    char subtitle[160];
    snprintf(subtitle, sizeof(subtitle), "Produto: %s | Estoque atual: %.2f | Preco medio: R$ %.2f",
             p->name, p->stock_qty, p->avg_cost);

    open_form_dialog(
        app,
        FORM_PURCHASE,
        "Registrar Compra",
        subtitle,
        "Quantidade:",
        "",
        "Custo unitario (R$):",
        "",
        "Confirmar Compra",
        p->id
    );
}

static void on_sale_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    GuiApp *app = (GuiApp *)user_data;
    const Product *p = inventory_find_by_id_const(app->inv, app->selected_id);
    if (p == NULL) {
        gui_set_status(app, "[Erro] Selecione um produto para registrar venda.", 1);
        return;
    }

    char subtitle[160];
    char price_buf[32];
    snprintf(subtitle, sizeof(subtitle), "Produto: %s | Disponivel: %.2f | Sugerido: R$ %.2f",
             p->name, p->stock_qty, p->sale_price);
    snprintf(price_buf, sizeof(price_buf), "%.2f", p->sale_price);

    open_form_dialog(
        app,
        FORM_SALE,
        "Registrar Venda",
        subtitle,
        "Quantidade:",
        "",
        "Preco venda (R$):",
        price_buf,
        "Confirmar Venda",
        p->id
    );
}

static void on_confirm_done(GObject *source, GAsyncResult *res, gpointer user_data) {
    ConfirmCtx *cctx = (ConfirmCtx *)user_data;
    GuiApp *app = cctx->app;
    GError *err = NULL;

    int choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), res, &err);
    if (app->window != NULL && err == NULL && choice == 1) {
        InventoryStatus st = INV_OK;
        char msg[192];

        if (cctx->mode == CONFIRM_DELETE) {
            st = inventory_delete_product(app->inv, cctx->product_id);
            if (st == INV_OK) {
                app->selected_id = 0;
                snprintf(msg, sizeof(msg), "[OK] Produto #%u removido com sucesso.", cctx->product_id);
            } else {
                snprintf(msg, sizeof(msg), "[Erro] %s.", inventory_status_str(st));
            }
        } else {
            st = inventory_reset_movements(app->inv);
            snprintf(
                msg,
                sizeof(msg),
                "[%s] %s.",
                st == INV_OK ? "OK" : "Erro",
                st == INV_OK ? "Movimentacoes de estoque zeradas" : inventory_status_str(st)
            );
        }

        gui_refresh_table(app);
        gui_set_status(app, msg, st != INV_OK);
    }

    if (err != NULL) {
        g_error_free(err);
    }
    g_free(cctx);
}

static void open_confirm_dialog(
    GuiApp *app,
    ConfirmMode mode,
    uint32_t product_id,
    const char *message,
    const char *detail,
    const char *confirm_label
) {
    GtkAlertDialog *alert = gtk_alert_dialog_new("%s", message);
    gtk_alert_dialog_set_detail(alert, detail);

    const char *const buttons[] = { "Cancelar", confirm_label, NULL };
    gtk_alert_dialog_set_buttons(alert, buttons);
    gtk_alert_dialog_set_cancel_button(alert, 0);
    gtk_alert_dialog_set_default_button(alert, 1);

    ConfirmCtx *cctx = g_new0(ConfirmCtx, 1);
    cctx->app = app;
    cctx->mode = mode;
    cctx->product_id = product_id;

    gtk_alert_dialog_choose(alert, GTK_WINDOW(app->window), app->cancellable, on_confirm_done, cctx);
    g_object_unref(alert);
}

static void on_delete_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    GuiApp *app = (GuiApp *)user_data;
    const Product *p = inventory_find_by_id_const(app->inv, app->selected_id);
    if (p == NULL) {
        gui_set_status(app, "[Erro] Selecione um produto para remover.", 1);
        return;
    }

    char detail[160];
    snprintf(detail, sizeof(detail), "Deseja remover permanentemente '#%u - %s'?", p->id, p->name);
    open_confirm_dialog(app, CONFIRM_DELETE, p->id, "Remover Produto", detail, "Remover");
}

static void on_reset_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    open_confirm_dialog(
        (GuiApp *)user_data,
        CONFIRM_RESET,
        0,
        "Zerar Movimentacoes",
        "Todos os saldos, custos medios e faturamentos serao zerados. O catalogo sera mantido.",
        "Zerar Tudo"
    );
}

static void execute_file_op(GuiApp *app, FileOpMode mode, const char *path) {
    if (app == NULL || app->window == NULL) {
        return;
    }

    InventoryStatus st = INV_OK;
    const char *verb = "";

    switch (mode) {
        case FILE_SAVE_TXT:
            st = storage_save_text(app->inv, path);
            verb = "salvo em texto";
            break;
        case FILE_LOAD_TXT:
            st = storage_load_text(app->inv, path);
            verb = "carregado de texto";
            break;
        case FILE_SAVE_BIN:
            st = storage_save_binary(app->inv, path);
            verb = "salvo em binario";
            break;
        case FILE_LOAD_BIN:
            st = storage_load_binary(app->inv, path);
            verb = "carregado de binario";
            break;
    }

    char msg[256];
    if (st == INV_OK) {
        snprintf(msg, sizeof(msg), "[OK] Inventario %s (%s).", verb, path);
        if (mode == FILE_LOAD_TXT || mode == FILE_LOAD_BIN) {
            app->selected_id = 0;
            gui_refresh_table(app);
        }
        gui_set_status(app, msg, 0);
    } else {
        snprintf(msg, sizeof(msg), "[Erro] %s (%s).", inventory_status_str(st), path);
        gui_set_status(app, msg, 1);
    }
}

static void on_file_dialog_done(GObject *source, GAsyncResult *res, gpointer user_data) {
    FileOpCtx *fctx = (FileOpCtx *)user_data;
    GError *err = NULL;
    GFile *file = NULL;

    if (fctx->mode == FILE_SAVE_TXT || fctx->mode == FILE_SAVE_BIN) {
        file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), res, &err);
    } else {
        file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), res, &err);
    }

    if (file != NULL) {
        if (fctx->app->window != NULL) {
            char *path = g_file_get_path(file);
            if (path != NULL) {
                execute_file_op(fctx->app, fctx->mode, path);
                g_free(path);
            }
        }
        g_object_unref(file);
    }

    if (err != NULL) {
        g_error_free(err);
    }
    g_free(fctx);
}

static void open_file_dialog(GuiApp *app, FileOpMode mode) {
    GtkFileDialog *dialog = gtk_file_dialog_new();
    GtkFileFilter *filter = gtk_file_filter_new();

    if (mode == FILE_SAVE_TXT || mode == FILE_LOAD_TXT) {
        gtk_file_dialog_set_title(
            dialog,
            mode == FILE_SAVE_TXT ? "Salvar Inventario (.txt)" : "Abrir Inventario (.txt)"
        );
        gtk_file_dialog_set_initial_name(dialog, DEFAULT_TXT_PATH);
        gtk_file_filter_set_name(filter, "Arquivos de texto (*.txt)");
        gtk_file_filter_add_suffix(filter, "txt");
    } else {
        gtk_file_dialog_set_title(
            dialog,
            mode == FILE_SAVE_BIN ? "Salvar Inventario (.bin)" : "Abrir Inventario (.bin)"
        );
        gtk_file_dialog_set_initial_name(dialog, DEFAULT_BIN_PATH);
        gtk_file_filter_set_name(filter, "Arquivos binarios (*.bin)");
        gtk_file_filter_add_suffix(filter, "bin");
    }

    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    gtk_file_dialog_set_default_filter(dialog, filter);
    g_object_unref(filter);
    g_object_unref(filters);

    FileOpCtx *fctx = g_new0(FileOpCtx, 1);
    fctx->app = app;
    fctx->mode = mode;

    if (mode == FILE_SAVE_TXT || mode == FILE_SAVE_BIN) {
        gtk_file_dialog_save(dialog, GTK_WINDOW(app->window), app->cancellable, on_file_dialog_done, fctx);
    } else {
        gtk_file_dialog_open(dialog, GTK_WINDOW(app->window), app->cancellable, on_file_dialog_done, fctx);
    }

    g_object_unref(dialog);
}

static void on_action_quick_save_bin(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    execute_file_op((GuiApp *)user_data, FILE_SAVE_BIN, DEFAULT_BIN_PATH);
}

static void on_action_quick_save_txt(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    execute_file_op((GuiApp *)user_data, FILE_SAVE_TXT, DEFAULT_TXT_PATH);
}

static void on_action_save_bin_as(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    open_file_dialog((GuiApp *)user_data, FILE_SAVE_BIN);
}

static void on_action_load_bin(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    open_file_dialog((GuiApp *)user_data, FILE_LOAD_BIN);
}

static void on_action_save_txt_as(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    open_file_dialog((GuiApp *)user_data, FILE_SAVE_TXT);
}

static void on_action_load_txt(GSimpleAction *action, GVariant *param, gpointer user_data) {
    (void)action;
    (void)param;
    open_file_dialog((GuiApp *)user_data, FILE_LOAD_TXT);
}

static void register_file_actions(GtkApplication *gtk_app, GuiApp *app) {
    static const GActionEntry entries[] = {
        { "quick-save-bin", on_action_quick_save_bin, NULL, NULL, NULL, { 0, 0, 0 } },
        { "quick-save-txt", on_action_quick_save_txt, NULL, NULL, NULL, { 0, 0, 0 } },
        { "save-bin-as", on_action_save_bin_as, NULL, NULL, NULL, { 0, 0, 0 } },
        { "load-bin", on_action_load_bin, NULL, NULL, NULL, { 0, 0, 0 } },
        { "save-txt-as", on_action_save_txt_as, NULL, NULL, NULL, { 0, 0, 0 } },
        { "load-txt", on_action_load_txt, NULL, NULL, NULL, { 0, 0, 0 } }
    };
    g_action_map_add_action_entries(
        G_ACTION_MAP(gtk_app),
        entries,
        (gint)G_N_ELEMENTS(entries),
        app
    );
}

static GtkWidget *build_file_menu_button(void) {
    GMenu *menu = g_menu_new();

    GMenu *quick_sec = g_menu_new();
    g_menu_append(quick_sec, "Salvar rapido (produtos.bin)", "app.quick-save-bin");
    g_menu_append(quick_sec, "Salvar rapido (produtos.txt)", "app.quick-save-txt");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(quick_sec));

    GMenu *bin_sec = g_menu_new();
    g_menu_append(bin_sec, "Salvar binario como...", "app.save-bin-as");
    g_menu_append(bin_sec, "Abrir arquivo binario (.bin)...", "app.load-bin");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(bin_sec));

    GMenu *txt_sec = g_menu_new();
    g_menu_append(txt_sec, "Salvar texto como...", "app.save-txt-as");
    g_menu_append(txt_sec, "Abrir arquivo texto (.txt)...", "app.load-txt");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(txt_sec));

    GtkWidget *btn = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(btn), "Arquivo");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(btn), G_MENU_MODEL(menu));

    g_object_unref(quick_sec);
    g_object_unref(bin_sec);
    g_object_unref(txt_sec);
    g_object_unref(menu);
    return btn;
}

static void load_app_css(void) {
    static const char *const css =
        ".mono { font-family: monospace; }\n"
        ".table-header { font-weight: bold; opacity: 0.85; border-bottom: 1px solid alpha(currentColor, 0.2); }\n"
        ".summary-bar { font-weight: bold; padding: 6px 8px; }\n"
        ".status-ok { color: #1b7f3b; padding: 2px 8px; }\n"
        ".status-err { color: #c01c28; font-weight: bold; padding: 2px 8px; }\n";

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css);
    GdkDisplay *display = gdk_display_get_default();
    if (display != NULL) {
        gtk_style_context_add_provider_for_display(
            display,
            GTK_STYLE_PROVIDER(provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }
    g_object_unref(provider);
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data) {
    GuiApp *app = (GuiApp *)user_data;

    /* Single-instance re-activation guard */
    if (app->window != NULL) {
        gtk_window_present(GTK_WINDOW(app->window));
        return;
    }

    /* Keep numeric formatting consistent across pt_BR / en_US locales */
    setlocale(LC_NUMERIC, "C");

    app->cancellable = g_cancellable_new();
    load_app_css();
    register_file_actions(gtk_app, app);

    app->window = gtk_application_window_new(gtk_app);
    gtk_window_set_title(GTK_WINDOW(app->window), "CRUD e Controle de Estoque (ISO C11 / GTK 4)");
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1060, 600);
    g_signal_connect(app->window, "destroy", G_CALLBACK(on_main_window_destroy), app);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(root, 12);
    gtk_widget_set_margin_bottom(root, 12);
    gtk_widget_set_margin_start(root, 12);
    gtk_widget_set_margin_end(root, 12);

    /* Action toolbar */
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    GtkWidget *btn_new = gtk_button_new_with_label("+ Novo");
    gtk_widget_add_css_class(btn_new, "suggested-action");
    app->btn_edit = gtk_button_new_with_label("Editar");
    app->btn_delete = gtk_button_new_with_label("Remover");
    gtk_widget_add_css_class(app->btn_delete, "destructive-action");

    app->btn_purchase = gtk_button_new_with_label("Compra");
    app->btn_sale = gtk_button_new_with_label("Venda");
    GtkWidget *btn_reset = gtk_button_new_with_label("Zerar Mov.");

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);

    GtkWidget *file_menu_btn = build_file_menu_button();

    gtk_box_append(GTK_BOX(toolbar), btn_new);
    gtk_box_append(GTK_BOX(toolbar), app->btn_edit);
    gtk_box_append(GTK_BOX(toolbar), app->btn_delete);
    gtk_box_append(GTK_BOX(toolbar), gtk_separator_new(GTK_ORIENTATION_VERTICAL));
    gtk_box_append(GTK_BOX(toolbar), app->btn_purchase);
    gtk_box_append(GTK_BOX(toolbar), app->btn_sale);
    gtk_box_append(GTK_BOX(toolbar), btn_reset);
    gtk_box_append(GTK_BOX(toolbar), spacer);
    gtk_box_append(GTK_BOX(toolbar), file_menu_btn);
    gtk_box_append(GTK_BOX(root), toolbar);

    /* Real-time search bar */
    app->search_entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(
        GTK_SEARCH_ENTRY(app->search_entry),
        "Buscar por ID ou nome do produto..."
    );
    gtk_widget_set_hexpand(app->search_entry, TRUE);
    gtk_box_append(GTK_BOX(root), app->search_entry);

    /* Table frame (Header + Scrollable ListBox) */
    GtkWidget *table_frame = gtk_frame_new(NULL);
    gtk_widget_set_vexpand(table_frame, TRUE);

    GtkWidget *table_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(table_box), build_table_header());

    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scrolled, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    app->list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->list_box), GTK_SELECTION_SINGLE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), app->list_box);
    gtk_box_append(GTK_BOX(table_box), scrolled);

    gtk_frame_set_child(GTK_FRAME(table_frame), table_box);
    gtk_box_append(GTK_BOX(root), table_frame);

    /* Financial summary & status bar */
    app->summary_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->summary_label), 0.0f);
    gtk_widget_add_css_class(app->summary_label, "summary-bar");
    gtk_widget_add_css_class(app->summary_label, "mono");
    gtk_box_append(GTK_BOX(root), app->summary_label);

    app->status_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->status_label), 0.0f);
    gtk_box_append(GTK_BOX(root), app->status_label);

    gtk_window_set_child(GTK_WINDOW(app->window), root);

    /* Signal wiring */
    g_signal_connect(btn_new, "clicked", G_CALLBACK(on_new_clicked), app);
    g_signal_connect(app->btn_edit, "clicked", G_CALLBACK(on_edit_clicked), app);
    g_signal_connect(app->btn_delete, "clicked", G_CALLBACK(on_delete_clicked), app);
    g_signal_connect(app->btn_purchase, "clicked", G_CALLBACK(on_purchase_clicked), app);
    g_signal_connect(app->btn_sale, "clicked", G_CALLBACK(on_sale_clicked), app);
    g_signal_connect(btn_reset, "clicked", G_CALLBACK(on_reset_clicked), app);
    g_signal_connect(app->list_box, "row-selected", G_CALLBACK(on_row_selected), app);
    g_signal_connect(app->search_entry, "search-changed", G_CALLBACK(on_search_changed), app);

    gui_refresh_table(app);
    int startup_is_warn = (app->startup_message != NULL &&
                           strncmp(app->startup_message, "[Aviso]", 7) == 0);
    gui_set_status(
        app,
        app->startup_message != NULL ? app->startup_message : "[OK] Sistema pronto.",
        startup_is_warn
    );

    gtk_window_present(GTK_WINDOW(app->window));
}

int gui_run(Inventory *inv, const char *startup_message, int argc, char **argv) {
    if (inv == NULL) {
        return EXIT_FAILURE;
    }

    GuiApp app;
    memset(&app, 0, sizeof(app));
    app.inv = inv;
    app.startup_message = startup_message;

    GtkApplication *gtk_app = gtk_application_new(
        "br.com.kauepiovan.crudestoque",
        G_APPLICATION_DEFAULT_FLAGS
    );
    g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);

    int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    if (app.cancellable != NULL) {
        g_cancellable_cancel(app.cancellable);
        g_object_unref(app.cancellable);
        app.cancellable = NULL;
    }
    g_object_unref(gtk_app);
    return status;
}
