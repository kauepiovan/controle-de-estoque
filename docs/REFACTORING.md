# Relatório Técnico de Análise e Refatoração

Este documento detalha o diagnóstico de falhas identificado no código acadêmico original ([`legacy/codigo_original.c`](../legacy/codigo_original.c)), as correções arquiteturais e de segurança implementadas na versão ISO C11 e a matriz de rastreabilidade da suíte de **Verificação e Validação (V&V)**.

---

## 1. Diagnóstico do Código Legado

Ao submeter `legacy/codigo_original.c` ao compilador `gcc -std=c11 -Wall -Wextra -Wpedantic` e à revisão manual linha a linha, foram identificados **16 defeitos** classificados por severidade:

### Severidade Crítica (Compilação, Memória e Travamentos)

| ID | Localização no Legado | Falha Identificada | Mitigação Aplicada |
| :--- | :--- | :--- | :--- |
| **F01** | Linhas 5–16 | Inicialização de campos dentro de `typedef struct` (sintaxe C++11, erro de compilação em C padrão). | Definição limpa de `Product` e `Inventory` em `include/inventory.h`, com inicialização explícita via `inventory_init()` e `inventory_seed_defaults()`. |
| **F02** | Linhas 49 e 104 | `fwrite(&estprod, ...)` e `fread(&estprod, ...)` passando endereço do ponteiro local em vez do destino — causando *Out-of-Bounds Read* na gravação e **Stack Buffer Overflow** na leitura. | Uso correto de `fwrite(inv->items, sizeof(Product), inv->count, fp)` e leitura em buffer alocado + cabeçalho validado em `src/storage.c`. |
| **F03** | Linhas 25–39, 48–51, 61–89, 101–106 | Falta de validação `fp == NULL` antes de I/O e chamada de `fclose(NULL)` fora do `else` em `carregadados`. | Checagem obrigatória de `fopen`, `fprintf`/`fwrite`/`fread`, `ferror` e `fclose` com retorno explícito `INV_ERR_IO`. |
| **F04** | Linhas 58 e 70–73 | `fgets` preserva `\n`, fazendo `strcpy` gravar 9 bytes em buffer de 8 bytes (*Buffer Overflow*) e quebrando comparações futuras com `strcmp`. | Remoção explícita de `\r\n` (`strip_line_ending`), nomes de até 63 chars (`PRODUCT_NAME_MAX = 64`) e cópia segura com `snprintf`. |
| **F05** | Linhas 195–204 | Loop `for (i = 0; i <= 5; i++)` lê `produto[5]` (fora dos limites) e sai com `i == 6`, tornando `if (i == 5)` falso para sempre (**loop infinito** se o produto não existir). | Busca encapsulada em `inventory_find_by_id` e `inventory_find_by_name` respeitando estritamente `i < inv->count`. |
| **F06** | Linhas 193 e 198 | `scanf("%s", &nomeproduto)` sem limite de largura e com tipo incorreto (`char (*)[8]`). | Substituído por `read_line()` baseado em `fgets` com descarte seguro do excedente. |
| **F07** | Linhas 76–85 e 153 | `fgets` sem checar `NULL` + `if (strlen(s) < 3) { i--; }` causa loop infinito em EOF/números curtos; `scanf("%i", &op)` trava ao receber texto. | Leitura com controle de EOF, parsing via `strtol`/`strtoul`/`strtod` com checagem de `errno` e `endptr`. |

### Severidade Alta (Regras de Negócio e Integridade)

| ID | Localização no Legado | Falha Identificada | Mitigação Aplicada |
| :--- | :--- | :--- | :--- |
| **F08** | Linhas 187–188 e 216 | Expressão `== !0.0` avaliava `== 1` em vez de `!= 0.0`, além de `case 2` e `case 3` compartilharem o mesmo bloco perguntando novamente o tipo de operação. | Operações separadas em `inventory_register_purchase()` e `inventory_register_sale()` com entradas dedicadas na CLI. |
| **F09** | Linha 219 | Divisão por zero no cálculo de preço médio quando `qtd_compra + qtd_estoque == 0`. | Validação prévia obrigando `quantity > 0.0` e `unit_cost > 0.0` com verificação `isfinite()`. |
| **F10** | Linhas 134 e 242–251 | Matriz `estoque` usada sem inicialização (lixo de memória); permissão de estoque negativo e valores negativos. | Inicialização zerada com `calloc`/`memset` e bloqueio de vendas acima do saldo (`INV_ERR_INSUFFICIENT_STOCK`). |

### Severidade Média e Baixa (Portabilidade, Alertas e Arquitetura)

| ID | Localização no Legado | Falha Identificada | Mitigação Aplicada |
| :--- | :--- | :--- | :--- |
| **F11** | 15 ocorrências | `fflush(stdin)` é *Undefined Behavior* em ISO C. | Removido completamente; substituído por `fgets` + drenagem controlada (`discard_remaining_line`). |
| **F12** | Linhas 191 e 334 | `system("cls")` e `system("pause")` incompatíveis com Linux e inseguros. | Removidos completamente. |
| **F13** | Linhas 80, 82, 137, 142–151 | `%50 ->` inválido e `%d` usado para `size_t` (`sizeof`/`strlen`). | Formatação tabular válida e `%zu` para `size_t`. |
| **F14** | Todo o arquivo | Arquitetura monolítica com matriz mágica `float[5][8]`, baixa precisão financeira e ausência de CRUD completo. | Separação em `inventory`, `storage`, `cli` e `main`; campos em `double`; CRUD completo com alocação dinâmica. |
| **F15** | Linhas 110–128, 233–237 | Função morta (`compraprod`), `break` duplicado, variáveis não usadas e acentos corrompidos em Windows-1252. | Código limpo em UTF-8, compilando sem warnings com `-Wall -Wextra -Wpedantic -Werror -Wshadow`. |
| **F16** | Persistência binária | Nenhuma verificação de versão ou integridade nos dados salvos em `.bin`. | `BinaryHeader` com *magic number* (`CRUDEV1`), versão, limite de registros e **checksum FNV-1a 32-bit** + carga atômica. |

---

## 2. Decisões Técnicas de Destaque

1. **Layout de `Product` livre de padding implícito:** os campos de `Product` em `include/inventory.h` são ordenados por alinhamento decrescente (`double` → `uint32_t`/`int32_t` → `char[64]`), totalizando 136 bytes contíguos sem lacunas internas em arquiteturas 64-bit, o que garante determinismo na serialização binária e no cálculo do checksum.
2. **Carga atômica de arquivos (`storage_load_text` / `storage_load_binary`):** todo carregamento ocorre primeiro em uma instância temporária `Inventory temp`. O inventário atual em memória só é substituído se **100%** dos registros, formatos e checksum forem validados com sucesso.
3. **Análise Estática Integrada:** o alvo `make analyze` executa o analisador estático nativo do GCC (`-fanalyzer`) sobre toda a base de código e testes, verificando caminhos de vazamento de memória, ponteiros nulos, *double-free* e vazamento de descritores `FILE*`.

---

## 3. Matriz de Rastreabilidade de Testes (V&V)

Suíte implementada em [`tests/test_inventory.c`](../tests/test_inventory.c):

| Caso de Teste | Escopo Verificado | Falhas/Riscos Mitigados |
| :--- | :--- | :--- |
| **TC01** | Inicialização, carga inicial padrão (idempotente) e `inventory_free` | F01, F10, vazamento de memória |
| **TC02** | Cadastro dinâmico (`realloc`) de 20 itens e bloqueio de duplicidade (*case-insensitive*) | F14, crescimento seguro de heap |
| **TC03** | Rejeição de nomes vazios, muito longos, com `;`/controle e margens inválidas (`< 0`, `NaN`, `Inf`) | F04, F06, integridade de CSV |
| **TC04** | Busca por ID/nome e atualização de nome/margem recalculando preço de venda | F05, F14 |
| **TC05** | Remoção de itens com compactação via `memmove` e `INV_ERR_NOT_FOUND` | F14, corrupção de vetor |
| **TC06** | Compras sucessivas e cálculo exato do preço médio ponderado e margem | F08, F14 |
| **TC07** | Bloqueio de compras `<= 0` ou `NaN` e proteção contra divisão por zero | F09, F10 |
| **TC08** | Vendas parciais/totais, baixa de estoque e acúmulo de faturamento | F08, F14 |
| **TC09** | Bloqueio de venda acima do estoque disponível mantendo estado íntegro | F10 |
| **TC10** | Reset de movimentações preservando catálogo e margens | F10, F14 |
| **TC11** | Persistência texto (`.txt`) ida e volta completa | F03, F04, F07 |
| **TC12** | Arquivo `.txt` ausente/corrompido e atomicidade da carga | F03, F07, perda de dados em memória |
| **TC13** | Persistência binária (`.bin`) ida e volta (com itens e vazio) | F02, F03, F16 |
| **TC14** | Detecção de bit corrompido via checksum FNV-1a e arquivo `.bin` truncado | F02, F03, F16 |
| **TC15** | Contratos defensivos contra argumentos `NULL` em toda a API pública | F03, desreferência de `NULL` |
| **TC16** | Cálculo agregado de totais financeiros compartilhado entre TUI e GUI | F14, consistência de totalizadores |
| **TC17** | Imunidade a `LC_NUMERIC` (`pt_BR.UTF-8` vs `C`) e parser decimal compartilhado | Portabilidade de locale GUI ↔ TUI |
| **TC18** | Saturação segura de `uint32_t next_id` em `UINT32_MAX` (sem wrap-around para `0`) | Integridade de identificadores |
| **TC19** | Proteção contra *overflow* `double` (`INFINITY`) com mutação atômica | Corrupção numérica em memória/disco |
| **TC20** | Precisão IEEE-754 em vendas fracionárias (`0.3 - 0.1 - 0.2`) | Falso erro de saldo insuficiente |
| **TC21** | Persistência de `#NEXT_ID` em `.txt` e leitura retrocompatível | Consistência de IDs entre `.txt` e `.bin` |
| **TC22** | Labels unificados de transação e falha segura de gravação atômica (`.tmp` + `rename`) | Proteção contra perda de dados em I/O |
| **TC23** | Auto-load unificado (`produtos.bin` → `produtos.txt` → fallback padrão) | Consistência de inicialização TUI/GUI |
| **TC24** | Rejeição de `#NEXT_ID=0` forjado e tokens numéricos malformados (`+1`) | Defesa contra arquivos adulterados |
| **TC25** | Parser decimal estrito bloqueando *hex floats* (`0x10`) e notação científica | Validação estrita de entradas |
| **TC26** | Proteção contra *overflow* em `inventory_compute_totals` | Integridade de totalizadores |
