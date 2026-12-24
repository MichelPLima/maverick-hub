# Escalonador de tarefas do X1

Leitura feita em 14/12/2026 com o tools/disasm65816.py do snesrecomp sobre a ROM Mega Man X (USA) (Rev 1). Os endereços são de CPU, em LoROM. Este documento descreve o comportamento com palavras próprias: nenhum trecho da ROM ou da listagem foi copiado para cá.

## Visão geral

O X1 roda a lógica em até sete tarefas cooperativas. Cada tarefa tem uma pilha própria dentro da página 1 e 2 da WRAM e devolve o controle ao escalonador quando termina o trabalho do quadro. O escalonador roda uma vez por quadro, depois do NMI, e percorre os slots em ordem fixa. Não existe troca direta de uma tarefa para outra: toda troca passa pelo laço central.

## Memória

Cada slot ocupa 16 bytes na página direta, a partir de $30. O índice do slot é sempre o deslocamento (0, $10, ..., $60), e o mesmo valor vai em X quando as rotinas do escalonador acessam os campos com `,x`.

| Campo | Tamanho | Uso |
|---|---|---|
| $30,x | 1 | Estado: 0 livre, 1 nova (ainda não começou), 2 dormindo, 3 rodando |
| $31,x | 1 | Contador de quadros até acordar (estado 2) |
| $32,x | 2 | Ponto de entrada da tarefa, no banco $80 |
| $34,x | 2 | S salvo no último yield |
| $36,x | 2 | S inicial (topo da pilha da tarefa) |

Outras variáveis:

- $A0: deslocamento do slot que está rodando.
- $0B9D: sinal de quadro. O NMI grava $FF; o escalonador zera quando termina os slots 0 a 5.
- $0BA0: o NMI grava $FF; o handler de IRQ ($8084A1) zera ao fim da cadeia de IRQs da tela.
- $0B9B: contador de quadros lógicos. O escalonador incrementa uma vez por volta do laço, então quadros com lag não contam. O $0B9E, que o NMI incrementa, conta quadros de vídeo.
- Pilha do próprio escalonador: S = $02FF.

As pilhas das tarefas vêm de uma tabela de sete palavras em $86:8067, copiada para $36,x no boot: $013F, $017F, $01BF, $01FF, $023F, $027F, $02BF. São 64 bytes por tarefa, de $0100 a $02BF, e o escalonador usa o que sobra até $02FF.

## Boot

O reset ($808000) passa para o modo nativo, zera $0000–$1F9F, põe S = $02FF, copia as pilhas iniciais e cria a tarefa 0 com entrada $80852C. Depois habilita NMI e IRQ e cai no laço em $808099.

## Laço do escalonador ($808099)

1. Volta S para $02FF e põe M e X em 8 bits.
2. Espera $0B9D ficar diferente de zero (o NMI aconteceu) e incrementa $0B9B.
3. Para os slots 0 a 5, em ordem:
   - estado 1: inicia a tarefa;
   - estado 2: decrementa $31,x e retoma a tarefa quando o contador chega a zero;
   - outros estados: pula.
4. Ao chegar no slot 6, zera $0B9D. Isso avisa ao NMI que o quadro está pronto.
5. Slot 6: estado 1 inicia, estado 2 ou mais retoma direto, **sem contador**. Estado 0 volta ao passo 1.

Quando uma tarefa cede a vez, o escalonador continua no slot seguinte ($8080B9). Quando a tarefa do slot 6 cede, o índice passa para $70, o escalonador zera $0B9D e volta ao passo 1.

Iniciar ($8080DA): grava X em $A0, marca o estado 3, põe S = $36,x e salta para a entrada com `JMP ($0032,x)`. A tarefa começa com M e X em 8 bits, X = deslocamento do slot e A = S inicial.

Retomar ($8080E9): grava X em $A0, marca o estado 3, põe S = $34,x, desempilha P, Y e X e executa RTS. A volta é para a instrução depois do JSR que chamou o yield.

## Pontos de entrada

Todos ficam no banco $80 e são chamados com JSR. Por isso só código do banco $80 cede a vez. Não há trampolim longo (JSR yield seguido de RTL) em nenhum banco. Uma rotina de outro banco que precise esperar chama, com JSL, uma rotina do banco $80 que chama o yield.

| Endereço | Nome sugerido | O que faz |
|---|---|---|
| $808100 | yield | Empilha X, Y e P, marca estado 2 com contador 1, salva S em $34,x e volta ao laço no slot seguinte. A tarefa volta no próximo quadro. |
| $80810C | sleep | Igual ao yield, mas o contador é o byte baixo de A na chamada. A = 0 vale 256 quadros. |
| $808121 | yield_if_frame | Só para o slot 6. Se o bit 7 de $0B9D estiver ligado (já houve um NMI), cai em $808127; se não, retorna sem ceder. |
| $808127 | (interno) | Salva o contexto como o yield, mas volta ao passo 1 do laço, e não ao slot seguinte. |
| $80813B | task_create | X = slot, A (16 bits) = entrada. Grava a entrada em $32,x e marca estado 1 com contador 1. Não começa na hora: começa na próxima passada do escalonador por aquele slot. |
| $808147 | task_kill | Zera estado e contador do slot X. |
| $80814E | task_kill_mask | Para cada bit ligado em A (bit 0 = slot 0, ..., bit 6 = slot 6), zera o estado do slot. |
| $8080F8 | task_exit | Saída da tarefa atual: zera o estado do slot $A0 e volta ao laço no slot seguinte. A tarefa entra aqui com JMP. |

O contexto salvo é só P, Y, X e o endereço de retorno, na pilha da tarefa, mais o S em $34,x. A, D e DB **não** são salvos. As tarefas dividem D e DB, e quem troca D (várias tarefas usam D = 0) precisa restaurar antes de ceder a vez ou assumir que as outras não dependem dele.

Uma tarefa nunca termina com RTS no nível mais alto: a pilha inicial está vazia e o retorno seria lixo. O fim é sempre JMP $8080F8. Sites conhecidos: $8089CC, $8089DE, $80B114, $80B2E8, $80B413, $80B4DA e $80E831.

## Quem ocupa cada slot

| Slot | Entradas conhecidas | Criada em | Papel (provável) |
|---|---|---|---|
| 0 | $80852C | boot, $808082 | Tarefa principal: telas de abertura, título, troca de modo de jogo. Nunca termina. |
| 1 | $80B091, $80B38D | $80B089, $80B385 | Percorre uma lista de gráficos. Para cada item, pede ao slot 6 que descomprima, espera $F4 zerar cedendo a vez a cada quadro e enfileira DMA no buffer $0500. |
| 2 | $80B436 | $80B42E | Enfileira uploads em blocos de $400 bytes no buffer $0500, esperando $1F25 ficar abaixo de $20. |
| 3 | $80E6B1 | $80E9FF (rotina longa, termina em RTL) | Impressor de texto: lê o roteiro no banco $86, escreve atualizações de tilemap no buffer $0600, toca o som de digitação e espera alguns quadros por caractere com o sleep. |
| 4 | $8089C9, $8089DB | $8089BD, $8089CF | Fade in ($808973) e fade out ($808995) em paralelo com a tarefa principal. Terminam sozinhas. |
| 5 | nenhuma achada | | A busca por criação com X = $50 não achou nada. Pode estar livre ou ser criada com X calculado. |
| 6 | $80B25B | $80B23C (via JSL $80B238) | Descompressor em segundo plano. Liga $F4, descomprime para $7F0000 e, a cada 32 linhas, chama yield_if_frame. Zera $F4 e termina. |

Encerramentos conhecidos: task_kill em $80919F e $80A916 (slot 3) e em $8091A4 (slot 4); task_kill_mask em $8091BD (A = $1E, slots 1 a 4) e em $809E99 (A = $42, slots 1 e 6). $0040, $0050 e $0060 recebem o slot das tarefas 1, 2 e 3 quando elas são criadas, e o impressor zera $0060 ao terminar.

## Relação com NMI e IRQ

Vetores nativos: NMI → $808168, IRQ → $8084A1. COP, BRK, ABORT e o vetor não usado apontam para $808097, que é um `BRA` para si mesmo.

O NMI incrementa $0B9E, desliga a tela, chama $8083D9 e, só se $0B9D e $0BA0 estiverem zerados, chama $808822 (os uploads de vídeo do quadro). Depois grava $FF em $0B9D e $0BA0 e lê os controles. Ou seja: se as tarefas não terminaram o quadro a tempo, o NMI não manda nada para a PPU (quadro de lag), e o escalonador roda os slots de novo no quadro seguinte sem esperar.

## Correção em relação ao que estava registrado

$808097 **não** é o laço do escalonador: é a armadilha de COP, BRK e ABORT. Quando o interpretador de fallback do snesrecomp estoura o limite com `pc=80:8097`, o código executou um BRK ou um COP, ou seja, saiu dos trilhos (pilha ou registradores errados). Isso valia para $81825D e $80DE40, que estavam em `yield` e depois em `avoid` no recomp.toml: eles travavam, e não chegavam ao escalonador.

As causas encontradas depois (14/12/2026) foram duas falhas de recompilação, não troca de pilha:

- **Banco errado no retorno** (backends/snes/task_fibers.c, `simulate_return`): depois de uma chamada por JSL ao interpretador de fallback, o PB ficava em $00 e o RTS simulado voltava para $00:xxxx.
- **M/X depois de uma chamada** (tools/recompiler/autogen_ext.py, `--call-width propagate`): rotinas como $82:833E voltam com X em 16 bits, e o autogen original seguia o chamador com X de 8 bits. Isso derrubava $819435, $8193B2 e outras. Também fazia o decode de $80DE40 cair num BRK falso, porque ela entra com A em 16 bits e `ADC #$0100` lido com M de 8 bits desalinha o código.

Com as duas correções, o `avoid` ficou vazio, e as rotinas que alcançam $81825D e $80DE40 ($80D1ED, $80DDDB e $81812E) são geradas e passam no comparador. As duas não aparecem como entrada no profile, então rodam no interpretador quando chamadas do código gerado.

## Fibers (implementado em 14/12/2026)

O que foi feito, e por quê:

- **Troca de contexto: core/fiber.** No Windows (x64 e arm64), as fibers do próprio Win32 (CreateFiberEx/SwitchToFiber): não precisam de assembly nem de dependência, e o MSVC não tem asm inline em x64. No Linux e no macOS de desktop, ucontext (escrito, mas ainda não compilado: não há gcc/clang nesta máquina). No Android, o bionic não tem ucontext; o candidato é o libco (licença ISC, tem amd64 e aarch64) ou um switch próprio em assembly. Só se decide quando o Android entrar (instrucoes.md: desktop primeiro).
- **Ponte com o escalonador: backends/snes/task_fibers.** Genérica, configurada por endereços:
  - Toda rotina interceptada roda numa fiber, reaproveitada de um pool. A troca custa pouco perto de uma rotina (cerca de 19 chamadas por quadro).
  - Os pontos de yield ($808100, $80810C, $808121) e de saída ($8080F8) ficam na tabela de despacho com um tratador nativo. Quando o código gerado chama um deles, a fiber é suspensa e a CPU emulada executa o **yield original**, com a temporização real. O escalonador da ROM continua no comando e grava em $30,x, $31,x e $34,x os mesmos bytes de sempre.
  - A fiber suspensa guarda o par (PC de retorno, S) que o RTS do yield vai produzir. Quando o gancho da CPU vê esse par com $A0 igual à tarefa da fiber, ele continua a fiber. Não é preciso reimplementar nada do escalonador.
  - O mesmo vale quando quem chega ao yield é o interpretador de fallback dentro de uma rotina gerada. Os tratadores de memória do interpretador são guardados na suspensão e devolvidos na volta.
  - Fiber órfã é descartada quando a tarefa dela recomeça ($8080DA) ou cede a vez sem passar pela fiber. Como a pilha emulada é idêntica à original, a tarefa pode seguir no interpretador sem perigo.
  - O limite de profundidade da tabela de despacho (SMK_RECOMP_MAXDEPTH) é desligado com fibers, porque uma fiber descartada no meio deixaria a contagem errada.
- **Geração:** build_gen.py --fibers gera também as rotinas que alcançam um yield, marcadas como "precisa de fiber". Um `JMP` para um ponto de troca vira chamada de cauda (tools/recompiler/autogen_ext.py), em vez de copiar o escalonador para dentro da rotina. Sem --fibers no executável, essas rotinas ficam de fora.
- **Resultado:** com as 111 rotinas validadas e mais as 17 que cedem a vez, o X1 vai do boot à fase de introdução com 589 yields saindo do código nativo, todos retomados pela fiber certa, sem nenhum descarte. O comparador por quadro (backends/snes/frame_compare) não vê nenhuma diferença de memória contra a ROM em 9.000 quadros.
- **Resultado depois da bisseção (14/12/2026):** 276 das 277 rotinas geradas, 17 delas cedendo a vez. Com o pad do bisect_compare.py (boot, título e fase de introdução jogada com direita, tiro e pulo), foram 9.000 quadros com 0 divergências e 16 quadros de lag. Os yields foram 1.222, todos retomados, nenhum fora de fiber. A única rejeitada é a $80EFBE (ver "Em aberto").
- **Interceptação com M/X de entrada:** a tabela gerada leva o P com que cada rotina foi gerada, e o gancho só intercepta quando o M/X atual bate. Uma rotina também é alcançada por JMP ou queda de fluxo com outra largura ($80813B com M/X=$30, gerada para $10; $828398 com $20, gerada para $30); nesse caso roda o original.

O que o comparador por quadro precisa saber do X1 (`compare_mask` em games/mmx1/src/mmx1_game.c):

- **Pilha morta:** o que fica abaixo do S de cada tarefa e a pilha do escalonador ($02C0–$02FF) é lixo de interrupção e depende de quando o NMI caiu.
- **Descompressor do slot 6:** enquanto $F4 ≠ 0, $00–$02, $F5–$FB e a frente de escrita no banco $7F dependem de quanto ele andou até o NMI. A saída começa em $7F0000 e pode passar de $7F8000 (na morte do X na fase de introdução vai até perto de $7FA9xx). O ponteiro de escrita fica em registrador, então a máscara compara com a WRAM do início do quadro: um byte do banco $7F só é ignorado se um dos lados ainda não o escreveu. Até 14/12/2026 a máscara era a faixa fixa $7F0000–$7F7FFF, o que deu um falso positivo a partir de um save state no quadro 3000 (bytes em $7F8492 e seguintes, 4 bytes à frente no lado recompilado).
- **Quadro terminado:** é quando nenhum slot de 0 a 5 está em estado 3. Se um dos lados não terminou, o quadro é de lag e não é comparado.
- **Fim do laço do escalonador ($0B9D e $A0):** o NMI grava $FF em $0B9D, o laço em $8080A1 espera, percorre os slots (o slot atual fica em $A0) e zera $0B9D em $8080CC. Sem tarefa dos slots 0 a 5 rodando, um lado ainda percorrendo os slots e o outro já no fim, ou já no slot 6 ($A0 = $60), é temporização. Os dois bytes são ignorados nesse caso e o quadro é contado à parte. Visto no modo de atração, de 4 a 13 quadros por execução de 9.600.
- **NMI na virada do quadro ($0B9E):** cada quadro é comparado a partir do mesmo estado, então uma diferença de 1 no contador de NMIs quer dizer que o NMI caiu antes da virada de um lado e depois do outro. Visto uma vez em 9.000 quadros com a $80EFBE nativa.
- **Fim do descompressor ($F4 diferente):** um lado terminou de descomprimir e o outro não. Entra na regra do slot 6.

## Em aberto

- Slot 5: confirmar em execução se alguma tarefa usa.
- Mapear os modos de jogo que a tarefa 0 percorre (pelos saltos a partir de $8086A9 em diante).
- ~~$80EFBE~~ resolvida em 14/12/2026 (ver abaixo).

## Resolvido: S 2 bytes mais fundo ($80EFBE, $80EE85)

$80EFBE e $80EE85 são laços de modo da tarefa 0: `PHP : PHD`, despacho por `JSR ($xxxx,X)` e yield. Quando o alvo do despacho não tem versão nativa, o código gerado chamava o fallback do snesrecomp (`recomp_interp_call`), que empilha um retorno sentinela **além** do retorno que o código gerado já empilhou. O alvo rodava no interpretador com o S 2 bytes mais fundo que na ROM e, se cedia a vez lá dentro, o S salvo da tarefa ($7E0034) e a pilha ficavam diferentes da ROM. A fiber retomava certo, mas a ROM não conseguia seguir daquele estado (o comparador via a passada de referência cair em $808097).

Correção: backends/snes/snes_call. O build_gen troca as chamadas do código gerado por `snes_call_jsr`/`snes_call_jsl`, cujo fallback interpreta a partir do S como está (a pilha já é a da ROM) e termina quando um RTS/RTL/RTI, ou o RTS simulado de uma rotina nativa alcançada por JMP, tira o quadro de entrada. As interrupções pedidas durante a interpretação são adiadas para o laço temporizado. Com isso o $0BA0 (IRQ perdida) também deixou de aparecer no comparador.
- $818ADD: rejeitada numa bisseção antiga, antes da correção do banco, e aprovada depois. Não precisa de nada.
