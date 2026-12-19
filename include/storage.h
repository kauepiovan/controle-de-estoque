#ifndef STORAGE_H
#define STORAGE_H

#include "inventory.h"

#include <stddef.h>

#define DEFAULT_TXT_PATH "produtos.txt"
#define DEFAULT_BIN_PATH "produtos.bin"

InventoryStatus storage_save_text(const Inventory *inv, const char *filepath);
InventoryStatus storage_load_text(Inventory *inv, const char *filepath);

InventoryStatus storage_save_binary(const Inventory *inv, const char *filepath);
InventoryStatus storage_load_binary(Inventory *inv, const char *filepath);

/* Unified startup auto-loader (bin -> txt -> default seed) used by both CLI and GUI */
InventoryStatus storage_autoload_default(
    Inventory *inv,
    const char *bin_path,
    const char *txt_path,
    char *out_msg,
    size_t out_msg_size
);

#endif /* STORAGE_H */
