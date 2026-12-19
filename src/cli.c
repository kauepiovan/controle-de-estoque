#include "cli.h"
#include "storage.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void discard_remaining_line(void) {
    int ch = 0;
    while ((ch = getchar()) != '\n' && ch != EOF) {
        /* Drain unread characters safely without UB from fflush(stdin) */
    }
}

static void trim_in_place(char *str) {
    if (str == NULL) {
        return;
    }

    char *start = str;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }

    size_t len = strlen(start);
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        len--;
    }

    if (start != str && len > 0) {
        memmove(str, start, len);
    }
    str[len] = '\0';
}

static int read_line(const char *prompt, char *buffer, size_t size) {
    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }

    if (fgets(buffer, (int)size, stdin) == NULL) {
        return 0;
    }

    size_t len = strlen(buffer);
    if (len > 0 && buffer[len - 1] == '\n') {
        buffer[len - 1] = '\0';
        if (len > 1 && buffer[len - 2] == '\r') {
            buffer[len - 2] = '\0';
        }
    } else if (!feof(stdin)) {
        discard_remaining_line();
    }

    return 1;
}

static int read_int(const char *prompt, int *out_value) {
    char buf[64];
    if (!read_line(prompt, buf, sizeof(buf))) {
        return 0;
    }

    trim_in_place(buf);
    if (buf[0] == '\0') {
        return -1;
    }

    errno = 0;
    char *end = NULL;
    long val = strtol(buf, &end, 10);
    if (errno != 0 || end == buf || *end != '\0' || val < INT_MIN || val > INT_MAX) {
        return -1;
    }

    *out_value = (int)val;
    return 1;
}

static int read_u32(const char *prompt, uint32_t *out_value) {
    char buf[64];
    if (!read_line(prompt, buf, sizeof(buf))) {
        return 0;
    }

    trim_in_place(buf);
    if (!isdigit((unsigned char)buf[0])) {
        return -1;
    }

    errno = 0;
    char *end = NULL;
    unsigned long val = strtoul(buf, &end, 10);
    if (errno != 0 || end == buf || *end != '\0' || val > UINT32_MAX) {
        return -1;
    }

    *out_value = (uint32_t)val;
    return 1;
}

static int read_double(const char *prompt, double *out_value) {
    char buf[64];
    if (!read_line(prompt, buf, sizeof(buf))) {
        return 0;
    }

    return inventory_parse_decimal(buf, out_value) ? 1 : -1;
}

static void print_inventory_table(const Inventory *inv) {
    if (inv->count == 0) {
        printf("\n[Info] Nenhum produto cadastrado no momento.\n");
        return;
    }

    printf("\n+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+\n");
    printf("| ID | Produto            |  Estoque | Pr. Medio | Vl. Estoque| Margem | Pr. Venda | Faturado   | Ult. Op |\n");
    printf("+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+\n");

    for (size_t i = 0; i < inv->count; i++) {
        const Product *p = &inv->items[i];

        printf(
            "| %2u | %-18.18s | %8.2f | %9.2f | %10.2f | %5.1f%% | %9.2f | %10.2f | %-7s |\n",
            p->id,
            p->name,
            p->stock_qty,
            p->avg_cost,
            p->stock_value,
            p->profit_margin * 100.0,
            p->sale_price,
            p->total_revenue,
            inventory_tx_type_str(p->last_tx_type)
        );
    }

    printf("+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+\n");

    InventoryTotals totals;
    if (inventory_compute_totals(inv, &totals) == INV_OK) {
        printf(
            "Resumo: %zu produto(s) | Valor total em estoque: R$ %.2f | Faturamento acumulado: R$ %.2f\n",
            totals.product_count,
            totals.total_stock_value,
            totals.total_revenue
        );
    } else {
        printf("[Aviso] Resumo financeiro indisponivel (overflow numerico).\n");
    }
}

static Product *prompt_find_product(Inventory *inv) {
    char query[PRODUCT_NAME_MAX + 32];
    if (!read_line("Informe o ID ou nome do produto: ", query, sizeof(query))) {
        return NULL;
    }

    trim_in_place(query);
    if (query[0] == '\0') {
        return NULL;
    }

    /* Try parsing as numeric ID first */
    if (isdigit((unsigned char)query[0])) {
        errno = 0;
        char *end = NULL;
        unsigned long id_val = strtoul(query, &end, 10);
        if (errno == 0 && end != query && *end == '\0' && id_val > 0 && id_val <= UINT32_MAX) {
            Product *by_id = inventory_find_by_id(inv, (uint32_t)id_val);
            if (by_id != NULL) {
                return by_id;
            }
        }
    }

    return inventory_find_by_name(inv, query);
}

static void handle_create_product(Inventory *inv) {
    char name[PRODUCT_NAME_MAX + 32];
    char margin_buf[32];
    double margin_percent = DEFAULT_PROFIT_MARGIN * 100.0;

    if (!read_line("Nome do novo produto: ", name, sizeof(name))) {
        return;
    }

    if (!read_line("Margem de lucro em % [Enter para 20%]: ", margin_buf, sizeof(margin_buf))) {
        return;
    }

    trim_in_place(margin_buf);
    if (margin_buf[0] != '\0') {
        double parsed = 0.0;
        if (!inventory_parse_decimal(margin_buf, &parsed) || parsed < 0.0) {
            printf("[Erro] Margem invalida.\n");
            return;
        }
        margin_percent = parsed;
    }

    uint32_t created_id = 0;
    InventoryStatus st = inventory_create_product(inv, name, margin_percent / 100.0, &created_id);
    if (st == INV_OK) {
        printf("[OK] Produto cadastrado com ID %u.\n", created_id);
    } else {
        printf("[Erro] %s.\n", inventory_status_str(st));
    }
}

static void handle_search_product(Inventory *inv) {
    Product *p = prompt_find_product(inv);
    if (p == NULL) {
        printf("[Erro] Produto nao encontrado.\n");
        return;
    }

    printf("\n--- Detalhes do Produto #%u ---\n", p->id);
    printf("Nome:               %s\n", p->name);
    printf("Quantidade estoque: %.2f\n", p->stock_qty);
    printf("Preco medio:        R$ %.2f\n", p->avg_cost);
    printf("Valor em estoque:   R$ %.2f\n", p->stock_value);
    printf("Margem de lucro:    %.1f%%\n", p->profit_margin * 100.0);
    printf("Preco de venda:     R$ %.2f\n", p->sale_price);
    printf("Total faturado:     R$ %.2f\n", p->total_revenue);
    printf("Ultima operacao:    %s (qtd: %.2f, unit: R$ %.2f)\n",
           inventory_tx_type_str(p->last_tx_type), p->last_tx_qty, p->last_tx_unit_price);
}

static void handle_update_product(Inventory *inv) {
    uint32_t id = 0;
    int res = read_u32("ID do produto a atualizar: ", &id);
    if (res <= 0) {
        printf("[Erro] ID invalido.\n");
        return;
    }

    Product *p = inventory_find_by_id(inv, id);
    if (p == NULL) {
        printf("[Erro] Produto nao encontrado.\n");
        return;
    }

    char new_name[PRODUCT_NAME_MAX + 32];
    printf("Nome atual: %s\n", p->name);
    if (!read_line("Novo nome [Enter para manter]: ", new_name, sizeof(new_name))) {
        return;
    }
    trim_in_place(new_name);
    const char *final_name = (new_name[0] != '\0') ? new_name : p->name;

    char margin_buf[32];
    double final_margin = p->profit_margin;
    printf("Margem atual: %.1f%%\n", p->profit_margin * 100.0);
    if (!read_line("Nova margem em %% [Enter para manter]: ", margin_buf, sizeof(margin_buf))) {
        return;
    }
    trim_in_place(margin_buf);
    if (margin_buf[0] != '\0') {
        double parsed = 0.0;
        if (!inventory_parse_decimal(margin_buf, &parsed) || parsed < 0.0) {
            printf("[Erro] Margem invalida.\n");
            return;
        }
        final_margin = parsed / 100.0;
    }

    InventoryStatus st = inventory_update_product(inv, id, final_name, final_margin);
    if (st == INV_OK) {
        printf("[OK] Produto #%u atualizado com sucesso.\n", id);
    } else {
        printf("[Erro] %s.\n", inventory_status_str(st));
    }
}

static void handle_delete_product(Inventory *inv) {
    uint32_t id = 0;
    int res = read_u32("ID do produto a remover: ", &id);
    if (res <= 0) {
        printf("[Erro] ID invalido.\n");
        return;
    }

    InventoryStatus st = inventory_delete_product(inv, id);
    if (st == INV_OK) {
        printf("[OK] Produto #%u removido com sucesso.\n", id);
    } else {
        printf("[Erro] %s.\n", inventory_status_str(st));
    }
}

static void handle_purchase(Inventory *inv) {
    Product *p = prompt_find_product(inv);
    if (p == NULL) {
        printf("[Erro] Produto nao encontrado.\n");
        return;
    }

    double qty = 0.0;
    double unit_cost = 0.0;
    if (read_double("Quantidade comprada: ", &qty) <= 0 ||
        read_double("Preco unitario de compra (R$): ", &unit_cost) <= 0) {
        printf("[Erro] Entrada numerica invalida.\n");
        return;
    }

    InventoryStatus st = inventory_register_purchase(inv, p->id, qty, unit_cost);
    if (st == INV_OK) {
        printf("[OK] Compra registrada para '%s'.\n", p->name);
        printf("     Novo estoque: %.2f | Preco medio: R$ %.2f | Preco venda: R$ %.2f\n",
               p->stock_qty, p->avg_cost, p->sale_price);
    } else {
        printf("[Erro] %s.\n", inventory_status_str(st));
    }
}

static void handle_sale(Inventory *inv) {
    Product *p = prompt_find_product(inv);
    if (p == NULL) {
        printf("[Erro] Produto nao encontrado.\n");
        return;
    }

    printf("Produto '%s' | Estoque disponivel: %.2f | Preco venda sugerido: R$ %.2f\n",
           p->name, p->stock_qty, p->sale_price);

    double qty = 0.0;
    if (read_double("Quantidade vendida: ", &qty) <= 0) {
        printf("[Erro] Quantidade invalida.\n");
        return;
    }

    char price_buf[64];
    double unit_price = p->sale_price;
    if (!read_line("Preco unitario de venda [Enter para usar preco sugerido]: ",
                   price_buf, sizeof(price_buf))) {
        return;
    }

    trim_in_place(price_buf);
    if (price_buf[0] != '\0') {
        double parsed = 0.0;
        if (!inventory_parse_decimal(price_buf, &parsed)) {
            printf("[Erro] Preco invalido.\n");
            return;
        }
        unit_price = parsed;
    }

    InventoryStatus st = inventory_register_sale(inv, p->id, qty, unit_price);
    if (st == INV_OK) {
        printf("[OK] Venda registrada para '%s'.\n", p->name);
        printf("     Novo estoque: %.2f | Faturamento acumulado: R$ %.2f\n",
               p->stock_qty, p->total_revenue);
    } else {
        printf("[Erro] %s.\n", inventory_status_str(st));
    }
}

static void print_menu(void) {
    printf("\n==================================================\n");
    printf("   SISTEMA CRUD E CONTROLE DE ESTOQUE (ISO C11)\n");
    printf("==================================================\n");
    printf("  1  - Listar produtos e resumo financeiro\n");
    printf("  2  - Cadastrar novo produto (Create)\n");
    printf("  3  - Consultar produto por ID ou nome (Read)\n");
    printf("  4  - Atualizar nome/margem do produto (Update)\n");
    printf("  5  - Remover produto (Delete)\n");
    printf("  6  - Registrar compra (atualiza preco medio)\n");
    printf("  7  - Registrar venda (valida saldo e faturamento)\n");
    printf("  8  - Zerar movimentacoes de estoque\n");
    printf("  9  - Salvar em arquivo texto (%s)\n", DEFAULT_TXT_PATH);
    printf(" 10  - Carregar de arquivo texto (%s)\n", DEFAULT_TXT_PATH);
    printf(" 11  - Salvar em arquivo binario (%s)\n", DEFAULT_BIN_PATH);
    printf(" 12  - Carregar de arquivo binario (%s)\n", DEFAULT_BIN_PATH);
    printf("  0  - Sair\n");
    printf("==================================================\n");
}

void cli_run(Inventory *inv) {
    if (inv == NULL) {
        return;
    }

    int running = 1;
    while (running) {
        print_menu();

        int option = -1;
        int status = read_int("Escolha uma opcao: ", &option);
        if (status == 0) {
            printf("\n[Info] Fim da entrada detectado. Encerrando...\n");
            break;
        }
        if (status < 0) {
            printf("[Erro] Digite apenas um numero valido do menu.\n");
            continue;
        }

        switch (option) {
            case 1:
                print_inventory_table(inv);
                break;
            case 2:
                handle_create_product(inv);
                break;
            case 3:
                handle_search_product(inv);
                break;
            case 4:
                handle_update_product(inv);
                break;
            case 5:
                handle_delete_product(inv);
                break;
            case 6:
                handle_purchase(inv);
                break;
            case 7:
                handle_sale(inv);
                break;
            case 8: {
                InventoryStatus st = inventory_reset_movements(inv);
                printf("[%s] %s.\n", st == INV_OK ? "OK" : "Erro", inventory_status_str(st));
                break;
            }
            case 9: {
                InventoryStatus st = storage_save_text(inv, DEFAULT_TXT_PATH);
                printf("[%s] %s (%s).\n",
                       st == INV_OK ? "OK" : "Erro",
                       inventory_status_str(st),
                       DEFAULT_TXT_PATH);
                break;
            }
            case 10: {
                InventoryStatus st = storage_load_text(inv, DEFAULT_TXT_PATH);
                printf("[%s] %s (%s).\n",
                       st == INV_OK ? "OK" : "Erro",
                       inventory_status_str(st),
                       DEFAULT_TXT_PATH);
                break;
            }
            case 11: {
                InventoryStatus st = storage_save_binary(inv, DEFAULT_BIN_PATH);
                printf("[%s] %s (%s).\n",
                       st == INV_OK ? "OK" : "Erro",
                       inventory_status_str(st),
                       DEFAULT_BIN_PATH);
                break;
            }
            case 12: {
                InventoryStatus st = storage_load_binary(inv, DEFAULT_BIN_PATH);
                printf("[%s] %s (%s).\n",
                       st == INV_OK ? "OK" : "Erro",
                       inventory_status_str(st),
                       DEFAULT_BIN_PATH);
                break;
            }
            case 0:
                running = 0;
                printf("Encerrando o sistema. Ate logo!\n");
                break;
            default:
                printf("[Erro] Opcao invalida.\n");
                break;
        }
    }
}
