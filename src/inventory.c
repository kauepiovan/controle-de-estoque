#include "inventory.h"

#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int equals_ignore_case(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static size_t trim_copy(char *dst, size_t dst_size, const char *src) {
    const char *start = src;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }

    size_t len = strlen(start);
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        len--;
    }

    size_t copy_len = (len >= dst_size) ? (dst_size - 1) : len;
    if (copy_len > 0) {
        memcpy(dst, start, copy_len);
    }
    dst[copy_len] = '\0';
    return len;
}

static int compute_derived_safe(
    double stock_qty,
    double avg_cost,
    double profit_margin,
    double *out_stock_value,
    double *out_sale_price
) {
    double stock_val = stock_qty * avg_cost;
    double sale_pr = avg_cost * (1.0 + profit_margin);
    if (!isfinite(stock_val) || !isfinite(sale_pr) || stock_val < 0.0 || sale_pr < 0.0) {
        return 0;
    }
    *out_stock_value = stock_val;
    *out_sale_price = sale_pr;
    return 1;
}

static InventoryStatus ensure_capacity(Inventory *inv, size_t min_capacity) {
    if (inv->capacity >= min_capacity) {
        return INV_OK;
    }

    size_t new_cap = (inv->capacity == 0) ? INVENTORY_INITIAL_CAPACITY : inv->capacity;
    while (new_cap < min_capacity) {
        if (new_cap > SIZE_MAX / 2) {
            return INV_ERR_ALLOC;
        }
        new_cap *= 2;
    }

    if (new_cap > SIZE_MAX / sizeof(Product)) {
        return INV_ERR_ALLOC;
    }

    Product *resized = realloc(inv->items, new_cap * sizeof(Product));
    if (resized == NULL) {
        return INV_ERR_ALLOC;
    }

    memset(resized + inv->capacity, 0, (new_cap - inv->capacity) * sizeof(Product));
    inv->items = resized;
    inv->capacity = new_cap;
    return INV_OK;
}

const char *inventory_status_str(InventoryStatus status) {
    switch (status) {
        case INV_OK:
            return "Operacao concluida com sucesso";
        case INV_ERR_NULL_ARG:
            return "Argumento nulo invalido";
        case INV_ERR_ALLOC:
            return "Falha de alocacao de memoria";
        case INV_ERR_INVALID_NAME:
            return "Nome de produto invalido (vazio, longo demais ou contem ';')";
        case INV_ERR_INVALID_VALUE:
            return "Valor numerico invalido ou fora do intervalo suportado";
        case INV_ERR_DUPLICATE:
            return "Ja existe um produto cadastrado com este nome";
        case INV_ERR_NOT_FOUND:
            return "Produto nao encontrado";
        case INV_ERR_INSUFFICIENT_STOCK:
            return "Estoque insuficiente para a venda solicitada";
        case INV_ERR_FILE_NOT_FOUND:
            return "Arquivo nao encontrado";
        case INV_ERR_IO:
            return "Erro de leitura ou escrita em arquivo";
        case INV_ERR_INVALID_FORMAT:
            return "Formato de arquivo invalido ou corrompido";
        case INV_ERR_CHECKSUM:
            return "Falha na verificacao de integridade (checksum) do arquivo binario";
        case INV_ERR_ID_EXHAUSTED:
            return "Limite maximo de identificadores (IDs) atingido";
        default:
            return "Erro desconhecido";
    }
}

const char *inventory_tx_type_str(int32_t tx_type) {
    switch (tx_type) {
        case TX_PURCHASE:
            return "Compra";
        case TX_SALE:
            return "Venda";
        default:
            return "-";
    }
}

int inventory_parse_decimal(const char *text, double *out_value) {
    if (text == NULL || out_value == NULL) {
        return 0;
    }

    char buf[64];
    size_t orig_len = trim_copy(buf, sizeof(buf), text);
    if (orig_len == 0 || orig_len >= sizeof(buf)) {
        return 0;
    }

    /* Accept only optional leading +/-, ASCII digits, and at most one '.' or ',' */
    size_t idx = 0;
    if (buf[idx] == '+' || buf[idx] == '-') {
        idx++;
    }

    size_t digit_count = 0;
    size_t sep_count = 0;
    for (; buf[idx] != '\0'; idx++) {
        unsigned char c = (unsigned char)buf[idx];
        if (isdigit(c)) {
            digit_count++;
        } else if (c == ',' || c == '.') {
            sep_count++;
            if (sep_count > 1) {
                return 0;
            }
            buf[idx] = '.';
        } else {
            return 0;
        }
    }

    if (digit_count == 0) {
        return 0;
    }

    /* Perform strtod in guaranteed "C" LC_NUMERIC locale to avoid pt_BR comma mismatch */
    char saved_locale[128];
    const char *current_loc = setlocale(LC_NUMERIC, NULL);
    int restore_locale = 0;
    if (current_loc != NULL && strcmp(current_loc, "C") != 0) {
        snprintf(saved_locale, sizeof(saved_locale), "%s", current_loc);
        setlocale(LC_NUMERIC, "C");
        restore_locale = 1;
    }

    errno = 0;
    char *end = NULL;
    double val = strtod(buf, &end);
    int saved_errno = errno;

    if (restore_locale) {
        setlocale(LC_NUMERIC, saved_locale);
    }

    if (saved_errno != 0 || end == buf || *end != '\0' || !isfinite(val)) {
        return 0;
    }

    *out_value = val;
    return 1;
}

int inventory_is_valid_name(const char *name) {
    if (name == NULL) {
        return 0;
    }

    char normalized[PRODUCT_NAME_MAX];
    size_t trimmed_len = trim_copy(normalized, sizeof(normalized), name);
    if (trimmed_len == 0 || trimmed_len >= PRODUCT_NAME_MAX) {
        return 0;
    }

    for (size_t i = 0; normalized[i] != '\0'; i++) {
        unsigned char c = (unsigned char)normalized[i];
        if (c == ';' || c == '\n' || c == '\r' || iscntrl(c)) {
            return 0;
        }
    }

    return 1;
}

InventoryStatus inventory_init(Inventory *inv, size_t initial_capacity) {
    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    inv->items = NULL;
    inv->count = 0;
    inv->capacity = 0;
    inv->next_id = 1;

    if (initial_capacity == 0) {
        initial_capacity = INVENTORY_INITIAL_CAPACITY;
    }

    if (initial_capacity > SIZE_MAX / sizeof(Product)) {
        return INV_ERR_ALLOC;
    }

    inv->items = calloc(initial_capacity, sizeof(Product));
    if (inv->items == NULL) {
        return INV_ERR_ALLOC;
    }

    inv->capacity = initial_capacity;
    return INV_OK;
}

void inventory_free(Inventory *inv) {
    if (inv == NULL) {
        return;
    }
    free(inv->items);
    inv->items = NULL;
    inv->count = 0;
    inv->capacity = 0;
    inv->next_id = 1;
}

InventoryStatus inventory_seed_defaults(Inventory *inv) {
    static const char *const default_products[] = {
        "arroz",
        "farinha",
        "batata",
        "cebola",
        "alho"
    };

    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    for (size_t i = 0; i < sizeof(default_products) / sizeof(default_products[0]); i++) {
        if (inventory_find_by_name_const(inv, default_products[i]) == NULL) {
            InventoryStatus st = inventory_create_product(
                inv,
                default_products[i],
                DEFAULT_PROFIT_MARGIN,
                NULL
            );
            if (st != INV_OK) {
                return st;
            }
        }
    }

    return INV_OK;
}

InventoryStatus inventory_create_product(
    Inventory *inv,
    const char *name,
    double profit_margin,
    uint32_t *out_id
) {
    if (inv == NULL || name == NULL) {
        return INV_ERR_NULL_ARG;
    }

    if (inv->next_id == 0) {
        return INV_ERR_ID_EXHAUSTED;
    }

    if (!inventory_is_valid_name(name)) {
        return INV_ERR_INVALID_NAME;
    }

    if (!isfinite(profit_margin) || profit_margin < 0.0 || !isfinite(1.0 + profit_margin)) {
        return INV_ERR_INVALID_VALUE;
    }

    char clean_name[PRODUCT_NAME_MAX];
    trim_copy(clean_name, sizeof(clean_name), name);

    if (inventory_find_by_name_const(inv, clean_name) != NULL) {
        return INV_ERR_DUPLICATE;
    }

    InventoryStatus st = ensure_capacity(inv, inv->count + 1);
    if (st != INV_OK) {
        return st;
    }

    Product p;
    memset(&p, 0, sizeof(p));
    p.id = inv->next_id;
    inv->next_id = (inv->next_id == UINT32_MAX) ? 0U : (inv->next_id + 1U);
    snprintf(p.name, sizeof(p.name), "%s", clean_name);
    p.profit_margin = profit_margin;
    p.last_tx_type = TX_NONE;

    inv->items[inv->count++] = p;
    if (out_id != NULL) {
        *out_id = p.id;
    }

    return INV_OK;
}

Product *inventory_find_by_id(Inventory *inv, uint32_t id) {
    if (inv == NULL || id == 0) {
        return NULL;
    }

    for (size_t i = 0; i < inv->count; i++) {
        if (inv->items[i].id == id) {
            return &inv->items[i];
        }
    }

    return NULL;
}

const Product *inventory_find_by_id_const(const Inventory *inv, uint32_t id) {
    if (inv == NULL || id == 0) {
        return NULL;
    }

    for (size_t i = 0; i < inv->count; i++) {
        if (inv->items[i].id == id) {
            return &inv->items[i];
        }
    }

    return NULL;
}

Product *inventory_find_by_name(Inventory *inv, const char *name) {
    if (inv == NULL || name == NULL) {
        return NULL;
    }

    char clean_name[PRODUCT_NAME_MAX];
    if (trim_copy(clean_name, sizeof(clean_name), name) == 0) {
        return NULL;
    }

    for (size_t i = 0; i < inv->count; i++) {
        if (equals_ignore_case(inv->items[i].name, clean_name)) {
            return &inv->items[i];
        }
    }

    return NULL;
}

const Product *inventory_find_by_name_const(const Inventory *inv, const char *name) {
    if (inv == NULL || name == NULL) {
        return NULL;
    }

    char clean_name[PRODUCT_NAME_MAX];
    if (trim_copy(clean_name, sizeof(clean_name), name) == 0) {
        return NULL;
    }

    for (size_t i = 0; i < inv->count; i++) {
        if (equals_ignore_case(inv->items[i].name, clean_name)) {
            return &inv->items[i];
        }
    }

    return NULL;
}

InventoryStatus inventory_update_product(
    Inventory *inv,
    uint32_t id,
    const char *new_name,
    double new_margin
) {
    if (inv == NULL || new_name == NULL) {
        return INV_ERR_NULL_ARG;
    }

    Product *target = inventory_find_by_id(inv, id);
    if (target == NULL) {
        return INV_ERR_NOT_FOUND;
    }

    if (!inventory_is_valid_name(new_name)) {
        return INV_ERR_INVALID_NAME;
    }

    if (!isfinite(new_margin) || new_margin < 0.0) {
        return INV_ERR_INVALID_VALUE;
    }

    double new_stock_value = 0.0;
    double new_sale_price = 0.0;
    if (!compute_derived_safe(target->stock_qty, target->avg_cost, new_margin,
                              &new_stock_value, &new_sale_price)) {
        return INV_ERR_INVALID_VALUE;
    }

    char clean_name[PRODUCT_NAME_MAX];
    trim_copy(clean_name, sizeof(clean_name), new_name);

    const Product *existing = inventory_find_by_name_const(inv, clean_name);
    if (existing != NULL && existing->id != id) {
        return INV_ERR_DUPLICATE;
    }

    snprintf(target->name, sizeof(target->name), "%s", clean_name);
    target->profit_margin = new_margin;
    target->stock_value = new_stock_value;
    target->sale_price = new_sale_price;

    return INV_OK;
}

InventoryStatus inventory_delete_product(Inventory *inv, uint32_t id) {
    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    for (size_t i = 0; i < inv->count; i++) {
        if (inv->items[i].id == id) {
            size_t tail = inv->count - i - 1;
            if (tail > 0) {
                memmove(&inv->items[i], &inv->items[i + 1], tail * sizeof(Product));
            }
            inv->count--;
            memset(&inv->items[inv->count], 0, sizeof(Product));
            return INV_OK;
        }
    }

    return INV_ERR_NOT_FOUND;
}

InventoryStatus inventory_register_purchase(
    Inventory *inv,
    uint32_t id,
    double quantity,
    double unit_cost
) {
    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    if (!isfinite(quantity) || !isfinite(unit_cost) || quantity <= 0.0 || unit_cost <= 0.0) {
        return INV_ERR_INVALID_VALUE;
    }

    Product *p = inventory_find_by_id(inv, id);
    if (p == NULL) {
        return INV_ERR_NOT_FOUND;
    }

    double new_qty = p->stock_qty + quantity;
    if (!isfinite(new_qty) || new_qty <= 0.0) {
        return INV_ERR_INVALID_VALUE;
    }

    double weighted_total = (p->stock_qty * p->avg_cost) + (quantity * unit_cost);
    if (!isfinite(weighted_total)) {
        return INV_ERR_INVALID_VALUE;
    }

    double new_avg_cost = weighted_total / new_qty;
    double new_stock_value = 0.0;
    double new_sale_price = 0.0;
    if (!isfinite(new_avg_cost) ||
        !compute_derived_safe(new_qty, new_avg_cost, p->profit_margin,
                              &new_stock_value, &new_sale_price)) {
        return INV_ERR_INVALID_VALUE;
    }

    p->avg_cost = new_avg_cost;
    p->stock_qty = new_qty;
    p->stock_value = new_stock_value;
    p->sale_price = new_sale_price;
    p->last_tx_qty = quantity;
    p->last_tx_unit_price = unit_cost;
    p->last_tx_type = TX_PURCHASE;

    return INV_OK;
}

InventoryStatus inventory_register_sale(
    Inventory *inv,
    uint32_t id,
    double quantity,
    double unit_price
) {
    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    if (!isfinite(quantity) || !isfinite(unit_price) || quantity <= 0.0 || unit_price <= 0.0) {
        return INV_ERR_INVALID_VALUE;
    }

    Product *p = inventory_find_by_id(inv, id);
    if (p == NULL) {
        return INV_ERR_NOT_FOUND;
    }

    if (quantity > p->stock_qty + INV_QTY_EPSILON) {
        return INV_ERR_INSUFFICIENT_STOCK;
    }

    double sale_total = quantity * unit_price;
    double new_revenue = p->total_revenue + sale_total;
    if (!isfinite(sale_total) || !isfinite(new_revenue)) {
        return INV_ERR_INVALID_VALUE;
    }

    double new_qty = p->stock_qty - quantity;
    if (new_qty < INV_QTY_EPSILON) {
        new_qty = 0.0;
    }

    double new_stock_value = 0.0;
    double new_sale_price = 0.0;
    if (!compute_derived_safe(new_qty, p->avg_cost, p->profit_margin,
                              &new_stock_value, &new_sale_price)) {
        return INV_ERR_INVALID_VALUE;
    }

    p->stock_qty = new_qty;
    p->stock_value = new_stock_value;
    p->sale_price = new_sale_price;
    p->total_revenue = new_revenue;
    p->last_tx_qty = quantity;
    p->last_tx_unit_price = unit_price;
    p->last_tx_type = TX_SALE;

    return INV_OK;
}

InventoryStatus inventory_reset_movements(Inventory *inv) {
    if (inv == NULL) {
        return INV_ERR_NULL_ARG;
    }

    for (size_t i = 0; i < inv->count; i++) {
        inv->items[i].stock_qty = 0.0;
        inv->items[i].avg_cost = 0.0;
        inv->items[i].stock_value = 0.0;
        inv->items[i].sale_price = 0.0;
        inv->items[i].total_revenue = 0.0;
        inv->items[i].last_tx_qty = 0.0;
        inv->items[i].last_tx_unit_price = 0.0;
        inv->items[i].last_tx_type = TX_NONE;
    }

    return INV_OK;
}

InventoryStatus inventory_compute_totals(const Inventory *inv, InventoryTotals *out_totals) {
    if (inv == NULL || out_totals == NULL) {
        return INV_ERR_NULL_ARG;
    }

    InventoryTotals acc;
    memset(&acc, 0, sizeof(acc));
    acc.product_count = inv->count;

    for (size_t i = 0; i < inv->count; i++) {
        acc.total_stock_qty += inv->items[i].stock_qty;
        acc.total_stock_value += inv->items[i].stock_value;
        acc.total_revenue += inv->items[i].total_revenue;
    }

    if (!isfinite(acc.total_stock_qty) ||
        !isfinite(acc.total_stock_value) ||
        !isfinite(acc.total_revenue)) {
        return INV_ERR_INVALID_VALUE;
    }

    *out_totals = acc;
    return INV_OK;
}

InventoryStatus inventory_append_record(Inventory *inv, const Product *record) {
    if (inv == NULL || record == NULL) {
        return INV_ERR_NULL_ARG;
    }

    if (record->id == 0 || !inventory_is_valid_name(record->name)) {
        return INV_ERR_INVALID_FORMAT;
    }

    if (!isfinite(record->stock_qty) || record->stock_qty < 0.0 ||
        !isfinite(record->avg_cost) || record->avg_cost < 0.0 ||
        !isfinite(record->profit_margin) || record->profit_margin < 0.0 ||
        !isfinite(record->total_revenue) || record->total_revenue < 0.0 ||
        !isfinite(record->last_tx_qty) || record->last_tx_qty < 0.0 ||
        !isfinite(record->last_tx_unit_price) || record->last_tx_unit_price < 0.0 ||
        record->last_tx_type < TX_NONE || record->last_tx_type > TX_SALE) {
        return INV_ERR_INVALID_FORMAT;
    }

    double derived_stock_value = 0.0;
    double derived_sale_price = 0.0;
    if (!compute_derived_safe(record->stock_qty, record->avg_cost, record->profit_margin,
                              &derived_stock_value, &derived_sale_price)) {
        return INV_ERR_INVALID_FORMAT;
    }

    char clean_name[PRODUCT_NAME_MAX];
    trim_copy(clean_name, sizeof(clean_name), record->name);

    if (inventory_find_by_id_const(inv, record->id) != NULL ||
        inventory_find_by_name_const(inv, clean_name) != NULL) {
        return INV_ERR_DUPLICATE;
    }

    InventoryStatus st = ensure_capacity(inv, inv->count + 1);
    if (st != INV_OK) {
        return st;
    }

    Product copy;
    memset(&copy, 0, sizeof(copy));
    copy = *record;
    snprintf(copy.name, sizeof(copy.name), "%s", clean_name);
    copy.stock_value = derived_stock_value;
    copy.sale_price = derived_sale_price;

    inv->items[inv->count++] = copy;
    if (inv->next_id != 0U) {
        if (copy.id == UINT32_MAX) {
            inv->next_id = 0U;
        } else if (copy.id >= inv->next_id) {
            inv->next_id = copy.id + 1U;
        }
    }

    return INV_OK;
}
