#include "gui.h"
#include "inventory.h"
#include "storage.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    Inventory inv;
    InventoryStatus st = inventory_init(&inv, INVENTORY_INITIAL_CAPACITY);
    if (st != INV_OK) {
        fprintf(stderr, "Erro fatal ao inicializar inventario: %s\n", inventory_status_str(st));
        return EXIT_FAILURE;
    }

    char startup_msg[256];
    st = storage_autoload_default(&inv, DEFAULT_BIN_PATH, DEFAULT_TXT_PATH,
                                  startup_msg, sizeof(startup_msg));
    if (st != INV_OK) {
        fprintf(stderr, "Erro fatal ao inicializar dados: %s\n", inventory_status_str(st));
        inventory_free(&inv);
        return EXIT_FAILURE;
    }

    int exit_code = gui_run(&inv, startup_msg, argc, argv);
    inventory_free(&inv);
    return exit_code;
}
