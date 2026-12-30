# X6: motor, melhorias e ganchos do modo Corrigido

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
| 5 | `0x8001E7C0` | carrega a apresentação do chefe |
| 6 | `0x800E9A88`, no overlay 0x11 | apresentação do chefe; o passo está em +1 (12: o nome acabou de aparecer) ✓ |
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
| +0x26 | fase escolhida, de 1 a 8, só durante a apresentação do chefe ✓ |
| +0x38 | personagem: 0 X, 1 Zero ✓ |
| +0x39 | vidas ✓ |
| +0x5E, +0x5F | armadura em uso e as disponíveis (0x10: Zero) |
| +0x60 | armas que já tem |
| +0x68 | dificuldade: 0 fácil, 1 normal, 2 Xtreme |
| +0x69 | peças de armadura |
| +0x6A | itens, 16 bits; 0x8000 é o EX Tank ✓ |
| +0x70, +0x74, +0x78 | peças resgatadas, as equipadas no X e as no Zero (32 bits) |
| +0x8D, +0x8E | rank do X e do Zero (7: D, 0: UH) ✓ |
| +0x8F | nível do chefe, de 0 a 3, tirado do rank pela tabela `0x80071D80` ✓ |
| +0xD2, +0xD4 | almas do X e do Zero |
| +0xD8 | os 128 Reploids, 4 bits cada: 0 esperando, 2 resgatado, 3 morto, 4 infectado ✓ |
| +0x43A | efeito do Nightmare na fase em andamento ✓ |
| +0x465 a +0x467 | os efeitos do Nightmare em vigor |

## Jogador (`0x800970A0`)

+2 personagem; +5 ação (0x02 parado, 0x1A agachado) e +6 a parte dela; +0x0A x e +0x0E y; +0x5C vida; +0x68 ponteiro da caixa de colisão; +0x7C botões segurados, 16 bits (8: baixo) ✓.

Em pé, o X fica 21 pixels acima do chão e ocupa 38; agachado, 30. O Zero fica a 22 e ocupa o mesmo. O pulo simples do X sobe 69 ✓.

Mais campos ✓: +0x20 e +0x24 velocidade horizontal e vertical (16.16; positiva sobe); +0x80 botões apertados agora; +0x89 encostando (4: teto, 8: chão); +0x8D quadros até a próxima fala; +0x93 arma, de 0 (tiro normal ou sabre) a 8; +0xA8 energia do Giga Attack e das oito armas, 16 bits cada; +0xC9 armas que tem, um bit por arma; +0xE7 forma (1 Falcon, 3 Blade). +0x61 quadros até poder levar outro golpe (76 depois de cada um); +0xD0 diferente de zero: o jogo está com o controle do personagem. O bit 7 da vida diz que o golpe acabou de chegar; escrever 0x80 nela mata como no original. O Giga Attack tem botão próprio (R2).

Inimigos em `0x8008EF48`, de 0x9C bytes: tipo em +1, ponteiro da tabela de dano em +0x58, vida em +0x5C, último golpe que levou em +0x65. Tiros do jogador em `0x800950A0`, de 0xA0 bytes: arma em +1, marca do golpe em +0x64 ✓.

Dano ✓: `0x800315CC` (a0 inimigo, a1 tiro) tira a vida, com a tabela do inimigo: tipo e dano, um par por tiro (a primeira é `0x800741FC`, 0xA0 bytes cada). `0x800319EC` (a0 tiro, a1 resultado) diz o que o tiro faz depois de acertar, com 5 bytes por tiro em `0x800737D0`; o terceiro é "some ao acertar". Tiros: 0x09 meio carregado, 0x13 carregado da Falcon, 0x2B carregado da Blade, 0x32 sabre, 0x38 sabre carregado da Blade.

## Cenário

- Ponteiros no scratchpad ✓: `0x1F800004` a grade de telas; `0x1F800008` as telas (16x16 blocos de 16 pixels, 2 bytes por bloco, 512 bytes por tela); `0x1F80000C` os blocos (4 bytes cada, o primeiro é a colisão: 0x38 sólido, 0x3F espinho). O tamanho da grade está em `0x800CD338` e `0x800CD339`.
- `0x800A21B0` aponta uma **cópia de reserva** das telas. A cada começo e recomeço, `0x80017E24` refaz o cenário a partir dela. Quem quiser mudar uma fase muda a reserva ✓.
- Camadas em `0x800971F8`, de 0x54 bytes ✓: +3 ligada; +4 modo (na terceira, 1 é metade da câmera e 2 é a câmera mais o deslocamento); x em +0x0A, y em +0x0E; deslocamento em +0x40 e +0x42; +0x4C igual a 1 refaz os blocos na tela. Só a primeira tem limites: o mais baixo em +0x28, o mais alto em +0x2A, e em +0x2E até onde o jogador desce na tela antes de ela descer (0xAB com o X, 0xAA com o Zero, 0x6B nas lutas com o anel).
- **Objetos de uma fase** ✓: registros de 8 bytes (marcas, tipo, subtipo, espécie, x, y; a espécie 0x0F é o fim). Espécie 0 a 2: inimigo, a partir de qual dificuldade; 3: gatilho; 4: cenário. As listas estão em `0x8007349C + fase*8 + trecho*4`; as dos que existem desde o começo da fase, em `0x80073554 + fase*8`. O bit 7 das marcas (já nasceu) é apagado a cada recomeço. Cada um nasce quando chega perto da câmera.
- **Portas** ✓: tipo 8 na lista de cenário (`0x800C1220`, 80 objetos de 0xA4 bytes). +5 é a etapa: 0 parada, 1 e 2 abrindo, 3 deixando passar, 4 fechando. Um golpe no vão joga o jogador contra ela e o mata esmagado.
- **Efeito do Nightmare de cada fase**: `0x800CD038 + fase` ✓ na Magma Area, onde 1 é o Bug (objeto 0x16; sem o efeito ele some ao nascer).
- **Prensa** ✓: objeto em `0x800C4778` (+0 ligado, +1 tipo 2, +5 estado: 1 parada, 2 descendo, 3 subindo, 4 tremendo). Ela é a camada 1 inteira, com 80 pixels de curso. `0x80046E14` calcula a altura e empurra o jogador; cada trecho tem o seu ponto zero. Existe na Recycle Lab e no Secret Lab 2. Vãos onde só se cabe agachado: Recycle Lab, primeiro trecho, x 2752 a 2815, 4288 a 4447, 4608 a 4799 e 4960 a 5007 (32 pixels); Secret Lab 2-2, a partir de x 2304 (31 pixels).

## Textos, sons e tempo

- **Textos em figuras** ✓ (pausa, menus): o arquivo de desenhos do personagem está em `*0x1F80003C`. Em +8 dele há o deslocamento de uma tabela com quantidade de letras e número da primeira, 16 bits cada, contado em letras a partir da própria tabela. Letra: 4 bytes (0, código, x, y). As maiúsculas começam em 0x00 e as minúsculas em 0x70, 7 por linha, com 16 códigos por linha. O 21º texto é o do Exit Stage.
- **Textos das conversas**: a lista do relatório fica em `0x80103010` (quantidade e posição, 16 bits cada) e chega depois do código da tela. O número do texto é lido com sinal: acima de 0x7F não aparece ✓.
- **Sons** ✓: `0x80016C48` (a0 banco, a1 som, a2 0). Falas do personagem no banco 3; o banco 0 troca de tela em tela. O disco americano ainda traz falas japonesas que o jogo não toca: os nomes dos oito chefes (banco 0 da apresentação; a ordem está em `0x800E9864`), a de vida baixa (banco 3, som 0xF) e a do título (banco 5, som 0). A palavra "Warning" não está no disco.
- **Quadros de jogo** em `0x80097420` ✓: quando este contador para e o da tela anda, o jogo perdeu um quadro.
- **Lentidão** ✓: o nosso console não cobra o tempo da placa de vídeo, então só aparece a que vem do processador. Em 72 pontos das fases, com botões automáticos, o jogo só para de 3 a 5 quadros nas portas de chefe, no aviso e nas cargas, e ali ele espera de propósito. A entrada do Wolfang não perde nenhum. A exceção é o escurecimento da tela: `0x8002ACA8` e `0x8002AF6C` refazem as 8192 cores a cada quadro e tomam mais de metade do processador, e o jogo cai para 30 quadros por segundo durante meio segundo em todo Giga Attack.

## Imagem, widescreen e 120 fps (games/mmx6/src/mmx6_engine.c)

O motor é o do X5 (docs/context/mmx5-motor.md), descrito ao código comum (games/common/xps_*) por um XpsGame. O que mudou no X6:

- a cópia do cenário na memória tem 64 colunas, não 32, e as paletas dos quadrados começam em 0x7980;
- a lista de ordenação tem 32 lugares, e o HUD entra no lugar 5. No mesmo lugar há objetos do primeiro plano: as tarjas entram antes da primeira peça do HUD, senão eles sumiriam;
- os chefes e as salas curtas têm a beirada do mapa à vista, então ali a tarja continua (`room_bars`);
- quatro fundos são um desenho do tamanho da tela, sem nada dos lados no mapa: a chuva da Inami Temple e uma sala do Museum e Inami secreto se repetem, o túnel da Weapon Center e a sala secreta dela continuam espelhados;
- o fundo que acaba dentro da margem continua espelhado, como no X4 e no X5 (docs/context/mmx4-motor.md, "Widescreen"). Acontecia no começo de quase toda fase.

Nas 23 áreas, o meio da imagem larga é idêntico à imagem original e nenhum quadrado das margens está errado. Começando num ponto de retorno por atalho de teste, o fundo pode vir embaralhado: o jogo carrega ali outro conjunto de desenhos, e o atalho não. Não é defeito da imagem larga.

## Roda de armas (games/mmx6/src/mmx6_wheel.c)

A troca é a do próprio jogo: `0x8003DD6C` (X) e `0x8003DBDC` (Zero) leem L1 e R1. O Zero escolhe cinco: Hyoroga, Rakukojin, Yammar Option, Guard Shell e Rekkoha. A procura do jogo não dá a volta, então a troca parte do tiro normal (`from_buster`). Os ícones são os do HUD (`0x80071DBC`), que no X6 ficam no arquivo do personagem. O tanque das armas dá 6 de energia por vez.

## Ganchos (games/mmx6/src/mmx6_fix.c)

| Correção | Onde | O que faz |
|---|---|---|
| `reploids` | `0x8001E914`, `0x8001E1BC`, `0x8001E8CC` | morto e infectado voltam a "esperando" quando a fase recomeça. Dentro da mesma vida a anotação fica, para o relatório continuar certo |
| `lives` | `0x8001E914` | no começo da fase, no mínimo 2 vidas, ou 4 com o EX Tank (o que o Continue dá) |
| `exit` | `0x800331FC`, fim da montagem da pausa | mostra Exit Stage fora da introdução, das cenas e das telas, e troca a frase "You can quit if already cleared." por "You can quit at any time." |
| `parts` | `0x80013E8C`, a carga acabou | na escolha de fase, a tabela de espaços por rank (`0x800F0ED4`, de UH a D: 4 3 2 2 1 0 0 0) passa a ter 1 no lugar dos zeros |
| `maps` | `0x80017E24` | cinco pontas de espinho a menos na torre do Secret Lab 1 e uma plataforma no vão do Secret Lab 2-2 |
| `press` | `0x80035D38`, ação agachado | enquanto não couber em pé debaixo da prensa, o baixo conta como apertado |
| `dive` | `0x800350D4`, logo antes da rotina da ação do jogador | no Sentsuizan do Zero (ação 0x39, parte 1), soltar o ataque termina o golpe por `0x8003B114`, a mesma saída de quando ele bate na parede. A velocidade da descida continua |
| `shield` | `0x8002D868`, contato entre objetos | o Guard Shell encostado, que não faz dano, deixa de apagar a marca do último golpe |
| `blade` | `0x800315CC` | o tiro e o sabre carregados da Blade tiram pelo menos um ponto a mais que o meio carregado e o sabre comum. Onde o original já dá mais, nada muda |
| `falcon` | `0x800319EC`, `0x800315CC`, `0x800350D4` | o tiro carregado atravessa, com um golpe por inimigo; cima ou baixo no começo do dash (ação 0x23, parte 0) dá a velocidade vertical, e o jogo escolhe sozinho o desenho da diagonal, que está no disco |
| `errors` | `0x80013E8C`, `0x80021760`, `0x8001E1BC` | relatório (overlay 0x14): a Rekkoha volta à lista e os ícones de Speedster e Hyper Dash são destrocados; o nível do High Max e do Illumina sai do rank em todo começo de fase |
| `voices` | `0x8002048C`, `0x8003D014` | toca o nome do chefe quando ele aparece e a fala de vida baixa, uma vez, no golpe que deixa menos de um terço |
| `title` | `0x8001DEB8` | toca "Rockman X6" na tela de título |
| `fades` | `0x8002ACA8`, `0x8002AF6C` | as contas do escurecimento não gastam tempo do console (`xps_call_free`) |

## Magma Area refeita (games/mmx6/src/mmx6_magma.c)

Vale no modo Reforma, com `mmx6.reform.magma` ligada, a partir de quando a fase carrega. O que muda, e nada mais:

| Trecho | Original | Refeita |
|---|---|---|
| As duas primeiras salas | um anel em cada | dois vírus Nightmare em cada (o segundo, só do normal para cima) |
| Bifurcação | um anel em cada caminho | igual: é a única luta com ele |
| Poço | um anel no fundo, e o magma sobe fora da tela | sem anel: o magma sobe à vista, atrás do jogador |
| Travessia | um anel dentro do magma | sem anel: a maré cobre e descobre as três plataformas, com uma ilha a salvo no meio |

Como funciona:

- **Objetos.** Na carga da fase (`0x80013E8C`), a lista é copiada para `0x800F9800`, livre entre o código da fase e o do chefe, sem os três anéis e com os vírus; a lista fixa passa a ter só a porta. Os ponteiros ficam no executável, que não é relido: com a opção desligada, a carga seguinte devolve os originais. É por esse ponteiro que o módulo sabe se a fase em andamento é a refeita, e por isso estados gravados e rebobinar funcionam.
- **Ilha.** Seis por quatro blocos na tela 0x1D, entre a primeira e a segunda plataforma, postos na cópia de reserva do cenário (`0x80017E24`). Só monta se não houver nada sólido ali.
- **Magma.** É a terceira camada, que já traz o desenho: quatro quadros de animação lado a lado (x 960, passo 608, dez quadros cada), com a superfície na linha 1854. O gancho em `0x800293CC` a põe na altura certa a cada quadro. A altura e a maré ficam em dois campos dela sem uso (+0x2C e +0x2E).
- **Ritmo.** No poço, 1 pixel a cada 4 quadros perto dos pés do jogador (o do original), o dobro a mais de 64 pixels, e 2 por quadro a mais de 104, para não ficar para trás; no ar, essa distância tem um pulo a mais. Na travessia, 396 quadros baixo e um ciclo de 612.
- **O que o anel fazia sem se ver.** As portas depois de cada um só abrem com a marca `0x800CCEF6` (anel vencido); era a morte dele que soltava a câmera presa na porta do poço, apagava a segunda camada na travessia e a deixava na altura certa para a sala do chefe. O módulo faz as quatro coisas.
- **Portas.** Enquanto uma delas se mexe, o jogador não leva golpe (+0x61). No original não havia inimigo vivo ali, ou o anel segurava o jogador.

O estado 8 da rotina do anel (+5 do objeto) é a morte dele; serve para testar as portas sem lutar.

## O resto da Reforma (30/12/2026)

Cada parte tem um nome (`mmx6_reform_names`), uma opção `mmx6.reform.<nome>` e uma chave no `psx-run` (`--reform nome[,nome]`). Tudo entra em `0x800142CC`, a volta de uma chamada no fim da carga da fase, quando código, objetos, telas e a cópia de reserva já estão na memória, e só se o que está lá for o do disco original.

- **Tabelas de uma fase** (mmx6_stages.c): registros trocados, retângulos de blocos copiados de outro ponto da mesma fase e palavras do overlay. O jogo relê tudo do disco na carga seguinte.
- **Números do executável** (mmx6_numbers.c): não são relidos, então a carga seguinte os devolve quando a parte está desligada.
- **Comportamento**: mmx6_rules.c (prensa e portais), mmx6_rescue.c e mmx6_nightmare.c.

| Parte | O que mexe |
|---|---|
| `amazon` | fase 01: ilha no fosso (blocos), chão na descida às cegas, objetos 64 e 82 fora |
| `north` | fase 02: neve em dois fossos, duas passagens abertas; fase 13-1: uma passagem |
| `recycle` | `0x80047460`, a prensa parada: 26 quadros antes de descer, som (banco 2, 0x22) e tremor. Da nota à batida são 105 quadros, e a batida cai no mesmo quadro do original |
| `museum` | `0x800293CC`: escolhe a linha da tabela de portais (`0x800F5644`, 12 linhas de 4 salas) com mais Reploids por resgatar |
| `inami` | fases 06 e 15-1: chuva a cada 360 quadros em vez de 180, para em 1 de vida; alvos com 8 de vida em vez de 16; fase 06: seis retângulos de espinho do teto a menos |
| `laser` | fase 16-0: piso contínuo no nicho dos Reploids 105 e 106 |
| `labs` | fase 12: a terceira prensa para 32 pixels acima do chão. São três coisas que andam juntas: o desenho (camada 1), o teto que empurra (a instrução em `0x80047224`, 0x831 para 0x811) e as oito caixas sólidas da lista fixa |
| `rescue` | o vírus só pode agarrar 360 quadros depois de o Reploid aparecer; infectado vencido volta em 40 quadros, no lugar dele, e não é pego de novo |
| `nightmare` | `0x8001E1BC`: o efeito da fase (+0x43A) só fica com a arma que o enfrenta; almas em dobro (`0x800409AC` e `0x80042998`); os 16 tons do Dark vão até 4 em vez de 15, ou 1 com a Ray Arrow em punho |
| `bosses` | tabelas do High Max (`0x8007523C` em guarda, `0x800752DC` aberto) e a vida de seis chefes |
| `ranks` | `0x8006D624`: UH 9999 para 4000, PA 5000 para 2000 |

Vida de base dos chefes, antes e depois (o nível do chefe soma até 8 ou mais por cima): anel 128 e 80; Yammark 32 e 40; Scaravich 40 e 48; Mijinion 48 e 38; Nightmare Mother 116 e 72; Gate 48 e 32.

O que se descobriu para isso ✓:

- **Nightmare.** Os efeitos são numerados como a fase de onde vêm, que é também o número da arma dela: 1 Bug, 2 Ice, 3 Fire, 4 Iron, 5 Cube, 6 Rain, 7 Mirror, 8 Dark. +0x60 da partida tem um bit por arma, na mesma ordem. O efeito guardado para cada fase está em `0x800CD038 + fase`; o que vale na fase em andamento, em +0x43A.
- **Escolha de fase.** Estado 4 da partida, +1 igual a 4 enquanto o cursor anda; +0x27 é o cursor, na ordem 1, 6, 7, 2, 3, 8, 4, 5.
- **Reploid.** Cenário tipo 4, rotina `0x8004F834`. +4: 0 nasce, 1 espera, 2 a 5 resgatado, 6 infectado, 8 sai; +7: 1 o vírus pode ir atrás, 2 agarrado; o infectado tem 13 de vida em +0x5C.
- **Portais.** Cenário tipo 3, subtipos 1 a 4; +0x30 da partida é a linha sorteada e +0x31, quantos sorteios já houve. O portal não funciona com o jogador invencível (+0x61), o que engana um teste.
- **Prensa.** Além de empurrar por `0x80046E14`, ela leva caixas sólidas (cenário tipo 9, subtipo 2, meia altura 96), que ficam na lista fixa da fase. Mudar só uma das duas esmaga o jogador com a prensa longe.
- **High Max.** Um golpe forte o deixa aberto por 121 quadros. No original, 1800 quadros de tiros carregados não tiram nada.

O aviso do Nightmare (mmx6_notice.c) e as páginas de antes e agora (mmx6_pages.c, um item `MENU_ITEM_READ` do core/ui/menu) são do hub: o jogo não sabe deles. Ao mudar uma parte, mude a página dela.

### Testado

Só no `psx-run` e no hub sem ninguém jogando:

- 23 de 23 áreas com o X e com o Zero, 900 quadros cada, com `--fix all --reform all`; com tudo desligado, nenhuma divergência do interpretador;
- `amazon`: robô atravessa os trechos mudados. `north`: X e Zero passam pelas três passagens, fechadas no original;
- `labs`: agachado, o personagem aguenta o ciclo inteiro. Um robô de busca leva o X e o Zero, sem peças, de uma ponta à outra da prensa em cerca de 1100 quadros. No original, em 330 quadros, os dois só sobreviviam pendurados no primeiro fosso;
- `museum`: os portais 1, 2 e 3 levam às salas onde falta gente; o 4 não foi tocado;
- `inami`: a chuva para em 1 de vida, e o alvo cai com 3 tiros em vez de 6. `laser`: só pela imagem;
- `rescue`: o infectado vencido volta e é resgatado. `nightmare`: sem a arma o efeito não aparece, com ela aparece, e a alma de 4 vale 8;
- `bosses`: a vida na luta, para cinco chefes e o anel; High Max de 48 para 30 em 1800 quadros de tiro carregado (só com o X: os golpes do Zero vêm da tabela, sem luta). `ranks`: só os números, sem jogar até o Zero Nightmare.

**Onde pôr um gancho:** só no começo de uma rotina ou no endereço para onde uma chamada volta. No código gerado, os desvios de dentro de uma rotina não passam pela tabela, e um gancho no meio nunca dispara.

Os ganchos têm que ficar no executável. O hub descarta no começo os que caem em rotinas que ainda não estão na memória, e as dos overlays (golpes do Zero, chefes, menus) só chegam depois. O `psx-run` com `--load` não mostra o problema, porque o estado gravado já tem o overlay: a prova final é sempre no hub. Se ele escrever "ganchos em rotinas mudadas" sem patch nenhum, é isso.

`parts` e `maps` conferem o que está na memória antes de escrever: com um mod que já mudou aquilo, não fazem nada.

O `title` fica desligado mesmo no modo Corrigido, porque diz o nome japonês numa tela que mostra o americano. O `shield` também, porque o erro ajuda o jogador: com o escudo encostado, um golpe de sabre tira 32 de vida em 8 quadros, em vez de 4.

## Como testar

    python games/mmx6/scripts/compare.py --disc <disco> --who x --frames 300
    python games/mmx6/scripts/compare.py --disc <disco> --view --extra "--fix all"
    psx-run <disco> --native 1 --fix reploids,maps ...
    psx-run <disco> --native 1 --reform magma,bosses ...
    python games/mmx6/scripts/compare.py --disc <disco> --view --extra "--fix all --reform all"

O primeiro compara o código gerado com o interpretador, com tudo desligado. Resultado em 30/12/2026: 23 de 23 áreas com o X e 23 de 23 com o Zero, sem nenhuma divergência.

As correções foram provadas em pares, com e sem, a partir do mesmo estado gravado:

- `reploids`, `lives`, `exit` e `parts`: pelos valores na memória e pela tela;
- `maps`, Secret Lab 1: um robô que só pula e anda, com o X sem peça nem armadura, sobe a torre inteira; no original, nenhuma de 120 tentativas passa do primeiro degrau;
- `maps`, Secret Lab 2-2: o X chega à plataforma com um pulo simples e ao outro lado com pulo e chute na parede;
- `press`: X e Zero, nas duas fases. No original, soltar o baixo mata; com a correção, o personagem levanta sozinho quando a prensa sobe. Em pé debaixo dela, continua morrendo;
- `dive`: um toque de 4 quadros no ataque leva o Zero até o chão no original; com a correção, ele volta a cair 2 quadros depois de soltar. Com o botão segurado, o golpe é idêntico ao original, quadro a quadro.

- `blade`: tiro carregado de 5 para 8 (o meio carregado tira 7). O sabre carregado usa a mesma conta, mas não foi exercitado;
- `falcon`: diagonal para cima e para baixo; o dash reto e o dano por inimigo continuam iguais aos do original;
- `errors`: o relatório do Zero mostra "You got the REKKOHA !"; o nível do chefe sai certo com três ranks. A troca dos dois ícones não foi vista na tela;
- `voices` e `title`: pela diferença do som gravado, com e sem; os oito chefes, X e Zero;
- `fades`: de 17 quadros perdidos por Giga Attack para nenhum, com Falcon, Blade e Zero.

`press`, `dive`, `exit`, `falcon`, `errors`, `fades` e a fala dos chefes foram provadas também dentro do hub, com o modo Original e o Corrigido. As outras, só no `psx-run`, com os mesmos ganchos.

A Magma Area refeita foi provada por robôs que só andam, pulam e dão dash, sem atirar, com o X e o Zero sem peça nem armadura:

- poço, do fundo e do caminho de cima, até a porta do alto, com os inimigos; o X também com os insetos do Nightmare e as correções ligadas. Subindo sem parar, o magma fica no máximo 4 segundos fora da tela;
- travessia, do beiral de entrada à terceira plataforma num só ciclo da maré, e dali à sala antes do chefe (17 de 40 tentativas ao acaso com o X, 30 com o Zero);
- por atalho de teste (posição do jogador ou morte do anel escritas na memória): os dois anéis da bifurcação e as portas até o poço; as portas das duas primeiras salas e a da sala do chefe, com as camadas iguais às de quem recomeça ali;
- morrer no poço e na travessia e recomeçar; trocar de fase e voltar, com a opção ligada e desligada; carregar a fase dentro do hub nos três modos;
- em 426 pixels de largura, com o quadro do meio dos 120 fps.

O poço de descida entre a primeira porta e a segunda sala não mudou, e o robô não sabe descê-lo. Ninguém jogou a fase inteira.

Não se confirmou: a arma especial que no ar sairia como dash (F2). Em 162 pulos, com as nove armas e três formas, só a Ground Dash vira investida, que é o que ela faz.

Para levar ao hub um estado do `psx-run`, basta pôr na frente dele o cabeçalho do hub: `MHPS`, versão (3), tamanho e zero, quatro campos de 4 bytes.
