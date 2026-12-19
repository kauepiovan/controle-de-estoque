#ifndef INVENTORY_H
#define INVENTORY_H

#include <stddef.h>
#include <stdint.h>

#define PRODUCT_NAME_MAX 64
#define DEFAULT_PROFIT_MARGIN 0.20
#define INVENTORY_INITIAL_CAPACITY 8
#define INV_QTY_EPSILON 1e-9

typedef enum {
    TX_NONE = 0,
    TX_PURCHASE = 1,
    TX_SALE = 2
} TransactionType;

typedef enum {
    INV_OK = 0,
    INV_ERR_NULL_ARG,
    INV_ERR_ALLOC,
    INV_ERR_INVALID_NAME,
    INV_ERR_INVALID_VALUE,
    INV_ERR_DUPLICATE,
    INV_ERR_NOT_FOUND,
    INV_ERR_INSUFFICIENT_STOCK,
    INV_ERR_FILE_NOT_FOUND,
    INV_ERR_IO,
    INV_ERR_INVALID_FORMAT,
    INV_ERR_CHECKSUM,
    INV_ERR_ID_EXHAUSTED
} InventoryStatus;

typedef struct {
    double stock_qty;
    double avg_cost;
    double stock_value;
    double profit_margin;
    double sale_price;
    double total_revenue;
    double last_tx_qty;
    double last_tx_unit_price;
    uint32_t id;
    int32_t last_tx_type;
    char name[PRODUCT_NAME_MAX];
} Product;

_Static_assert(sizeof(Product) == 136, "Product struct must have no implicit padding");

typedef struct {
    Product *items;
    size_t count;
    size_t capacity;
    uint32_t next_id;
} Inventory;

typedef struct {
    size_t product_count;
    double total_stock_qty;
    double total_stock_value;
    double total_revenue;
} InventoryTotals;

/* Status & formatting helpers */
const char *inventory_status_str(InventoryStatus status);
const char *inventory_tx_type_str(int32_t tx_type);

/* Locale-independent decimal parsing helper (accepts '.' or ',') */
int inventory_parse_decimal(const char *text, double *out_value);

/* Summary helper */
InventoryStatus inventory_compute_totals(const Inventory *inv, InventoryTotals *out_totals);

/* Lifecycle */
InventoryStatus inventory_init(Inventory *inv, size_t initial_capacity);
void inventory_free(Inventory *inv);
InventoryStatus inventory_seed_defaults(Inventory *inv);

/* CRUD operations */
InventoryStatus inventory_create_product(
    Inventory *inv,
    const char *name,
    double profit_margin,
    uint32_t *out_id
);
Product *inventory_find_by_id(Inventory *inv, uint32_t id);
const Product *inventory_find_by_id_const(const Inventory *inv, uint32_t id);
Product *inventory_find_by_name(Inventory *inv, const char *name);
const Product *inventory_find_by_name_const(const Inventory *inv, const char *name);
InventoryStatus inventory_update_product(
    Inventory *inv,
    uint32_t id,
    const char *new_name,
    double new_margin
);
InventoryStatus inventory_delete_product(Inventory *inv, uint32_t id);

/* Stock movement operations */
InventoryStatus inventory_register_purchase(
    Inventory *inv,
    uint32_t id,
    double quantity,
    double unit_cost
);
InventoryStatus inventory_register_sale(
    Inventory *inv,
    uint32_t id,
    double quantity,
    double unit_price
);
InventoryStatus inventory_reset_movements(Inventory *inv);

/* Internal/storage helper to append a pre-validated record */
InventoryStatus inventory_append_record(Inventory *inv, const Product *record);

/* Validation helper */
int inventory_is_valid_name(const char *name);

#endif /* INVENTORY_H */
