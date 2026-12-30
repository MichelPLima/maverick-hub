# X6: motor e ganchos do modo Corrigido

Disco: Mega Man X6 (USA) (v1.1), SLUS-01395. O console é o do X4 e do X5 (docs/context/mmx4-motor.md); aqui fica só o que é do X6. O motivo de cada correção está em docs/context/mmx6-problemas.md.

Boa parte dos endereços vem da planilha de pesquisa de **acediez**, autoria do X6 Tweaks. Os marcados com ✓ foram conferidos por nós com o jogo rodando; os outros são citação e precisam de teste antes de virar código. O código do módulo é nosso.

## Arquivos do disco

- `SLUS_013.95`: carrega em `0x80010000`; o código vai de `0x800122A4` a `0x8006D5CC` ✓.
- `ROCK_X6.BIN`: 59 overlays, com a tabela de setor e tamanho no começo ✓. Quem carrega é `0x80016858` (número, endereço). Endereço de carga: 0 e 1 (personagem) em `0x801EA000`; 2 a 0x20 (fases e telas) em `0x800E9860`; 0x21 em diante (chefes e história) em `0x800FA000`.
- `ROCK_X6.DAT`: 243 arquivos. Os de fase são de 0x5E a 0x7A, na ordem da tabela abaixo; 0x6A é a escolha de fase.

| Fase | Nome | Arquivo | Pontos de retorno (por trecho) |
|---|---|---|---|
| 00 | Eurasia Ruins (introdução) | 5E | 3 |
| 01 | Amazon Area | 5F | 3 |
| 02 | North Pole Area | 60 | 6 |
| 03 | Magma Area | 61 | 8 |
| 04 | Recycle Lab, em 2 trechos | 62, 63 | 1 e 2 |
| 05 | Central Museum | 64 | 3 |
| 06 | Inami Temple | 65 | 6 |
| 07 | Laser Institute | 66 | 4 |
| 08 | Weapon Center | 67 | 2 |
| 0C | Secret Lab 3, em 2 trechos | 68, 69 | 2 e 2 |
| 10 | Secret Lab 1 | 70 | 5 |
| 11, 12 | Secret Lab 2, trechos 1 e 2 | 71, 72 | 4 e 5 |
| 13 a 16 | Áreas secretas, 2 fases em cada número | 73 a 7A | 2 em cada |

0B são as cenas; 0D a escolha de fase; 0E e 0F, telas (0F é o relatório).

## A partida (`0x800CCED0`)

O primeiro byte é o estado do jogo ✓, que escolhe a rotina na tabela em `0x8007112C`:

| Estado | Rotina | O que faz |
|---|---|---|
| 3 | `0x8001E8CC` | carrega a escolha de fase |
| 4 | `0x800EC858` | escolha de fase |
| 5 | `0x8001E7C0` | apresentação do chefe |
| 7 | | carrega os dados do personagem |
| 8 | `0x8001E914` | carrega a fase |
| 9 | `0x8001E1BC` | começa a fase, volta da morte ou passa uma porta |
| 0A | `0x8001E9EC` | fase em andamento |
| 0B | `0x8001E81C` | relatório |
| 0D | | continue |

| Campo | O que é |
|---|---|
| +0x0C, +0x0D | fase e trecho ✓ |
| +0x1D | ponto de retorno ✓ (a carga o zera e só o lê no fim) |
| +0x1E | 0: começo ou volta da morte; -1: passou uma porta ✓ |
| +0x38 | personagem: 0 X, 1 Zero ✓ |
| +0x39 | vidas ✓ |
| +0x5E, +0x5F | armadura em uso e as disponíveis (0x10: Zero) |
| +0x60 | armas que já tem |
| +0x68 | dificuldade: 0 fácil, 1 normal, 2 Xtreme |
| +0x69 | peças de armadura |
| +0x6A | itens, 16 bits; 0x8000 é o EX Tank ✓ |
| +0x70, +0x74, +0x78 | peças resgatadas, as equipadas no X e as no Zero (32 bits) |
| +0x8D, +0x8E | rank do X e do Zero (7: D, 0: UH) ✓ |
| +0xD2, +0xD4 | almas do X e do Zero |
| +0xD8 | os 128 Reploids, 4 bits cada: 0 esperando, 2 resgatado, 3 morto, 4 infectado ✓ |
| +0x43A | valor do Nightmare guardado para a troca de fase |
| +0x465 a +0x467 | os efeitos do Nightmare em vigor |

## Jogador (`0x800970A0`)

+2 personagem; +5 ação (0x02 parado, 0x1A agachado) e +6 a parte dela; +0x0A x e +0x0E y; +0x5C vida; +0x68 ponteiro da caixa de colisão; +0x7C botões segurados, 16 bits (8: baixo) ✓.

Em pé, o X fica 21 pixels acima do chão e ocupa 38; agachado, 30. O Zero fica a 22 e ocupa o mesmo. O pulo simples do X sobe 69 ✓.

Inimigos em `0x8008EF48`, de 0x9C bytes: tipo em +1, ponteiro da tabela de dano em +0x58, vida em +0x5C, último golpe que levou em +0x65. Tiros do jogador em `0x800950A0`, de 0xA0 bytes: arma em +1 ✓.

## Cenário

- Ponteiros no scratchpad ✓: `0x1F800004` a grade de telas; `0x1F800008` as telas (16x16 blocos de 16 pixels, 2 bytes por bloco, 512 bytes por tela); `0x1F80000C` os blocos (4 bytes cada, o primeiro é a colisão: 0x38 sólido, 0x3F espinho). O tamanho da grade está em `0x800CD338` e `0x800CD339`.
- `0x800A21B0` aponta uma **cópia de reserva** das telas. A cada começo e recomeço, `0x80017E24` refaz o cenário a partir dela. Quem quiser mudar uma fase muda a reserva ✓.
- Camadas em `0x800971F8`, de 0x54 bytes: x em +0x0A, y em +0x0E ✓.
- **Prensa** ✓: objeto em `0x800C4778` (+0 ligado, +1 tipo 2, +5 estado: 1 parada, 2 descendo, 3 subindo, 4 tremendo). Ela é a camada 1 inteira, com 80 pixels de curso. `0x80046E14` calcula a altura e empurra o jogador; cada trecho tem o seu ponto zero. Existe na Recycle Lab e no Secret Lab 2. Vãos onde só se cabe agachado: Recycle Lab, primeiro trecho, x 2752 a 2815, 4288 a 4447, 4608 a 4799 e 4960 a 5007 (32 pixels); Secret Lab 2-2, a partir de x 2304 (31 pixels).

## Ganchos (games/mmx6/src/mmx6_fix.c)

| Correção | Onde | O que faz |
|---|---|---|
| `reploids` | `0x8001E914`, `0x8001E1BC`, `0x8001E8CC` | morto e infectado voltam a "esperando" quando a fase recomeça. Dentro da mesma vida a anotação fica, para o relatório continuar certo |
| `lives` | `0x8001E914` | no começo da fase, no mínimo 2 vidas, ou 4 com o EX Tank (o que o Continue dá) |
| `exit` | `0x800331FC`, fim da montagem da pausa | mostra Exit Stage fora da introdução, das cenas e das telas |
| `parts` | `0x80013E8C`, a carga acabou | na escolha de fase, a tabela de espaços por rank (`0x800F0ED4`, de UH a D: 4 3 2 2 1 0 0 0) passa a ter 1 no lugar dos zeros |
| `maps` | `0x80017E24` | cinco pontas de espinho a menos na torre do Secret Lab 1 e uma plataforma no vão do Secret Lab 2-2 |
| `press` | `0x80035D38`, ação agachado | enquanto não couber em pé debaixo da prensa, o baixo conta como apertado |
| `dive` | `0x800350D4`, logo antes da rotina da ação do jogador | no Sentsuizan do Zero (ação 0x39, parte 1), soltar o ataque termina o golpe por `0x8003B114`, a mesma saída de quando ele bate na parede. A velocidade da descida continua |
| `shield` | `0x8002D868`, contato entre objetos | o Guard Shell encostado, que não faz dano, deixa de apagar a marca do último golpe |

Os ganchos têm que ficar no executável. O hub descarta no começo os que caem em rotinas que ainda não estão na memória, e as dos overlays (golpes do Zero, chefes, menus) só chegam depois. O `psx-run` com `--load` não mostra o problema, porque o estado gravado já tem o overlay: a prova final é sempre no hub. Se ele escrever "ganchos em rotinas mudadas" sem patch nenhum, é isso.

`parts` e `maps` conferem o que está na memória antes de escrever: com um mod que já mudou aquilo, não fazem nada.

O `shield` fica desligado mesmo no modo Corrigido, porque o erro ajuda o jogador: com o escudo encostado, um golpe de sabre tira 32 de vida em 8 quadros, em vez de 4.

## Como testar

    python games/mmx6/scripts/compare.py --disc <disco> --who x --frames 300
    python games/mmx6/scripts/compare.py --disc <disco> --view --extra "--fix all"
    psx-run <disco> --native 1 --fix reploids,maps ...

O primeiro compara o código gerado com o interpretador, com tudo desligado. Resultado em 30/12/2026: 23 de 23 áreas com o X e 23 de 23 com o Zero, sem nenhuma divergência em 901 quadros cada.

As correções foram provadas em pares, com e sem, a partir do mesmo estado gravado:

- `reploids`, `lives`, `exit` e `parts`: pelos valores na memória e pela tela;
- `maps`, Secret Lab 1: um robô que só pula e anda, com o X sem peça nem armadura, sobe a torre inteira; no original, nenhuma de 120 tentativas passa do primeiro degrau;
- `maps`, Secret Lab 2-2: o X chega à plataforma com um pulo simples e ao outro lado com pulo e chute na parede;
- `press`: X e Zero, nas duas fases. No original, soltar o baixo mata; com a correção, o personagem levanta sozinho quando a prensa sobe. Em pé debaixo dela, continua morrendo;
- `dive`: um toque de 4 quadros no ataque leva o Zero até o chão no original; com a correção, ele volta a cair 2 quadros depois de soltar. Com o botão segurado, o golpe é idêntico ao original, quadro a quadro.

`press` e `dive` foram provadas também dentro do hub, com o modo Original e o Corrigido. As outras, só no `psx-run`, com os mesmos ganchos.

Para levar ao hub um estado do `psx-run`, basta pôr na frente dele o cabeçalho do hub: `MHPS`, versão (3), tamanho e zero, quatro campos de 4 bytes.
