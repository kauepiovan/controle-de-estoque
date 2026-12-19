#include "storage.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TXT_MAGIC_LINE "#CRUD_STOCK_TXT_V1"
#define TXT_NEXT_ID_PREFIX "#NEXT_ID="
#define TXT_HEADER_LINE "id;name;stock_qty;avg_cost;stock_value;profit_margin;sale_price;total_revenue;last_tx_qty;last_tx_unit_price;last_tx_type"
#define BIN_MAGIC "CRUDEV1"
#define BIN_VERSION 1U
#define MAX_BINARY_RECORDS 100000U

typedef struct {
    char magic[8];
    uint32_t version;
    uint32_t record_count;
    uint32_t next_id;
    uint32_t checksum;
} BinaryHeader;

_Static_assert(sizeof(BinaryHeader) == 24, "BinaryHeader must have no implicit padding");

typedef struct {
    char saved[128];
    int active;
} NumericLocaleGuard;

static NumericLocaleGuard enter_c_numeric_locale(void) {
    NumericLocaleGuard guard;
    memset(&guard, 0, sizeof(guard));

    const char *current = setlocale(LC_NUMERIC, NULL);
    if (current != NULL && strcmp(current, "C") != 0) {
        snprintf(guard.saved, sizeof(guard.saved), "%s", current);
        setlocale(LC_NUMERIC, "C");
        guard.active = 1;
    }
    return guard;
}

static void leave_c_numeric_locale(const NumericLocaleGuard *guard) {
    if (guard != NULL && guard->active) {
        setlocale(LC_NUMERIC, guard->saved);
    }
}

static char *build_temp_path(const char *filepath) {
    size_t len = strlen(filepath);
    if (len > SIZE_MAX - 5) {
        return NULL;
    }
    char *tmp = malloc(len + 5);
    if (tmp == NULL) {
        return NULL;
    }
    memcpy(tmp, filepath, len);
    memcpy(tmp + len, ".tmp", 5);
    return tmp;
}

/* FNV-1a 32-bit checksum over raw bytes for binary file integrity verification */
static uint32_t compute_fnv1a(const void *data, size_t size) {
    const unsigned char *bytes = (const unsigned char *)data;
    uint32_t hash = 2166136261U;
    for (size_t i = 0; i < size; i++) {
        hash ^= (uint32_t)bytes[i];
        hash *= 16777619U;
    }
    return hash;
}

static void strip_line_ending(char *line) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        line[--len] = '\0';
    }
}

static int parse_u32_token(const char *token, uint32_t *out) {
    if (token == NULL || !isdigit((unsigned char)token[0])) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    unsigned long val = strtoul(token, &end, 10);
    if (errno != 0 || end == token || *end != '\0' || val > UINT32_MAX) {
        return 0;
    }
    *out = (uint32_t)val;
    return 1;
}

static int parse_i32_token(const char *token, int32_t *out) {
    if (token == NULL || (!isdigit((unsigned char)token[0]) && token[0] != '-')) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    long val = strtol(token, &end, 10);
    if (errno != 0 || end == token || *end != '\0' || val < INT32_MIN || val > INT32_MAX) {
        return 0;
    }
    *out = (int32_t)val;
    return 1;
}

static int parse_double_token_c_locale(const char *token, double *out) {
    if (token == NULL || *token == '\0') {
        return 0;
    }
    /* Reject leading spaces or hex floats ("0x...") in serialized text files */
    if (isspace((unsigned char)token[0])) {
        return 0;
    }
    if (token[0] == '0' && (token[1] == 'x' || token[1] == 'X')) {
        return 0;
    }
    if ((token[0] == '+' || token[0] == '-') && token[1] == '0' &&
        (token[2] == 'x' || token[2] == 'X')) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    double val = strtod(token, &end);
    if (errno != 0 || end == token || *end != '\0' || !isfinite(val)) {
        return 0;
    }
    *out = val;
    return 1;
}

static int split_semicolon_fields(char *line, char **fields, size_t expected_fields) {
    size_t count = 0;
    char *cursor = line;

    while (count < expected_fields) {
        fields[count++] = cursor;
        char *sep = strchr(cursor, ';');
        if (sep == NULL) {
            break;
        }
        *sep = '\0';
        cursor = sep + 1;
    }

    if (count != expected_fields) {
        return 0;
    }

    /* Reject extra unexpected delimiters */
    if (strchr(fields[expected_fields - 1], ';') != NULL) {
        return 0;
    }

    return 1;
}

InventoryStatus storage_save_text(const Inventory *inv, const char *filepath) {
    if (inv == NULL || filepath == NULL || filepath[0] == '\0') {
        return INV_ERR_NULL_ARG;
    }

    char *tmp_path = build_temp_path(filepath);
    if (tmp_path == NULL) {
        return INV_ERR_ALLOC;
    }

    NumericLocaleGuard loc_guard = enter_c_numeric_locale();
    InventoryStatus st = INV_OK;

    FILE *fp = fopen(tmp_path, "w");
    if (fp == NULL) {
        leave_c_numeric_locale(&loc_guard);
        free(tmp_path);
        return INV_ERR_IO;
    }

    if (fprintf(fp, "%s\n%s%u\n%s\n",
                TXT_MAGIC_LINE,
                TXT_NEXT_ID_PREFIX,
                inv->next_id,
                TXT_HEADER_LINE) < 0) {
        st = INV_ERR_IO;
    }

    for (size_t i = 0; st == INV_OK && i < inv->count; i++) {
        const Product *p = &inv->items[i];
        int written = fprintf(
            fp,
            "%u;%s;%.6f;%.6f;%.6f;%.6f;%.6f;%.6f;%.6f;%.6f;%d\n",
            p->id,
            p->name,
            p->stock_qty,
            p->avg_cost,
            p->stock_value,
            p->profit_margin,
            p->sale_price,
            p->total_revenue,
            p->last_tx_qty,
            p->last_tx_unit_price,
            p->last_tx_type
        );
        if (written < 0) {
            st = INV_ERR_IO;
        }
    }

    if (st == INV_OK && fflush(fp) != 0) {
        st = INV_ERR_IO;
    }

    if (fclose(fp) != 0) {
        st = INV_ERR_IO;
    }

    leave_c_numeric_locale(&loc_guard);

    if (st != INV_OK) {
        remove(tmp_path);
        free(tmp_path);
        return st;
    }

    if (rename(tmp_path, filepath) != 0) {
        remove(tmp_path);
        free(tmp_path);
        return INV_ERR_IO;
    }

    free(tmp_path);
    return INV_OK;
}

InventoryStatus storage_load_text(Inventory *inv, const char *filepath) {
    if (inv == NULL || filepath == NULL || filepath[0] == '\0') {
        return INV_ERR_NULL_ARG;
    }

    errno = 0;
    FILE *fp = fopen(filepath, "r");
    if (fp == NULL) {
        return (errno == ENOENT) ? INV_ERR_FILE_NOT_FOUND : INV_ERR_IO;
    }

    NumericLocaleGuard loc_guard = enter_c_numeric_locale();

    char line[512];
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        leave_c_numeric_locale(&loc_guard);
        return INV_ERR_INVALID_FORMAT;
    }
    strip_line_ending(line);
    if (strcmp(line, TXT_MAGIC_LINE) != 0) {
        fclose(fp);
        leave_c_numeric_locale(&loc_guard);
        return INV_ERR_INVALID_FORMAT;
    }

    /* Read optional #NEXT_ID=<u32> metadata line or column header line directly */
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        leave_c_numeric_locale(&loc_guard);
        return INV_ERR_INVALID_FORMAT;
    }
    strip_line_ending(line);

    int has_next_id = 0;
    uint32_t file_next_id = 1U;
    size_t prefix_len = strlen(TXT_NEXT_ID_PREFIX);
    if (strncmp(line, TXT_NEXT_ID_PREFIX, prefix_len) == 0) {
        if (!parse_u32_token(line + prefix_len, &file_next_id)) {
            fclose(fp);
            leave_c_numeric_locale(&loc_guard);
            return INV_ERR_INVALID_FORMAT;
        }
        has_next_id = 1;

        if (fgets(line, sizeof(line), fp) == NULL) {
            fclose(fp);
            leave_c_numeric_locale(&loc_guard);
            return INV_ERR_INVALID_FORMAT;
        }
        strip_line_ending(line);
    }

    if (strcmp(line, TXT_HEADER_LINE) != 0) {
        fclose(fp);
        leave_c_numeric_locale(&loc_guard);
        return INV_ERR_INVALID_FORMAT;
    }

    Inventory temp;
    InventoryStatus st = inventory_init(&temp, INVENTORY_INITIAL_CAPACITY);
    if (st != INV_OK) {
        fclose(fp);
        leave_c_numeric_locale(&loc_guard);
        return st;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        /* Reject truncated overly long lines */
        if (strchr(line, '\n') == NULL && !feof(fp)) {
            st = INV_ERR_INVALID_FORMAT;
            break;
        }

        strip_line_ending(line);
        if (line[0] == '\0') {
            continue;
        }

        char *fields[11];
        if (!split_semicolon_fields(line, fields, 11)) {
            st = INV_ERR_INVALID_FORMAT;
            break;
        }

        Product p;
        memset(&p, 0, sizeof(p));

        if (!parse_u32_token(fields[0], &p.id) ||
            !inventory_is_valid_name(fields[1]) ||
            !parse_double_token_c_locale(fields[2], &p.stock_qty) ||
            !parse_double_token_c_locale(fields[3], &p.avg_cost) ||
            !parse_double_token_c_locale(fields[4], &p.stock_value) ||
            !parse_double_token_c_locale(fields[5], &p.profit_margin) ||
            !parse_double_token_c_locale(fields[6], &p.sale_price) ||
            !parse_double_token_c_locale(fields[7], &p.total_revenue) ||
            !parse_double_token_c_locale(fields[8], &p.last_tx_qty) ||
            !parse_double_token_c_locale(fields[9], &p.last_tx_unit_price) ||
            !parse_i32_token(fields[10], &p.last_tx_type)) {
            st = INV_ERR_INVALID_FORMAT;
            break;
        }

        snprintf(p.name, sizeof(p.name), "%s", fields[1]);
        st = inventory_append_record(&temp, &p);
        if (st != INV_OK) {
            break;
        }
    }

    if (st == INV_OK && ferror(fp)) {
        st = INV_ERR_IO;
    }

    fclose(fp);
    leave_c_numeric_locale(&loc_guard);

    if (st != INV_OK) {
        inventory_free(&temp);
        return st;
    }

    if (has_next_id) {
        if (file_next_id == 0U && temp.next_id != 0U) {
            inventory_free(&temp);
            return INV_ERR_INVALID_FORMAT;
        }
        if (temp.next_id != 0U && file_next_id > temp.next_id) {
            temp.next_id = file_next_id;
        }
    }

    /* Atomic swap: preserve previous state if anything failed */
    inventory_free(inv);
    *inv = temp;
    return INV_OK;
}

InventoryStatus storage_save_binary(const Inventory *inv, const char *filepath) {
    if (inv == NULL || filepath == NULL || filepath[0] == '\0') {
        return INV_ERR_NULL_ARG;
    }

    if (inv->count > MAX_BINARY_RECORDS) {
        return INV_ERR_INVALID_VALUE;
    }

    char *tmp_path = build_temp_path(filepath);
    if (tmp_path == NULL) {
        return INV_ERR_ALLOC;
    }

    FILE *fp = fopen(tmp_path, "wb");
    if (fp == NULL) {
        free(tmp_path);
        return INV_ERR_IO;
    }

    BinaryHeader header;
    memset(&header, 0, sizeof(header));
    memcpy(header.magic, BIN_MAGIC, sizeof(BIN_MAGIC));
    header.version = BIN_VERSION;
    header.record_count = (uint32_t)inv->count;
    header.next_id = inv->next_id;
    header.checksum = (inv->count > 0)
        ? compute_fnv1a(inv->items, inv->count * sizeof(Product))
        : 0U;

    InventoryStatus st = INV_OK;
    if (fwrite(&header, sizeof(header), 1, fp) != 1) {
        st = INV_ERR_IO;
    }

    if (st == INV_OK && inv->count > 0) {
        if (fwrite(inv->items, sizeof(Product), inv->count, fp) != inv->count) {
            st = INV_ERR_IO;
        }
    }

    if (st == INV_OK && fflush(fp) != 0) {
        st = INV_ERR_IO;
    }

    if (fclose(fp) != 0) {
        st = INV_ERR_IO;
    }

    if (st != INV_OK) {
        remove(tmp_path);
        free(tmp_path);
        return st;
    }

    if (rename(tmp_path, filepath) != 0) {
        remove(tmp_path);
        free(tmp_path);
        return INV_ERR_IO;
    }

    free(tmp_path);
    return INV_OK;
}

InventoryStatus storage_load_binary(Inventory *inv, const char *filepath) {
    if (inv == NULL || filepath == NULL || filepath[0] == '\0') {
        return INV_ERR_NULL_ARG;
    }

    errno = 0;
    FILE *fp = fopen(filepath, "rb");
    if (fp == NULL) {
        return (errno == ENOENT) ? INV_ERR_FILE_NOT_FOUND : INV_ERR_IO;
    }

    BinaryHeader header;
    if (fread(&header, sizeof(header), 1, fp) != 1) {
        InventoryStatus err_st = ferror(fp) ? INV_ERR_IO : INV_ERR_INVALID_FORMAT;
        fclose(fp);
        return err_st;
    }

    if (memcmp(header.magic, BIN_MAGIC, sizeof(BIN_MAGIC)) != 0 ||
        header.version != BIN_VERSION ||
        header.record_count > MAX_BINARY_RECORDS) {
        fclose(fp);
        return INV_ERR_INVALID_FORMAT;
    }

    Product *raw_buffer = NULL;
    if (header.record_count > 0) {
        raw_buffer = calloc(header.record_count, sizeof(Product));
        if (raw_buffer == NULL) {
            fclose(fp);
            return INV_ERR_ALLOC;
        }

        if (fread(raw_buffer, sizeof(Product), header.record_count, fp) != header.record_count) {
            InventoryStatus err_st = ferror(fp) ? INV_ERR_IO : INV_ERR_INVALID_FORMAT;
            free(raw_buffer);
            fclose(fp);
            return err_st;
        }
    }

    /* Ensure no unexpected trailing data or stream read error exists */
    unsigned char extra = 0;
    if (fread(&extra, 1, 1, fp) != 0) {
        free(raw_buffer);
        fclose(fp);
        return INV_ERR_INVALID_FORMAT;
    }
    if (ferror(fp)) {
        free(raw_buffer);
        fclose(fp);
        return INV_ERR_IO;
    }

    fclose(fp);

    uint32_t expected_checksum = (header.record_count > 0)
        ? compute_fnv1a(raw_buffer, (size_t)header.record_count * sizeof(Product))
        : 0U;
    if (expected_checksum != header.checksum) {
        free(raw_buffer);
        return INV_ERR_CHECKSUM;
    }

    Inventory temp;
    size_t initial_cap = (header.record_count > INVENTORY_INITIAL_CAPACITY)
        ? header.record_count
        : INVENTORY_INITIAL_CAPACITY;
    InventoryStatus st = inventory_init(&temp, initial_cap);
    if (st != INV_OK) {
        free(raw_buffer);
        return st;
    }

    for (uint32_t i = 0; i < header.record_count; i++) {
        /* Guarantee NUL termination before passing name to string validators */
        if (memchr(raw_buffer[i].name, '\0', PRODUCT_NAME_MAX) == NULL) {
            st = INV_ERR_INVALID_FORMAT;
            break;
        }

        st = inventory_append_record(&temp, &raw_buffer[i]);
        if (st != INV_OK) {
            break;
        }
    }

    free(raw_buffer);

    if (st != INV_OK) {
        inventory_free(&temp);
        return st;
    }

    if (header.next_id == 0U && temp.next_id != 0U) {
        inventory_free(&temp);
        return INV_ERR_INVALID_FORMAT;
    }
    if (temp.next_id != 0U && header.next_id > temp.next_id) {
        temp.next_id = header.next_id;
    }

    /* Atomic swap */
    inventory_free(inv);
    *inv = temp;
    return INV_OK;
}

InventoryStatus storage_autoload_default(
    Inventory *inv,
    const char *bin_path,
    const char *txt_path,
    char *out_msg,
    size_t out_msg_size
) {
    if (inv == NULL || bin_path == NULL || txt_path == NULL) {
        return INV_ERR_NULL_ARG;
    }

    InventoryStatus st = storage_load_binary(inv, bin_path);
    if (st == INV_OK) {
        if (out_msg != NULL && out_msg_size > 0) {
            snprintf(out_msg, out_msg_size,
                     "[OK] Dados carregados automaticamente de %s.", bin_path);
        }
        return INV_OK;
    }

    if (st == INV_ERR_FILE_NOT_FOUND) {
        st = storage_load_text(inv, txt_path);
        if (st == INV_OK) {
            if (out_msg != NULL && out_msg_size > 0) {
                snprintf(out_msg, out_msg_size,
                         "[OK] Dados carregados automaticamente de %s.", txt_path);
            }
            return INV_OK;
        }

        if (st == INV_ERR_FILE_NOT_FOUND) {
            InventoryStatus seed_st = inventory_seed_defaults(inv);
            if (seed_st != INV_OK) {
                return seed_st;
            }
            if (out_msg != NULL && out_msg_size > 0) {
                snprintf(out_msg, out_msg_size,
                         "[OK] Catalogo padrao inicializado (nenhum arquivo local encontrado).");
            }
            return INV_OK;
        }

        InventoryStatus seed_st = inventory_seed_defaults(inv);
        if (seed_st != INV_OK) {
            return seed_st;
        }
        if (out_msg != NULL && out_msg_size > 0) {
            snprintf(out_msg, out_msg_size,
                     "[Aviso] Falha ao carregar %s (%s). Catalogo padrao carregado.",
                     txt_path, inventory_status_str(st));
        }
        return INV_OK;
    }

    /* Binary file existed but failed (corrupt, checksum, permission, etc.) */
    InventoryStatus seed_st = inventory_seed_defaults(inv);
    if (seed_st != INV_OK) {
        return seed_st;
    }
    if (out_msg != NULL && out_msg_size > 0) {
        snprintf(out_msg, out_msg_size,
                 "[Aviso] Falha ao carregar %s (%s). Catalogo padrao carregado.",
                 bin_path, inventory_status_str(st));
    }
    return INV_OK;
}
