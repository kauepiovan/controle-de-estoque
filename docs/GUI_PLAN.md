# Plano de Implementação — Interface Gráfica (GUI) Leve em GTK 4 (ISO C11)

## 1. Objetivo e Contexto Arquitetural

Adicionar uma **interface gráfica desktop (GUI) leve e simples** ao projeto `crud-in-c` como uma **segunda forma de visualização e operação**, mantendo intacta a interface de terminal (TUI/CLI) atual (`bin/crud_estoque`).

A arquitetura modular do projeto separa a camada de domínio e persistência (`src/inventory.c` + `src/storage.c`) da camada de apresentação (`src/cli.c`). Com isso, a GUI nativa em **GTK 4 (ISO C11 puro)** reutiliza **100% das regras de negócio, validações e persistência dupla (`.txt` e `.bin` com checksum FNV-1a)**, gerando um segundo executável independente (`bin/crud_estoque_gui`) sem impor dependências gráficas ao build padrão da TUI nem à suíte automatizada de Verificação e Validação (V&V).

---

## 2. Decisões Definidas

1. **Toolkit:** **GTK 4 em C puro** (`gtk4-devel`, nativo em Wayland/Linux, APIs modernas >= GTK 4.12 sem widgets depreciados como `GtkDialog`/`GtkFileChooserDialog`/`GtkMessageDialog`).
2. **Carga Automática na Inicialização da GUI:** ao abrir `crud_estoque_gui`, o sistema verifica automaticamente a pasta atual na seguinte ordem de prioridade:
   - Se `produtos.bin` existir e for íntegro (checksum válido), carrega automaticamente dele;
   - Senão, se `produtos.txt` existir e for válido, carrega automaticamente dele;
   - Caso contrário, inicializa o catálogo padrão (5 produtos iniciais) via `inventory_seed_defaults()`.
   - A barra de status informa explicitamente a origem dos dados carregados (ou alertas caso um arquivo existente esteja corrompido).
3. **Interoperabilidade Total GUI ↔ TUI:** os arquivos `produtos.txt` e `produtos.bin` são 100% compatíveis entre `bin/crud_estoque` e `bin/crud_estoque_gui`.
4. **Build Desacoplado:** `make`, `make test` e `make analyze` permanecem sem nenhuma dependência de GTK; `make gui` e `make run-gui` compilam e executam a versão gráfica via `pkg-config gtk4`.

---

## 3. Arquitetura de Camadas

```mermaid
flowchart TD
    subgraph Core["Camada de Dominio e Persistencia (ISO C11 - Zero deps GUI)"]
        INV["inventory.h / inventory.c\n(CRUD, Preco Medio, Totais, Validacoes)"]
        STR["storage.h / storage.c\n(Texto .txt, Binario .bin + FNV-1a)"]
    end

    subgraph Frontends["Interfaces de Usuario (Binarios Independentes)"]
        CLI["cli.h / cli.c + main.c\n-> bin/crud_estoque (TUI/CLI)"]
        GUI["gui.h / gui.c + main_gui.c\n-> bin/crud_estoque_gui (GTK 4)"]
    end

    subgraph VV["Verificacao e Validacao"]
        TST["tests/test_inventory.c\n-> bin/test_inventory"]
    end

    CLI --> INV
    CLI --> STR
    GUI --> INV
    GUI --> STR
    TST --> INV
    TST --> STR
```

---

## 4. Layout da Interface Gráfica

```text
+----------------------------------------------------------------------------------+
| Sistema CRUD e Controle de Estoque (GTK 4 / ISO C11)                      [_][X] |
+----------------------------------------------------------------------------------+
| [ + Novo ] [ Editar ] [ Remover ] | [ Compra ] [ Venda ] [ Zerar ] | [Arquivo v] |
| Buscar: [____________________________]                                           |
+----------------------------------------------------------------------------------+
| ID | Produto         | Estoque | Pr. Medio | Vl. Estoque | Margem | Pr. Venda |  |
|----------------------------------------------------------------------------------|
|  1 | arroz           |   10.00 |   R$ 6.50 |    R$ 65.00 |  20.0% |   R$ 7.80 |  |
|  2 | farinha         |    0.00 |   R$ 0.00 |     R$ 0.00 |  20.0% |   R$ 0.00 |  |
|  6 | Cafe            |    6.00 |  R$ 15.50 |    R$ 93.00 |  30.0% |  R$ 20.15 |  |
+----------------------------------------------------------------------------------+
| Produtos: 6  |  Total em Estoque: R$ 158.00  |  Faturamento: R$ 80.60            |
| Status: [OK] Dados carregados automaticamente de produtos.bin.                   |
+----------------------------------------------------------------------------------+
```

---

## 5. Arquivos e Alterações Planejadas

| Ação | Arquivo | Responsabilidade |
| :--- | :--- | :--- |
| `[MODIFY]` | `include/inventory.h` | Adicionar `InventoryTotals` e `inventory_compute_totals()`. |
| `[MODIFY]` | `src/inventory.c` | Implementar `inventory_compute_totals()` reutilizável por CLI e GUI. |
| `[MODIFY]` | `src/cli.c` | Reutilizar `inventory_compute_totals()` na exibição tabular. |
| `[NEW]` | `include/gui.h` | Interface pública `gui_run(Inventory *inv, const char *startup_msg, int argc, char **argv)`. |
| `[NEW]` | `src/gui.c` | Janela principal GTK 4 (`GtkListBox` + busca + barra de ações + diálogos modais `GtkWindow` + `GtkAlertDialog` + `GtkFileDialog` para `.txt`/`.bin`). |
| `[NEW]` | `src/main_gui.c` | Entrypoint da GUI com carga automática (`produtos.bin` → `produtos.txt` → seed padrão). |
| `[MODIFY]` | `Makefile` | Novos alvos `check-gui-deps`, `gui` e `run-gui` usando `pkg-config gtk4`. |
| `[MODIFY]` | `tests/test_inventory.c` | Novo caso de teste `TC16` cobrindo `inventory_compute_totals()`. |
| `[MODIFY]` | `README.md` | Documentação da arquitetura dual TUI + GUI e instruções de compilação/uso. |

---

## 6. Estratégia de Verificação

### Testes Automatizados
```bash
make clean && make && make test && make analyze
```
- Garantir **0 warnings**, **16/16 casos de teste passando (`TC01`–`TC16`)** e **0 alertas no `-fanalyzer`**.

### Compilação e Verificação Manual da GUI (Fedora / Wayland)
```bash
# Instalar headers GTK 4 (uma única vez)
sudo dnf install gtk4-devel

# Compilar e executar a GUI
make gui
make run-gui
```
- **Checklist manual:** abertura na sessão Wayland, carga automática de `produtos.bin`/`produtos.txt` (ou catálogo padrão), CRUD completo com busca em tempo real, compra com preço médio ponderado, bloqueio de venda sem saldo, diálogos de confirmação (`GtkAlertDialog`), salvar/abrir `.txt` e `.bin` via `GtkFileDialog` e interoperabilidade dos arquivos gerados com a TUI (`make run`).
