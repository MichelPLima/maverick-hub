# Propostas ao sp00nznet/snesrecomp

Rascunho de 14/12/2026. Nada foi aberto upstream: só abrir issue ou PR depois da confirmação do usuário (decisão 4 do projeto.md). O submódulo está fixado no commit 03bf617.

Cada item traz o problema, o que o projeto faz hoje para contornar e um texto curto em inglês para a issue.

## 1. Validador lockstep ciente de NMI

**Problema.** `validate_compare` (src/recomp_interp.c) compara a WRAM depois da cópia nativa, que roda sem interrupções, com a WRAM depois da execução original, em que o NMI pode cair no meio. Tudo o que o handler de NMI escreve aparece como divergência. No X1, o primeiro byte divergente é sempre o contador de quadros do NMI ($0B9E) ou o flag de IRQ ($0BA0). Isso derruba rotinas corretas: dez, no profile atual.

**Contorno no projeto.** O comparador por quadro (backends/snes/frame_compare) roda o quadro inteiro dos dois lados a partir do mesmo save state, e as interrupções acontecem nos dois.

**Proposta.** Durante a execução original de uma rotina validada, marcar os endereços escritos enquanto a CPU está dentro de um handler de interrupção (de `cpu_doInterrupt` até o RTI que devolve o S) e tirar esses endereços da comparação daquela chamada.

> The lockstep validator compares the native body (run with no interrupts) against the genuine run, in which an NMI can land mid-routine. Every byte the NMI handler writes is then reported as a mismatch (in Mega Man X, always the NMI frame counter). Proposal: while the genuine run is inside an interrupt handler (from cpu_doInterrupt until the matching RTI unwinds the stack), record the written WRAM/IO addresses and exclude them from that call's comparison.

## 2. Limites fixos

| Onde | Limite | Efeito |
|---|---|---|
| `s_val[256]` (recomp_interp.c) | 256 rotinas validadas por execução | é preciso dividir a validação com `--recomp-range` |
| `s_intercepts[128]` (recomp_interp.c) | 128 rotinas interceptadas | as excedentes são ignoradas em silêncio; a busca é linear a cada opcode |
| `PAD_SCRIPT_MAX 256` (input.c) | 256 passos no script de controle | os passos excedentes são descartados em silêncio |

**Contorno no projeto.** backends/snes/task_fibers tem a própria tabela de interceptação (hash com filtro pelo endereço baixo, sem limite prático). O pad_intro.sh tem 278 passos, então os últimos se perdem; não afeta os testes até o quadro 9000, mas precisa de atenção.

**Proposta.** Alocação dinâmica, ou pelo menos um aviso ao passar do limite; e hash na busca de interceptação.

> s_val[256], s_intercepts[128] and PAD_SCRIPT_MAX (256) silently drop entries past the limit, and the intercept lookup is a linear scan on every opcode fetch. Proposal: grow these dynamically (or at least warn), and use a hash (plus a cheap low-address filter) for the per-opcode intercept lookup.

## 3. autogen: endereços externos para JMP

**Problema.** O autogen segue `JMP abs` dentro do banco e copia o código do destino para a rotina. Quando o destino é um ponto de troca de tarefa (o yield do X1), isso arrasta o escalonador inteiro, que troca de pilha, e a rotina é recusada.

**Contorno no projeto.** tools/recompiler/autogen_ext.py troca `decode_one` em tempo de execução: um JMP para um endereço da lista `--extern` vira chamada de cauda pela tabela de despacho.

**Proposta.** Uma opção `--extern BBAAAA,...` no próprio autogen.

> autogen inlines in-bank JMP abs targets. When the target is a task-switch entry (e.g. a cooperative scheduler's yield), this drags the whole scheduler (TCS, stack switching) into the routine and the routine is refused. Proposal: an --extern list; a JMP abs to one of those addresses is emitted as a dispatch tail call, like JML.

## 4. Expor a sincronização de registradores

**Problema.** `sync_to_lake` e `sync_from_lake` (g_cpu ↔ CPU do LakeSnes) são `static`. Quem escreve um gancho próprio para a CPU, como o backend de fibers, precisa duplicá-las.

**Proposta.** Declarar as duas num header público, junto com `snesrecomp_get_snes`.

> sync_to_lake/sync_from_lake (g_cpu <-> LakeSnes Cpu) and snesrecomp_get_snes are not in a public header, so a custom g_cpuRecompHook has to duplicate them. Proposal: expose them.

## 5. Bug: banco errado no retorno de rotina interceptada (o mais importante)

**Problema.** Em `timed_recomp_hook`, depois do corpo nativo, `sync_to_lake` copia `g_cpu.PB` para a CPU e o RTS simulado mantém esse banco. Se o corpo nativo chamou por JSL uma rotina sem versão nativa, `recomp_interp_call` empilhou um retorno sentinela no banco $00, e o RTL dessa rotina deixou `PB = $00` em `g_cpu`. Uma rotina chamada por JSR volta então para $00:xxxx em vez do banco dela. No X1, isso levava a CPU a executar código do banco $80 fora de lugar até cair num BRK ($808097). É a causa de travamentos atribuídos a "rotinas que caem no interpretador".

**Contorno no projeto.** backends/snes/task_fibers.c, `simulate_return`: no RTS, o banco volta a ser o da rotina interceptada.

> After the native body, timed_recomp_hook copies g_cpu.PB back to the CPU and the simulated RTS keeps that bank. If the body made a JSL to a routine with no native version, recomp_interp_call pushed a sentinel return in bank $00 and that routine's RTL left g_cpu.PB = $00, so a JSR-called routine "returns" to $00:xxxx. Fix: for a near (RTS) return, set PB to the intercepted routine's own bank before simulating the RTS.

## 6. Interceptação por PC sem conferir M/X

**Problema.** A interceptação dispara quando o PC chega ao endereço, por qualquer caminho: JSR, JMP de outra rotina ou queda de fluxo. O profiler só registra as larguras de M/X das entradas por JSR/JSL, e o código é gerado para elas. Uma entrada por JMP com outra largura roda o código nativo errado.

**Contorno no projeto.** A tabela gerada leva o P de entrada, e o gancho só intercepta quando o M/X atual bate. No X1 isso acontece algumas vezes por execução ($80813B e $828398, por exemplo).

> Interception fires whenever PB:PC matches, whatever the path (JSR, a JMP from another routine, fall-through), but the body was generated for the M/X widths the profiler saw on JSR/JSL entries. Proposal: store the expected entry M/X with each intercept and skip (run genuine) on mismatch.

## 7. autogen: M/X depois de JSR/JSL

**Problema.** O `decode` do autogen continua o chamador depois de JSR/JSL com o M/X de antes da chamada. Uma rotina que volta com outra largura faz o código gerado do chamador ler, transferir e empilhar com o tamanho errado, sem nenhum aviso. No X1, $82:833E faz `REP #$30` e só `SEP #$20` antes do RTL, devolvendo X em 16 bits. Os chamadores ($81:93B2, $81:9435 e outros) contam com isso e só voltam a 8 bits mais adiante. Gerados com X de 8 bits, eles desalinham a pilha (PHX/PLX de 1 byte) e caem num BRK ($808097). É a causa de travamentos que estavam em exclusões manuais. O mesmo erro de largura também desalinha o decode: em $80:E0E7, `ADC #$0100` lido com M de 8 bits vira um BRK falso.

**Contorno no projeto.** tools/recompiler/autogen_ext.py, `--call-width propagate` (padrão). O alvo de cada chamada direta é analisado com o próprio decode, e o chamador continua com o M/X em que o alvo volta. Quando o alvo volta com larguras diferentes conforme o caminho, ou quando um endereço do chamador passa a ser alcançado com duas larguras, a rotina não é gerada. Alvos que não dá para analisar (manipulação da pilha, salto indireto) continuam supondo M/X preservado. No X1 são 41 chamadas que voltam com outra largura. Nove rotinas que antes eram geradas erradas deixaram de ser geradas, e três que estavam excluídas passaram a ser geradas.

> autogen continues the caller after JSR/JSL with the pre-call M/X. A callee that returns with different widths (e.g. REP #$30 ... SEP #$20 : RTL, returning with 16-bit X) makes the generated caller use the wrong operand sizes with no warning; in Mega Man X this misaligned the stack (8-bit PHX/PLX) and crashed. Proposal: analyse each direct callee's exit M/X with decode() itself and continue the caller with it; refuse the caller when the callee's exit width depends on the path or a caller pc becomes reachable with two widths; keep assuming "preserved" for callees that can't be analysed. Our implementation is ~80 lines in a wrapper around decode().
