#include "inventory.h"
#include "storage.h"

#include <assert.h>
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EPSILON 1e-6

static int approx_equal(double a, double b) {
    return fabs(a - b) < EPSILON;
}

static void tc01_init_and_seed_defaults(void) {
    Inventory inv;
    assert(inventory_init(&inv, 2) == INV_OK);
    assert(inv.count == 0);
    assert(inv.capacity == 2);

    assert(inventory_seed_defaults(&inv) == INV_OK);
    assert(inv.count == 5);
    assert(inv.capacity >= 5);
    assert(inventory_find_by_name(&inv, "arroz") != NULL);
    assert(inventory_find_by_name(&inv, "FARINHA") != NULL);
    assert(inventory_find_by_name(&inv, "  Alho ") != NULL);

    /* Calling seed again must be idempotent */
    assert(inventory_seed_defaults(&inv) == INV_OK);
    assert(inv.count == 5);

    inventory_free(&inv);
    assert(inv.items == NULL);
    assert(inv.count == 0);
    printf("[PASS] TC01 - Inicializacao, seed padrao e liberacao de memoria\n");
}

static void tc02_create_dynamic_growth_and_duplicates(void) {
    Inventory inv;
    assert(inventory_init(&inv, 2) == INV_OK);

    for (int i = 0; i < 20; i++) {
        char name[32];
        snprintf(name, sizeof(name), "Produto_%d", i);
        uint32_t id = 0;
        assert(inventory_create_product(&inv, name, DEFAULT_PROFIT_MARGIN, &id) == INV_OK);
        assert(id == (uint32_t)(i + 1));
    }

    assert(inv.count == 20);
    assert(inv.capacity >= 20);

    /* Duplicate detection must be case-insensitive and trim spaces */
    assert(inventory_create_product(&inv, "produto_0", 0.20, NULL) == INV_ERR_DUPLICATE);
    assert(inventory_create_product(&inv, "  PRODUTO_19  ", 0.20, NULL) == INV_ERR_DUPLICATE);

    inventory_free(&inv);
    printf("[PASS] TC02 - Cadastro dinamico (realloc) e bloqueio de duplicidade\n");
}

static void tc03_validate_names_and_margins(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    assert(inventory_create_product(&inv, "", 0.20, NULL) == INV_ERR_INVALID_NAME);
    assert(inventory_create_product(&inv, "   \t  ", 0.20, NULL) == INV_ERR_INVALID_NAME);
    assert(inventory_create_product(&inv, "arroz;feijao", 0.20, NULL) == INV_ERR_INVALID_NAME);
    assert(inventory_create_product(&inv, "arroz\nquebra", 0.20, NULL) == INV_ERR_INVALID_NAME);

    char too_long[PRODUCT_NAME_MAX + 10];
    memset(too_long, 'a', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = '\0';
    assert(inventory_create_product(&inv, too_long, 0.20, NULL) == INV_ERR_INVALID_NAME);

    assert(inventory_create_product(&inv, "Feijao", -0.05, NULL) == INV_ERR_INVALID_VALUE);
    assert(inventory_create_product(&inv, "Feijao", NAN, NULL) == INV_ERR_INVALID_VALUE);
    assert(inventory_create_product(&inv, "Feijao", INFINITY, NULL) == INV_ERR_INVALID_VALUE);

    inventory_free(&inv);
    printf("[PASS] TC03 - Validacao de nomes e margens invalidas\n");
}

static void tc04_find_and_update_product(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id1 = 0, id2 = 0;
    assert(inventory_create_product(&inv, "Arroz", 0.20, &id1) == INV_OK);
    assert(inventory_create_product(&inv, "Feijao", 0.20, &id2) == INV_OK);
    assert(inventory_register_purchase(&inv, id1, 10.0, 20.0) == INV_OK);

    /* Update name and margin -> sale_price must recalculate from 24.0 to 30.0 */
    assert(inventory_update_product(&inv, id1, "Arroz Integral", 0.50) == INV_OK);
    const Product *p = inventory_find_by_id_const(&inv, id1);
    assert(p != NULL);
    assert(strcmp(p->name, "Arroz Integral") == 0);
    assert(approx_equal(p->sale_price, 30.0));

    /* Updating to another product's name must fail */
    assert(inventory_update_product(&inv, id1, "feijao", 0.25) == INV_ERR_DUPLICATE);
    assert(inventory_update_product(&inv, 999, "Inexistente", 0.20) == INV_ERR_NOT_FOUND);

    inventory_free(&inv);
    printf("[PASS] TC04 - Consulta e atualizacao com recalculo de preco de venda\n");
}

static void tc05_delete_product_and_compaction(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id1 = 0, id2 = 0, id3 = 0;
    assert(inventory_create_product(&inv, "ItemA", 0.20, &id1) == INV_OK);
    assert(inventory_create_product(&inv, "ItemB", 0.20, &id2) == INV_OK);
    assert(inventory_create_product(&inv, "ItemC", 0.20, &id3) == INV_OK);

    /* Delete middle element */
    assert(inventory_delete_product(&inv, id2) == INV_OK);
    assert(inv.count == 2);
    assert(inventory_find_by_id(&inv, id2) == NULL);
    assert(inventory_find_by_id(&inv, id1) != NULL);
    assert(inventory_find_by_id(&inv, id3) != NULL);

    /* Deleting again must return NOT_FOUND */
    assert(inventory_delete_product(&inv, id2) == INV_ERR_NOT_FOUND);

    /* Delete remaining */
    assert(inventory_delete_product(&inv, id1) == INV_OK);
    assert(inventory_delete_product(&inv, id3) == INV_OK);
    assert(inv.count == 0);

    inventory_free(&inv);
    printf("[PASS] TC05 - Remocao de produtos e compactacao segura do vetor\n");
}

static void tc06_purchase_weighted_average_cost(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Arroz", 0.20, &id) == INV_OK);

    /* First purchase: 10 units @ 5.00 -> avg=5.00, val=50.00, sale=6.00 */
    assert(inventory_register_purchase(&inv, id, 10.0, 5.0) == INV_OK);
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(approx_equal(p->stock_qty, 10.0));
    assert(approx_equal(p->avg_cost, 5.0));
    assert(approx_equal(p->stock_value, 50.0));
    assert(approx_equal(p->sale_price, 6.0));
    assert(p->last_tx_type == TX_PURCHASE);

    /* Second purchase: 30 units @ 9.00 -> avg=(50+270)/40 = 8.00, val=320.00, sale=9.60 */
    assert(inventory_register_purchase(&inv, id, 30.0, 9.0) == INV_OK);
    assert(approx_equal(p->stock_qty, 40.0));
    assert(approx_equal(p->avg_cost, 8.0));
    assert(approx_equal(p->stock_value, 320.0));
    assert(approx_equal(p->sale_price, 9.6));

    inventory_free(&inv);
    printf("[PASS] TC06 - Compras e calculo exato do preco medio ponderado\n");
}

static void tc07_purchase_invalid_and_zero_division_guard(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Batata", 0.20, &id) == INV_OK);

    assert(inventory_register_purchase(&inv, id, 0.0, 10.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_purchase(&inv, id, -5.0, 10.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_purchase(&inv, id, 5.0, 0.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_purchase(&inv, id, 5.0, -2.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_purchase(&inv, id, NAN, 2.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_purchase(&inv, 999, 5.0, 2.0) == INV_ERR_NOT_FOUND);

    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(approx_equal(p->stock_qty, 0.0));
    assert(approx_equal(p->avg_cost, 0.0));

    inventory_free(&inv);
    printf("[PASS] TC07 - Protecao contra divisao por zero e compras invalidas\n");
}

static void tc08_sale_and_revenue_calculation(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Cebola", 0.20, &id) == INV_OK);
    assert(inventory_register_purchase(&inv, id, 20.0, 10.0) == INV_OK);

    /* Sell 8 units at suggested sale price (12.00) */
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(inventory_register_sale(&inv, id, 8.0, p->sale_price) == INV_OK);
    assert(approx_equal(p->stock_qty, 12.0));
    assert(approx_equal(p->avg_cost, 10.0));
    assert(approx_equal(p->stock_value, 120.0));
    assert(approx_equal(p->total_revenue, 96.0));
    assert(p->last_tx_type == TX_SALE);

    /* Sell remaining 12 units at 15.00 -> stock reaches exact 0.0 */
    assert(inventory_register_sale(&inv, id, 12.0, 15.0) == INV_OK);
    assert(approx_equal(p->stock_qty, 0.0));
    assert(approx_equal(p->stock_value, 0.0));
    assert(approx_equal(p->total_revenue, 276.0));

    inventory_free(&inv);
    printf("[PASS] TC08 - Vendas, baixa de estoque e apuracao de faturamento\n");
}

static void tc09_sale_blocks_insufficient_stock(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Alho", 0.20, &id) == INV_OK);
    assert(inventory_register_purchase(&inv, id, 5.0, 10.0) == INV_OK);

    assert(inventory_register_sale(&inv, id, 5.01, 12.0) == INV_ERR_INSUFFICIENT_STOCK);
    assert(inventory_register_sale(&inv, id, 0.0, 12.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_sale(&inv, id, -1.0, 12.0) == INV_ERR_INVALID_VALUE);
    assert(inventory_register_sale(&inv, id, 1.0, 0.0) == INV_ERR_INVALID_VALUE);

    /* State must remain completely unchanged */
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(approx_equal(p->stock_qty, 5.0));
    assert(approx_equal(p->total_revenue, 0.0));

    inventory_free(&inv);
    printf("[PASS] TC09 - Bloqueio de venda sem saldo e preservacao de estado\n");
}

static void tc10_reset_movements(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Farinha", 0.35, &id) == INV_OK);
    assert(inventory_register_purchase(&inv, id, 10.0, 4.0) == INV_OK);
    assert(inventory_register_sale(&inv, id, 2.0, 6.0) == INV_OK);

    assert(inventory_reset_movements(&inv) == INV_OK);
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(p != NULL);
    assert(strcmp(p->name, "Farinha") == 0);
    assert(approx_equal(p->profit_margin, 0.35));
    assert(approx_equal(p->stock_qty, 0.0));
    assert(approx_equal(p->avg_cost, 0.0));
    assert(approx_equal(p->stock_value, 0.0));
    assert(approx_equal(p->sale_price, 0.0));
    assert(approx_equal(p->total_revenue, 0.0));
    assert(p->last_tx_type == TX_NONE);

    inventory_free(&inv);
    printf("[PASS] TC10 - Zerar movimentacoes preservando catalogo e margens\n");
}

static void tc11_text_storage_roundtrip(void) {
    const char *path = "/tmp/crud_in_c_test_roundtrip.txt";
    Inventory src;
    assert(inventory_init(&src, 4) == INV_OK);
    assert(inventory_seed_defaults(&src) == INV_OK);

    const Product *arroz = inventory_find_by_name_const(&src, "arroz");
    assert(arroz != NULL);
    assert(inventory_register_purchase(&src, arroz->id, 15.0, 6.50) == INV_OK);
    assert(inventory_register_sale(&src, arroz->id, 5.0, 8.00) == INV_OK);

    assert(storage_save_text(&src, path) == INV_OK);

    Inventory dst;
    assert(inventory_init(&dst, 2) == INV_OK);
    assert(storage_load_text(&dst, path) == INV_OK);

    assert(dst.count == src.count);
    const Product *loaded = inventory_find_by_name_const(&dst, "arroz");
    assert(loaded != NULL);
    assert(approx_equal(loaded->stock_qty, 10.0));
    assert(approx_equal(loaded->avg_cost, 6.50));
    assert(approx_equal(loaded->stock_value, 65.0));
    assert(approx_equal(loaded->sale_price, 7.80));
    assert(approx_equal(loaded->total_revenue, 40.0));
    assert(loaded->last_tx_type == TX_SALE);

    remove(path);
    inventory_free(&src);
    inventory_free(&dst);
    printf("[PASS] TC11 - Persistencia texto (.txt) ida e volta completa\n");
}

static void tc12_text_storage_error_handling_and_atomicity(void) {
    const char *missing = "/tmp/crud_in_c_does_not_exist_12345.txt";
    const char *corrupt = "/tmp/crud_in_c_test_corrupt.txt";

    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);
    assert(inventory_create_product(&inv, "Original", 0.20, NULL) == INV_OK);

    assert(storage_load_text(&inv, missing) == INV_ERR_FILE_NOT_FOUND);
    assert(inv.count == 1);
    assert(inventory_find_by_name(&inv, "Original") != NULL);

    FILE *fp = fopen(corrupt, "w");
    assert(fp != NULL);
    fprintf(fp, "#CRUD_STOCK_TXT_V1\n");
    fprintf(fp, "id;name;stock_qty;avg_cost;stock_value;profit_margin;sale_price;total_revenue;last_tx_qty;last_tx_unit_price;last_tx_type\n");
    fprintf(fp, "1;Valido;10.0;2.0;20.0;0.2;2.4;0.0;10.0;2.0;1\n");
    fprintf(fp, "2;Quebrado;NOT_A_NUMBER;2.0;20.0;0.2;2.4;0.0;10.0;2.0;1\n");
    fclose(fp);

    assert(storage_load_text(&inv, corrupt) == INV_ERR_INVALID_FORMAT);
    /* Atomic load: original in-memory inventory must survive corruption */
    assert(inv.count == 1);
    assert(inventory_find_by_name(&inv, "Original") != NULL);

    remove(corrupt);
    inventory_free(&inv);
    printf("[PASS] TC12 - Tratamento de erros e carga atomica em texto (.txt)\n");
}

static void tc13_binary_storage_roundtrip(void) {
    const char *path = "/tmp/crud_in_c_test_roundtrip.bin";
    Inventory src;
    assert(inventory_init(&src, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&src, "Sensor Dental", 0.25, &id) == INV_OK);
    assert(inventory_register_purchase(&src, id, 4.0, 1200.0) == INV_OK);
    assert(inventory_register_sale(&src, id, 1.0, 1500.0) == INV_OK);

    assert(storage_save_binary(&src, path) == INV_OK);

    Inventory dst;
    assert(inventory_init(&dst, 2) == INV_OK);
    assert(storage_load_binary(&dst, path) == INV_OK);

    assert(dst.count == 1);
    assert(dst.next_id == src.next_id);
    const Product *p = inventory_find_by_id_const(&dst, id);
    assert(p != NULL);
    assert(strcmp(p->name, "Sensor Dental") == 0);
    assert(approx_equal(p->stock_qty, 3.0));
    assert(approx_equal(p->avg_cost, 1200.0));
    assert(approx_equal(p->sale_price, 1500.0));
    assert(approx_equal(p->total_revenue, 1500.0));

    /* Empty inventory round-trip must also succeed */
    Inventory empty_src, empty_dst;
    assert(inventory_init(&empty_src, 2) == INV_OK);
    assert(inventory_init(&empty_dst, 2) == INV_OK);
    assert(storage_save_binary(&empty_src, path) == INV_OK);
    assert(storage_load_binary(&empty_dst, path) == INV_OK);
    assert(empty_dst.count == 0);

    remove(path);
    inventory_free(&src);
    inventory_free(&dst);
    inventory_free(&empty_src);
    inventory_free(&empty_dst);
    printf("[PASS] TC13 - Persistencia binaria (.bin) com cabecalho e checksum\n");
}

static void tc14_binary_storage_corruption_and_checksum(void) {
    const char *missing = "/tmp/crud_in_c_does_not_exist_12345.bin";
    const char *path = "/tmp/crud_in_c_test_corrupt.bin";

    Inventory src;
    assert(inventory_init(&src, 4) == INV_OK);
    assert(inventory_create_product(&src, "Placa Controle", 0.20, NULL) == INV_OK);
    assert(storage_save_binary(&src, path) == INV_OK);

    /* Flip one byte near the end of the file to simulate disk corruption */
    FILE *fp = fopen(path, "r+b");
    assert(fp != NULL);
    assert(fseek(fp, -1, SEEK_END) == 0);
    int b = fgetc(fp);
    assert(b != EOF);
    assert(fseek(fp, -1, SEEK_END) == 0);
    fputc(b ^ 0xFF, fp);
    fclose(fp);

    Inventory dst;
    assert(inventory_init(&dst, 2) == INV_OK);
    assert(inventory_create_product(&dst, "Seguro", 0.20, NULL) == INV_OK);

    assert(storage_load_binary(&dst, missing) == INV_ERR_FILE_NOT_FOUND);
    assert(storage_load_binary(&dst, path) == INV_ERR_CHECKSUM);
    /* State preserved on failure */
    assert(dst.count == 1);
    assert(inventory_find_by_name(&dst, "Seguro") != NULL);

    /* Truncated file check */
    fp = fopen(path, "wb");
    assert(fp != NULL);
    fwrite("CRUDEV1", 1, 7, fp);
    fclose(fp);
    assert(storage_load_binary(&dst, path) == INV_ERR_INVALID_FORMAT);

    remove(path);
    inventory_free(&src);
    inventory_free(&dst);
    printf("[PASS] TC14 - Deteccao de corrupcao (checksum) e truncamento em .bin\n");
}

static void tc15_null_argument_defenses(void) {
    assert(inventory_init(NULL, 4) == INV_ERR_NULL_ARG);
    inventory_free(NULL);
    assert(inventory_seed_defaults(NULL) == INV_ERR_NULL_ARG);
    assert(inventory_create_product(NULL, "X", 0.2, NULL) == INV_ERR_NULL_ARG);
    assert(inventory_update_product(NULL, 1, "X", 0.2) == INV_ERR_NULL_ARG);
    assert(inventory_delete_product(NULL, 1) == INV_ERR_NULL_ARG);
    assert(inventory_register_purchase(NULL, 1, 1.0, 1.0) == INV_ERR_NULL_ARG);
    assert(inventory_register_sale(NULL, 1, 1.0, 1.0) == INV_ERR_NULL_ARG);
    assert(inventory_reset_movements(NULL) == INV_ERR_NULL_ARG);
    assert(storage_save_text(NULL, "/tmp/x.txt") == INV_ERR_NULL_ARG);
    assert(storage_load_text(NULL, "/tmp/x.txt") == INV_ERR_NULL_ARG);
    assert(storage_save_binary(NULL, "/tmp/x.bin") == INV_ERR_NULL_ARG);
    assert(storage_load_binary(NULL, "/tmp/x.bin") == INV_ERR_NULL_ARG);
    assert(inventory_compute_totals(NULL, NULL) == INV_ERR_NULL_ARG);
    printf("[PASS] TC15 - Contratos defensivos contra ponteiros NULL\n");
}

static void tc16_compute_totals_summary(void) {
    Inventory inv;
    InventoryTotals totals;
    assert(inventory_init(&inv, 4) == INV_OK);

    assert(inventory_compute_totals(&inv, NULL) == INV_ERR_NULL_ARG);
    assert(inventory_compute_totals(&inv, &totals) == INV_OK);
    assert(totals.product_count == 0);
    assert(approx_equal(totals.total_stock_qty, 0.0));
    assert(approx_equal(totals.total_stock_value, 0.0));
    assert(approx_equal(totals.total_revenue, 0.0));

    uint32_t id1 = 0, id2 = 0;
    assert(inventory_create_product(&inv, "Arroz", 0.20, &id1) == INV_OK);
    assert(inventory_create_product(&inv, "Cafe", 0.30, &id2) == INV_OK);
    assert(inventory_register_purchase(&inv, id1, 10.0, 5.0) == INV_OK);
    assert(inventory_register_purchase(&inv, id2, 4.0, 20.0) == INV_OK);
    assert(inventory_register_sale(&inv, id1, 2.0, 6.0) == INV_OK);

    /* Remaining stock: Arroz 8*5=40, Cafe 4*20=80 -> total_qty=12, total_val=120, rev=12 */
    assert(inventory_compute_totals(&inv, &totals) == INV_OK);
    assert(totals.product_count == 2);
    assert(approx_equal(totals.total_stock_qty, 12.0));
    assert(approx_equal(totals.total_stock_value, 120.0));
    assert(approx_equal(totals.total_revenue, 12.0));

    inventory_free(&inv);
    printf("[PASS] TC16 - Calculo agregado de totais financeiros (CLI/GUI)\n");
}

static void tc17_locale_independence_and_decimal_parsing(void) {
    const char *path = "/tmp/crud_in_c_test_locale.txt";
    double val = 0.0;

    /* Test decimal parsing under pt_BR.UTF-8 if installed on the system */
    const char *prev_loc = setlocale(LC_NUMERIC, NULL);
    char saved_loc[128];
    snprintf(saved_loc, sizeof(saved_loc), "%s", prev_loc != NULL ? prev_loc : "C");

    /* Try setting comma-decimal locale; test still validates all cases either way */
    (void)setlocale(LC_NUMERIC, "pt_BR.UTF-8");

    assert(inventory_parse_decimal("15,50", &val) && approx_equal(val, 15.50));
    assert(inventory_parse_decimal("15.50", &val) && approx_equal(val, 15.50));
    assert(inventory_parse_decimal("  42,25  ", &val) && approx_equal(val, 42.25));
    assert(inventory_parse_decimal("100", &val) && approx_equal(val, 100.0));
    assert(!inventory_parse_decimal("", &val));
    assert(!inventory_parse_decimal("   ", &val));
    assert(!inventory_parse_decimal("12,3,4", &val));
    assert(!inventory_parse_decimal("12.3,4", &val));
    assert(!inventory_parse_decimal("10abc", &val));
    assert(!inventory_parse_decimal("NaN", &val));
    assert(!inventory_parse_decimal("inf", &val));

    /* Save in pt_BR.UTF-8 locale, then load back in strict "C" locale */
    Inventory src;
    assert(inventory_init(&src, 4) == INV_OK);
    uint32_t id = 0;
    assert(inventory_create_product(&src, "Cafe Especial", 0.255, &id) == INV_OK);
    assert(inventory_register_purchase(&src, id, 12.5, 19.75) == INV_OK);
    assert(storage_save_text(&src, path) == INV_OK);

    setlocale(LC_NUMERIC, "C");
    Inventory dst;
    assert(inventory_init(&dst, 2) == INV_OK);
    assert(storage_load_text(&dst, path) == INV_OK);

    const Product *p = inventory_find_by_id_const(&dst, id);
    assert(p != NULL);
    assert(approx_equal(p->stock_qty, 12.5));
    assert(approx_equal(p->avg_cost, 19.75));
    assert(approx_equal(p->profit_margin, 0.255));

    setlocale(LC_NUMERIC, saved_loc);
    remove(path);
    inventory_free(&src);
    inventory_free(&dst);
    printf("[PASS] TC17 - Imunidade a LC_NUMERIC (pt_BR vs C) e parser decimal\n");
}

static void tc18_next_id_exhaustion_no_wraparound(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    Product max_rec;
    memset(&max_rec, 0, sizeof(max_rec));
    max_rec.id = UINT32_MAX;
    snprintf(max_rec.name, sizeof(max_rec.name), "UltimoID");
    max_rec.profit_margin = 0.20;
    max_rec.last_tx_type = TX_NONE;

    assert(inventory_append_record(&inv, &max_rec) == INV_OK);
    assert(inv.next_id == 0U);

    /* Creating another product must fail cleanly instead of wrapping to id=0 */
    assert(inventory_create_product(&inv, "OverflowID", 0.20, NULL) == INV_ERR_ID_EXHAUSTED);
    assert(inv.count == 1);

    inventory_free(&inv);
    printf("[PASS] TC18 - Protecao contra wrap-around de uint32_t next_id\n");
}

static void tc19_double_overflow_atomic_guards(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "Sensor", 0.20, &id) == INV_OK);
    assert(inventory_register_purchase(&inv, id, 10.0, 100.0) == INV_OK);

    /* Margin causing sale_price overflow must be rejected atomically */
    assert(inventory_update_product(&inv, id, "Sensor Novo", DBL_MAX) == INV_ERR_INVALID_VALUE);
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(strcmp(p->name, "Sensor") == 0);
    assert(approx_equal(p->profit_margin, 0.20));

    /* Sale causing revenue overflow must be rejected atomically */
    assert(inventory_register_sale(&inv, id, 10.0, DBL_MAX) == INV_ERR_INVALID_VALUE);
    assert(approx_equal(p->stock_qty, 10.0));
    assert(approx_equal(p->total_revenue, 0.0));

    inventory_free(&inv);
    printf("[PASS] TC19 - Protecao contra overflow double (INFINITY) com mutacao atomica\n");
}

static void tc20_ieee754_fractional_sale_precision(void) {
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id = 0;
    assert(inventory_create_product(&inv, "InsumoFracionado", 0.20, &id) == INV_OK);
    assert(inventory_register_purchase(&inv, id, 0.3, 10.0) == INV_OK);
    assert(inventory_register_sale(&inv, id, 0.1, 12.0) == INV_OK);

    /* Remaining stock is 0.3 - 0.1 = 0.19999999999999998; selling 0.2 must succeed */
    assert(inventory_register_sale(&inv, id, 0.2, 12.0) == INV_OK);
    const Product *p = inventory_find_by_id_const(&inv, id);
    assert(approx_equal(p->stock_qty, 0.0));
    assert(approx_equal(p->stock_value, 0.0));

    inventory_free(&inv);
    printf("[PASS] TC20 - Precisao IEEE-754 em vendas fracionarias (0.3 - 0.1 - 0.2)\n");
}

static void tc21_text_next_id_persistence_and_retrocompat(void) {
    const char *path = "/tmp/crud_in_c_test_nextid.txt";
    Inventory src;
    assert(inventory_init(&src, 4) == INV_OK);

    uint32_t id1 = 0, id2 = 0;
    assert(inventory_create_product(&src, "Item1", 0.20, &id1) == INV_OK);
    assert(inventory_create_product(&src, "Item2", 0.20, &id2) == INV_OK);
    assert(inventory_delete_product(&src, id2) == INV_OK);
    assert(src.next_id == 3U);

    assert(storage_save_text(&src, path) == INV_OK);

    Inventory dst;
    assert(inventory_init(&dst, 2) == INV_OK);
    assert(storage_load_text(&dst, path) == INV_OK);
    assert(dst.next_id == 3U);

    uint32_t id3 = 0;
    assert(inventory_create_product(&dst, "Item3", 0.20, &id3) == INV_OK);
    assert(id3 == 3U);

    /* Retrocompatibility: file without #NEXT_ID line must still load cleanly */
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fprintf(fp, "#CRUD_STOCK_TXT_V1\n");
    fprintf(fp, "id;name;stock_qty;avg_cost;stock_value;profit_margin;sale_price;total_revenue;last_tx_qty;last_tx_unit_price;last_tx_type\n");
    fprintf(fp, "5;Legado;2.0;10.0;20.0;0.2;12.0;0.0;2.0;10.0;1\n");
    fclose(fp);

    assert(storage_load_text(&dst, path) == INV_OK);
    assert(dst.count == 1);
    assert(dst.next_id == 6U);

    remove(path);
    inventory_free(&src);
    inventory_free(&dst);
    printf("[PASS] TC21 - Persistencia de next_id no .txt e retrocompatibilidade\n");
}

static void tc22_tx_type_labels_and_atomic_save_target(void) {
    assert(strcmp(inventory_tx_type_str(TX_NONE), "-") == 0);
    assert(strcmp(inventory_tx_type_str(TX_PURCHASE), "Compra") == 0);
    assert(strcmp(inventory_tx_type_str(TX_SALE), "Venda") == 0);
    assert(strcmp(inventory_tx_type_str(99), "-") == 0);

    /* Saving to an invalid directory must return INV_ERR_IO without leaving temp files */
    Inventory inv;
    assert(inventory_init(&inv, 2) == INV_OK);
    assert(storage_save_text(&inv, "/tmp/nonexistent_dir_crud_c/data.txt") == INV_ERR_IO);
    assert(storage_save_binary(&inv, "/tmp/nonexistent_dir_crud_c/data.bin") == INV_ERR_IO);

    inventory_free(&inv);
    printf("[PASS] TC22 - Labels de transacao e falha segura de gravacao atomica\n");
}

static void tc23_unified_autoload_priority_and_fallback(void) {
    const char *bin_path = "/tmp/crud_in_c_auto.bin";
    const char *txt_path = "/tmp/crud_in_c_auto.txt";
    char msg[256];

    remove(bin_path);
    remove(txt_path);

    /* 1. No files -> falls back to default 5 products */
    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);
    assert(storage_autoload_default(&inv, bin_path, txt_path, msg, sizeof(msg)) == INV_OK);
    assert(inv.count == 5);
    assert(strstr(msg, "Catalogo padrao") != NULL);

    /* 2. Only txt exists -> loads from txt */
    uint32_t id = 0;
    assert(inventory_create_product(&inv, "SomenteTxt", 0.25, &id) == INV_OK);
    assert(storage_save_text(&inv, txt_path) == INV_OK);
    inventory_free(&inv);

    assert(inventory_init(&inv, 4) == INV_OK);
    assert(storage_autoload_default(&inv, bin_path, txt_path, msg, sizeof(msg)) == INV_OK);
    assert(inventory_find_by_name(&inv, "SomenteTxt") != NULL);
    assert(strstr(msg, txt_path) != NULL);

    /* 3. Both bin and txt exist -> bin takes priority */
    assert(inventory_create_product(&inv, "PrioridadeBin", 0.30, &id) == INV_OK);
    assert(storage_save_binary(&inv, bin_path) == INV_OK);
    inventory_free(&inv);

    assert(inventory_init(&inv, 4) == INV_OK);
    assert(storage_autoload_default(&inv, bin_path, txt_path, msg, sizeof(msg)) == INV_OK);
    assert(inventory_find_by_name(&inv, "PrioridadeBin") != NULL);
    assert(strstr(msg, bin_path) != NULL);

    /* 4. Corrupt bin -> safe fallback to defaults with warning message */
    FILE *fp = fopen(bin_path, "wb");
    assert(fp != NULL);
    fwrite("CORRUPT", 1, 7, fp);
    fclose(fp);
    inventory_free(&inv);

    assert(inventory_init(&inv, 4) == INV_OK);
    assert(storage_autoload_default(&inv, bin_path, txt_path, msg, sizeof(msg)) == INV_OK);
    assert(inv.count == 5);
    assert(strstr(msg, "[Aviso]") != NULL);

    remove(bin_path);
    remove(txt_path);
    inventory_free(&inv);
    printf("[PASS] TC23 - Auto-load unificado (bin -> txt -> fallback padrao)\n");
}

static void tc24_reject_forged_zero_next_id(void) {
    const char *txt_path = "/tmp/crud_in_c_forged_nextid.txt";
    FILE *fp = fopen(txt_path, "w");
    assert(fp != NULL);
    fprintf(fp, "#CRUD_STOCK_TXT_V1\n");
    fprintf(fp, "#NEXT_ID=0\n");
    fprintf(fp, "id;name;stock_qty;avg_cost;stock_value;profit_margin;sale_price;total_revenue;last_tx_qty;last_tx_unit_price;last_tx_type\n");
    fprintf(fp, "1;ItemNormal;1.0;5.0;5.0;0.2;6.0;0.0;1.0;5.0;1\n");
    fclose(fp);

    Inventory inv;
    assert(inventory_init(&inv, 4) == INV_OK);
    assert(storage_load_text(&inv, txt_path) == INV_ERR_INVALID_FORMAT);

    /* Non-numeric prefix like "+1" in ID column must also be rejected */
    fp = fopen(txt_path, "w");
    assert(fp != NULL);
    fprintf(fp, "#CRUD_STOCK_TXT_V1\n");
    fprintf(fp, "id;name;stock_qty;avg_cost;stock_value;profit_margin;sale_price;total_revenue;last_tx_qty;last_tx_unit_price;last_tx_type\n");
    fprintf(fp, "+1;ItemSinal;1.0;5.0;5.0;0.2;6.0;0.0;1.0;5.0;1\n");
    fclose(fp);
    assert(storage_load_text(&inv, txt_path) == INV_ERR_INVALID_FORMAT);

    remove(txt_path);
    inventory_free(&inv);
    printf("[PASS] TC24 - Rejeicao de #NEXT_ID=0 forjado e tokens numericos malformados\n");
}

static void tc25_strict_decimal_parser_rejects_hex_and_scientific(void) {
    double val = 0.0;
    assert(!inventory_parse_decimal("0x10", &val));
    assert(!inventory_parse_decimal("0x1.8p3", &val));
    assert(!inventory_parse_decimal("1e5", &val));
    assert(!inventory_parse_decimal("1E-2", &val));
    assert(!inventory_parse_decimal(".", &val));
    assert(!inventory_parse_decimal(",", &val));
    assert(!inventory_parse_decimal("+", &val));
    assert(!inventory_parse_decimal("-", &val));
    assert(!inventory_parse_decimal("+.", &val));
    assert(inventory_parse_decimal(".5", &val) && approx_equal(val, 0.5));
    assert(inventory_parse_decimal(",75", &val) && approx_equal(val, 0.75));
    assert(inventory_parse_decimal("-10,25", &val) && approx_equal(val, -10.25));
    printf("[PASS] TC25 - Parser decimal estrito (bloqueia hex floats e notacao cientifica)\n");
}

static void tc26_compute_totals_overflow_guard(void) {
    Inventory inv;
    InventoryTotals totals;
    assert(inventory_init(&inv, 4) == INV_OK);

    uint32_t id1 = 0, id2 = 0;
    assert(inventory_create_product(&inv, "A", 0.0, &id1) == INV_OK);
    assert(inventory_create_product(&inv, "B", 0.0, &id2) == INV_OK);
    assert(inventory_register_purchase(&inv, id1, 1.0, DBL_MAX * 0.75) == INV_OK);
    assert(inventory_register_purchase(&inv, id2, 1.0, DBL_MAX * 0.75) == INV_OK);

    assert(inventory_compute_totals(&inv, &totals) == INV_ERR_INVALID_VALUE);

    inventory_free(&inv);
    printf("[PASS] TC26 - Protecao contra overflow em inventory_compute_totals\n");
}

int main(void) {
    printf("=== Executando Suite de Verificacao e Validacao (V&V) ===\n");
    tc01_init_and_seed_defaults();
    tc02_create_dynamic_growth_and_duplicates();
    tc03_validate_names_and_margins();
    tc04_find_and_update_product();
    tc05_delete_product_and_compaction();
    tc06_purchase_weighted_average_cost();
    tc07_purchase_invalid_and_zero_division_guard();
    tc08_sale_and_revenue_calculation();
    tc09_sale_blocks_insufficient_stock();
    tc10_reset_movements();
    tc11_text_storage_roundtrip();
    tc12_text_storage_error_handling_and_atomicity();
    tc13_binary_storage_roundtrip();
    tc14_binary_storage_corruption_and_checksum();
    tc15_null_argument_defenses();
    tc16_compute_totals_summary();
    tc17_locale_independence_and_decimal_parsing();
    tc18_next_id_exhaustion_no_wraparound();
    tc19_double_overflow_atomic_guards();
    tc20_ieee754_fractional_sale_precision();
    tc21_text_next_id_persistence_and_retrocompat();
    tc22_tx_type_labels_and_atomic_save_target();
    tc23_unified_autoload_priority_and_fallback();
    tc24_reject_forged_zero_next_id();
    tc25_strict_decimal_parser_rejects_hex_and_scientific();
    tc26_compute_totals_overflow_guard();
    printf("=== Todos os 26 casos de teste passaram com sucesso! ===\n");
    return EXIT_SUCCESS;
}
