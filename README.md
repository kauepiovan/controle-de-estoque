# Sistema CRUD e Controle de Estoque em C (ISO C11)

Aplicação em **C padrão (ISO C11)** com **duas interfaces independentes** — terminal (**TUI/CLI**) e interface gráfica desktop leve (**GUI em GTK 4**) — para gestão de produtos (CRUD completo), movimentação de estoque com cálculo de preço médio ponderado, margem de lucro, apuração de faturamento e **persistência dupla em arquivos** (texto estruturado `.txt` e binário `.bin` com verificação de integridade).

> **Contexto de Engenharia:** Este repositório documenta a evolução completa de um projeto acadêmico legado ([`legacy/codigo_original.c`](legacy/codigo_original.c)) para uma arquitetura modular em C11 orientada a **segurança de memória**, **portabilidade Linux**, **análise estática** e **Verificação e Validação (V&V)** automatizada.

---

## Demonstração Visual

### Interface Gráfica Desktop (GTK 4 / ISO C11)

<p align="center">
  <img src="docs/assets/demo-gui.gif" alt="Demonstração da interface gráfica GTK 4: cadastro, compra, validação de saldo insuficiente, venda e salvamento binário" width="880" />
</p>

<p align="center">
  <sub>Fluxo completo na GUI GTK 4 (<code>make run-gui</code>): cadastro de produto, compra com cálculo de preço médio ponderado, bloqueio inline de estoque insuficiente, venda válida e salvamento atômico em <code>produtos.bin</code>.</sub>
</p>

| Visão Principal e Resumo Financeiro | Validação de Domínio Inline no Modal |
| :---: | :---: |
| ![Tela principal da GUI GTK 4](docs/assets/gui-main.png) | ![Validação de estoque insuficiente no modal de venda](docs/assets/gui-validation.png) |

### Interface de Terminal (TUI/CLI) e Suíte de Testes (V&V)

<p align="center">
  <img src="docs/assets/demo-tui.gif" alt="Demonstração da suíte V&V (26 testes), análise estática GCC e TUI interativa" width="880" />
</p>

<p align="center">
  <sub>Execução real da suíte V&V (<code>make test</code>), análise estática (<code>-fanalyzer</code>) e fluxo CRUD/estoque na TUI (<code>make run</code>) compartilhando o mesmo core C11.</sub>
</p>

---

## Destaques Técnicos

- **ISO C11 estrito e portável (Linux):** compila com **zero alertas** sob `-std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -Wstrict-prototypes -Wnull-dereference`.
- **Segurança de Memória e Gerenciamento Dinâmico:** vetor dinâmico com `calloc`/`realloc`/`free`, proteção contra *overflow* de tamanho/ID/`double`, layout de struct sem *padding* travado por `_Static_assert` e eliminação total de funções inseguras (`strcpy`, `scanf("%s")`, `fflush(stdin)`, `system()`).
- **Persistência Dupla Atômica e Imune a Locale:**
  - **Texto (`.txt`):** formato estruturado versionado (`#CRUD_STOCK_TXT_V1` + `#NEXT_ID`), independente de `LC_NUMERIC` (`pt_BR.UTF-8` vs `C`), parsing estrito e detecção de linhas truncadas ou corrompidas.
  - **Binário (`.bin`):** cabeçalho com *magic number*, versão de schema, contagem de registros e **checksum FNV-1a 32-bit** para detecção de corrupção em disco.
  - **Escrita e Carga Atômicas:** gravações usam arquivo temporário + `rename()`, e falhas de leitura preservam integralmente o estado anterior em memória.
- **Arquitetura Dual (TUI/CLI + GUI GTK 4):** a camada de domínio e persistência (`inventory.c` + `storage.c`) é 100% desacoplada da apresentação, atendendo simultaneamente o executável de terminal (`bin/crud_estoque`, zero dependências externas) e a interface gráfica nativa Linux/Wayland em **GTK 4** (`bin/crud_estoque_gui`), ambos com **auto-load unificado** (`produtos.bin` → `produtos.txt` → catálogo padrão).
- **Verificação e Validação (V&V):** suíte automatizada com **26 casos de teste** ([`tests/test_inventory.c`](tests/test_inventory.c)) cobrindo CRUD, regras financeiras, totalizadores, precisão IEEE-754, imunidade a locale, proteção contra *overflow* de ID/`double`, corrupção de arquivos e contratos `NULL`, além de análise estática via **GCC Static Analyzer (`-fanalyzer`)** para Core, TUI e GUI (`make analyze` e `make analyze-gui`).

---

## Evolução: Código Acadêmico vs. Versão Refatorada

O diagnóstico completo com todas as falhas corrigidas e a matriz de rastreabilidade de testes está documentado em [`docs/REFACTORING.md`](docs/REFACTORING.md).

| Dimensão | Código Legado (`legacy/codigo_original.c`) | Versão Refatorada (`src/`, `include/`) |
| :--- | :--- | :--- |
| **Padrão da Linguagem** | Híbrido C/C++ (falha no `gcc -std=c11`) | ISO C11 puro, compilação estrita com `-Werror` |
| **Segurança de Memória** | *Stack buffer overflow* em `fread(&estprod)`, *out-of-bounds* em `i <= 5`, `strcpy` sem limite, `fclose(NULL)` | Validação rigorosa de ponteiros, limites de buffer, `snprintf`, `memmove` e 0 alertas no `-fanalyzer` |
| **Modelo de Dados** | Matriz fixa `float[5][8]` com índices mágicos e 5 itens fixos | `struct Product` e `Inventory` com alocação dinâmica e CRUD completo |
| **Regras de Negócio** | Divisão por zero no preço médio, estoque negativo permitido, `== !0.0` incorreto | Validações explícitas via `InventoryStatus`, bloqueio de saldo negativo e precisão em `double` |
| **Persistência** | Sem checagem de `fopen`/EOF, risco de loop infinito no `.txt` e corrupção no `.bin` | Cabeçalho versionado, checksum FNV-1a no `.bin`, validação de EOF e carga atômica |
| **Portabilidade** | `fflush(stdin)` (UB), `system("cls")`, `system("pause")`, encoding quebrado | 100% portável em Linux, leitura segura via `fgets`, UTF-8 limpo |
| **Testabilidade (V&V)** | Tudo acoplado no `main()`, sem testes | Domínio desacoplado da CLI + 15 casos de teste automatizados |

---

## Arquitetura do Projeto

A lógica de negócio e a camada de persistência são completamente desacopladas das interfaces de usuário (`cli.c` e `gui.c`), permitindo que os testes automatizados validem as regras diretamente e que TUI e GUI compartilhem exatamente os mesmos dados.

```mermaid
flowchart LR
    subgraph Frontends["Interfaces Independentes"]
        CLI["TUI / CLI (src/cli.c + main.c) -> bin/crud_estoque"]
        GUI["GUI GTK 4 (src/gui.c + main_gui.c) -> bin/crud_estoque_gui"]
    end

    subgraph Core["Camada de Dominio e Persistencia (ISO C11)"]
        INV["Dominio e CRUD (inventory.h / inventory.c)"]
        STR["Persistencia Atomica (storage.h / storage.c)"]
    end

    subgraph Storage["Arquivos Interoperaveis"]
        BIN["produtos.bin (Header + FNV-1a)"]
        TXT["produtos.txt (Texto V1 + NEXT_ID)"]
    end

    subgraph VV["Verificacao e Validacao"]
        TST["Suite V&V (tests/test_inventory.c - 26 TCs)"]
        ANA["GCC Static Analyzer (-fanalyzer)"]
    end

    CLI --> INV
    CLI --> STR
    GUI --> INV
    GUI --> STR
    STR --> BIN
    STR --> TXT
    TST --> INV
    TST --> STR
    ANA -.-> Core
    ANA -.-> Frontends
```

```text
.
├── include/
│   ├── inventory.h        # Modelos (Product, Inventory, InventoryTotals), enum InventoryStatus e API de domínio
│   ├── storage.h          # Contratos de persistência texto (.txt) e binária (.bin)
│   ├── cli.h              # Interface de linha de comando (TUI/CLI)
│   └── gui.h              # Interface gráfica desktop em GTK 4
├── src/
│   ├── inventory.c        # CRUD dinâmico, cálculo de preço médio ponderado, totais e validações
│   ├── storage.c          # Serialização/desserialização segura, checksum FNV-1a e carga atômica
│   ├── cli.c              # Menu interativo, leitura sanitizada e formatação tabular
│   ├── main.c             # Ponto de entrada da aplicação TUI/CLI
│   ├── gui.c              # Janela GTK 4 (tabela, busca, modais, diálogos nativos de arquivo)
│   └── main_gui.c         # Ponto de entrada da GUI com carga automática de produtos.bin/.txt
├── tests/
│   └── test_inventory.c   # Suíte V&V (TC01 a TC26)
├── docs/
│   ├── assets/            # GIFs e capturas demonstrativas para o README
│   ├── REFACTORING.md     # Relatório detalhado de análise de falhas e matriz de testes
│   └── GUI_PLAN.md        # Plano arquitetural da interface gráfica GTK 4
├── legacy/
│   └── codigo_original.c  # Código acadêmico original preservado para comparação
└── Makefile               # Automação de build (TUI e GUI), testes, análise estática e sanitizers
```

---

## Funcionalidades

### Operações CRUD
- **Create:** cadastro de novos produtos com margem de lucro configurável (padrão `20%`), normalização de espaços e bloqueio de nomes duplicados (*case-insensitive*).
- **Read:** listagem tabular com resumo financeiro consolidado e consulta individual por **ID** ou **nome**.
- **Update:** atualização de nome e margem de lucro com recálculo imediato do preço de venda sugerido.
- **Delete:** remoção por ID com compactação segura do vetor dinâmico.

### Controle de Estoque e Persistência
- **Compra:** atualiza saldo, recalcula o **preço médio ponderado**, valor em estoque e preço de venda (`avg_cost * (1 + profit_margin)`).
- **Venda:** valida saldo disponível (impedindo estoque negativo), aceita preço sugerido ou customizado e acumula faturamento.
- **Zerar movimentações:** limpa saldos e valores financeiros mantendo o catálogo e as margens configuradas.
- **Salvar / Carregar (`.txt` e `.bin`):** persistência local com validação de formato e integridade.

---

## Como Compilar e Executar (Linux)

### Pré-requisitos
- `gcc` (com suporte a C11) e `make` *(suficientes para compilar a TUI, rodar os testes e a análise estática)*
- *(Opcional para a GUI — `make gui`)* `pkg-config` + headers do **GTK 4**:
  - Fedora: `sudo dnf install gtk4-devel`
  - Ubuntu/Debian: `sudo apt install libgtk-4-dev`
- *(Opcional para `make test-san`)* bibliotecas `libasan` e `libubsan` (ex.: `sudo dnf install libasan libubsan` no Fedora)

### Comandos Disponíveis

```bash
# 1. Compilar a aplicação de terminal (TUI/CLI — zero dependências externas)
make

# 2. Executar o sistema interativo no terminal
make run

# 3. Compilar e executar a interface gráfica desktop (GTK 4)
make gui
make run-gui

# 4. Compilar e rodar a suíte de testes de Verificação e Validação (26 casos)
make test

# 5. Executar análise estática (GCC Static Analyzer - Core, TUI e GUI)
make analyze
make analyze-gui

# 6. (Opcional) Executar testes com AddressSanitizer e UndefinedBehaviorSanitizer
make test-san

# 7. Remover binários e objetos gerados
make clean
```

> **Interoperabilidade TUI ↔ GUI:** ambos os binários compartilham o mesmo auto-load inicial (`produtos.bin` → `produtos.txt` → catálogo padrão) e leem/gravam os mesmos arquivos com independência total de locale (`LC_NUMERIC`).

---

## Exemplo de Execução da Suíte de Testes (V&V)

```text
$ make test
=== Executando Suite de Verificacao e Validacao (V&V) ===
[PASS] TC01 - Inicializacao, seed padrao e liberacao de memoria
[PASS] TC02 - Cadastro dinamico (realloc) e bloqueio de duplicidade
[PASS] TC03 - Validacao de nomes e margens invalidas
[PASS] TC04 - Consulta e atualizacao com recalculo de preco de venda
[PASS] TC05 - Remocao de produtos e compactacao segura do vetor
[PASS] TC06 - Compras e calculo exato do preco medio ponderado
[PASS] TC07 - Protecao contra divisao por zero e compras invalidas
[PASS] TC08 - Vendas, baixa de estoque e apuracao de faturamento
[PASS] TC09 - Bloqueio de venda sem saldo e preservacao de estado
[PASS] TC10 - Zerar movimentacoes preservando catalogo e margens
[PASS] TC11 - Persistencia texto (.txt) ida e volta completa
[PASS] TC12 - Tratamento de erros e carga atomica em texto (.txt)
[PASS] TC13 - Persistencia binaria (.bin) com cabecalho e checksum
[PASS] TC14 - Deteccao de corrupcao (checksum) e truncamento em .bin
[PASS] TC15 - Contratos defensivos contra ponteiros NULL
[PASS] TC16 - Calculo agregado de totais financeiros (CLI/GUI)
[PASS] TC17 - Imunidade a LC_NUMERIC (pt_BR vs C) e parser decimal
[PASS] TC18 - Protecao contra wrap-around de uint32_t next_id
[PASS] TC19 - Protecao contra overflow double (INFINITY) com mutacao atomica
[PASS] TC20 - Precisao IEEE-754 em vendas fracionarias (0.3 - 0.1 - 0.2)
[PASS] TC21 - Persistencia de next_id no .txt e retrocompatibilidade
[PASS] TC22 - Labels de transacao e falha segura de gravacao atomica
[PASS] TC23 - Auto-load unificado (bin -> txt -> fallback padrao)
[PASS] TC24 - Rejeicao de #NEXT_ID=0 forjado e tokens numericos malformados
[PASS] TC25 - Parser decimal estrito (bloqueia hex floats e notacao cientifica)
[PASS] TC26 - Protecao contra overflow em inventory_compute_totals
=== Todos os 26 casos de teste passaram com sucesso! ===
```

### Exemplo de Listagem na Interface CLI

```text
+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+
| ID | Produto            |  Estoque | Pr. Medio | Vl. Estoque| Margem | Pr. Venda | Faturado   | Ult. Op |
+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+
|  1 | arroz              |     0.00 |      0.00 |       0.00 |  20.0% |      0.00 |       0.00 | -       |
|  2 | farinha            |     0.00 |      0.00 |       0.00 |  20.0% |      0.00 |       0.00 | -       |
|  3 | batata             |     0.00 |      0.00 |       0.00 |  20.0% |      0.00 |       0.00 | -       |
|  4 | cebola             |     0.00 |      0.00 |       0.00 |  20.0% |      0.00 |       0.00 | -       |
|  5 | alho               |     0.00 |      0.00 |       0.00 |  20.0% |      0.00 |       0.00 | -       |
|  6 | Cafe               |     6.00 |     15.50 |      93.00 |  30.0% |     20.15 |      80.60 | Venda   |
+----+--------------------+----------+-----------+------------+--------+-----------+------------+---------+
Resumo: 6 produto(s) | Valor total em estoque: R$ 93.00 | Faturamento acumulado: R$ 80.60
```

---

## Autor

**Kauê Piovan** — Graduando em Engenharia da Computação (UNIVESP) | Tecnólogo em Análise e Desenvolvimento de Sistemas  
[GitHub](https://github.com/kauepiovan) • [LinkedIn](https://linkedin.com/in/kauepiovan)
