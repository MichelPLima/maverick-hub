# X4: console, motor e ganchos das melhorias

Estado em 30/12/2026. Disco base: Mega Man X4 (USA), SLUS-00561,
games/mmx4/config/rom.toml. É o primeiro jogo de PlayStation do hub: nada do
motor dos jogos do SNES vale aqui. O X5 usa o mesmo motor do X4 em outros
endereços (docs/context/mmx5-motor.md), e o que serve aos dois está em
`games/common/xps*`; em `games/mmx4/src` ficam os endereços, as tabelas e o que é
só dele.

Os endereços foram achados com o psx-run (RAM, capturas, trajetos) e conferidos
com os nomes da decompilação sozud/mmx4 (AGPL-3.0) e do RetroPortingToolKit
(PolyForm Noncommercial). As duas serviram só de leitura; nenhum código veio
delas.

## O console (backends/psx)

- `Psx` (psx.h) é o console inteiro numa estrutura sem ponteiros: o save state e
  o rebobinar copiam os primeiros `PSX_SAVE_BYTES` dela.
- Não há BIOS. As chamadas do kernel são refeitas em alto nível em psx_bios.c, e
  o usuário não precisa fornecer arquivo nenhum além do disco.
- O código do jogo roda no C gerado por tools/recompiler/psx_recomp.py ou no
  interpretador (psx_cpu.c), com o mesmo resultado, ciclo a ciclo. Os dois
  devolvem o controle ao laço com o próximo endereço em `pc`; nenhuma rotina
  gerada chama outra direto. Por isso dá para trocar qualquer uma por um gancho
  ou devolvê-la ao interpretador, e o save state funciona em qualquer ponto.
- O executável inteiro foi gerado: 5.439 rotinas e 188.807 instruções. O jogo não
  carrega código do disco depois do começo.
- `psx_gen` guarda o CRC-32 dos trechos de cada rotina. Ao ligar, ele compara com
  o que está na RAM: com uma tradução, só as rotinas mudadas (e os ganchos delas)
  saem da tabela. Ver docs/context/mods.md. Só um trecho do código muda com o jogo
  rodando: a biblioteca da Sony copia as três instruções de 800EDB2C para o kernel
  ao ligar o controle e põe no lugar o que havia lá. Ninguém o chama depois.
- `psx_scene` desenha as imagens à parte: a larga, a do meio dos 120 fps e o mapa
  de códigos dos aprimoramentos visuais. A VRAM e o resto do console ficam iguais
  aos do original.

## Ganchos

`xps_hook(tabela, endereço, função, &original)` (games/common/xps.h) troca a entrada
de uma rotina. O gancho termina com `xps_original`, ou chama a rotina inteira com
`xps_call` e continua depois. Duas regras:

- a rotina gerada olha `p->pc` para saber por onde entrar: ele tem que ser o
  endereço dela;
- depois de um `xps_call`, a0 a a3 já foram mexidos: refaça antes de chamar outra.

O que não muda o jogo (observar o quadro, desenhar as margens) fica em
xps_view.c e roda sempre que há imagem à parte. O que muda fica nos outros
arquivos e só age com a opção ligada.

## Variáveis

`engine_obj`, em 0x801721C0:

| Desloc. | O que é |
|---|---|
| +0 | estado (tabela abaixo) |
| +1 | jogando: 0 normal, 2 pausa |
| +0xC, +0xD | fase e trecho |
| +0x1C | jogo travado (cena, diálogo) |
| +0x1D | ponto de retorno |
| +0x1F | HUD na tela |
| +0x20 | objeto do chefe |
| +0x24, +0x25 | barra do chefe ligada; retrato dele |
| +0x37 | armadura secreta |
| +0x43 | personagem: 0 X, 1 Zero |
| +0x44 | vidas |
| +0x45, +0x46 | vida no ponto de retorno; vida máxima |
| +0x47, +0x48 | partes da armadura; tipo do braço (2 = tiro de plasma) |
| +0x49 | energia das 16 armas |
| +0x59 | chefes vencidos: bit 0 Web Spider, Frost Walrus, Split Mushroom, Magma Dragoon, Jet Stingray, Cyber Peacock, Storm Owl, 7 Slash Beast |
| +0x5A (u16) | byte baixo: corações; bits 12 a 15: sub-tanque 1, sub-tanque 2, tanque de armas (0x4000), EX |
| +0x5C | os três tanques (bit 7: tem; o resto, energia até 0x20) |
| +0x5F | história: 1 depois da apresentação, 2 depois da Sky Lagoon, 3 normal, 4 depois do Memorial Hall, 5 a 10 o fim do jogo |

Estados (+0): 0 reinício, 1 escolha do personagem, 3 base e seleção de fases, 4
carga da fase, 5 apresentação da fase, 6 jogando, 7 "YOU GOT", 8 MISSION FAILED, 9
MISSION COMPLETED, 0xA filme, 0xB final.

Fases: 0 Sky Lagoon, 1 Jungle (Web Spider), 2 Snow Base (Frost Walrus), 3 Bio
Laboratory (Split Mushroom), 4 Volcano (Magma Dragoon), 5 Marine Base (Jet
Stingray), 6 Cyber Space (Cyber Peacock), 7 Air Force (Storm Owl), 8 Military Train
(Slash Beast), 9 Memorial Hall, 10 Space Port, 11 e 12 Final Weapon.

Último ponto de retorno dos dois trechos de cada fase, de 0 a 12: (3,3), (5,6),
(5,4), (4,4), (2,4), (1,2), (6,2), (3,4), (3,4), (1,0), (3,0), (2,3), (19,2).

**Ir para uma fase**: escrever fase e trecho e, de uma vez, 4 no estado (palavra
de 32 bits em +0). O jogo zera o ponto de retorno ao pedir a fase e só o lê no fim
da carga: ele tem que ser escrito a cada quadro até o estado virar 6.

Outros:

| Endereço | O que é |
|---|---|
| 0x80141BD8 | contador de quadros de jogo |
| 0x80173C70 | o que roda antes das fases: +0 tela (0 filme, 1 título, 7 fim de jogo), +1 passo |
| 0x80141BDC | transição de menu; +3 a escolha |
| 0x800F1D90 | progresso do "Continue", no formato do memory card |
| 0x800EE430 | botões escolhidos no jogo (16 x u16) |
| 0x800F43C8 | [13][2] listas de objetos de cada trecho, registros de 8 bytes |
| 0x801419B0 | três camadas de 0x54 bytes; x em +0xA, y em +0xE |

### Jogador (0x801418C8)

x em +0xA, y em +0xE (parte inteira), vida em +0x5C (bit 7: acabou de ser
atingido), botões em +0x7C (segurados) e +0x80 (apertados agora), arma em +0x93,
tipo do tiro em +0x94, carga em +0x9B e +0x9C, tempo de carga em +0x9D, armadura em +0xA6 e +0xA7, energia das armas em +0xA8 (cheia: 0x30; a 0 é o
Giga Attack), armas ou técnicas em +0xB9, entrada travada em +0xC3, veículo em
+0xC5. O veículo fica em 0x80173A30 (tipo 0 a moto, 1 a armadura de combate).

### Objetos

Todos começam com: +0 ativo, +1 tipo, +2 subtipo, +3 na tela, +4 estado, +0xA x,
+0xE y, +0x14 camada (negativo: posição já na tela).

| Endereço | Quantos x tamanho | O que é |
|---|---|---|
| 0x8013BED0 | 48 x 0x9C | inimigos, chefes e partes da fase |
| 0x8013E470 | 2 x 0x50 | brilho da carga em volta do X |
| 0x8013E510 | 32 x 0x70 | explosões, poeira, brilhos: não batem em nada |
| 0x8013F328 | 32 x 0x9C | tiros dos inimigos |
| 0x801406F8 | 16 x 0x9C | tiros e golpes do jogador |
| 0x80141AB0 | 3 x 0x60 | rastro do dash (do próprio jogo) |
| 0x80142F98 | 32 x 0x30 | gatilhos e efeitos de fase, nunca desenhados |
| 0x801435B0 | 32 x 0x60 | figuras sem textura: raios, luzes, faixas |
| 0x80165A30 | 32 x 0x8C | itens |
| 0x80169CB8 | | peças do cenário que se movem |
| 0x80173CA0 | 64 x 0x60 | diversos |

## Imagem

A tela tem 320 x 240 pixels, e duas telas se alternam na VRAM. As primitivas saem de
quatro reservas por tela: objetos, quadrados do cenário, peças do HUD e barras de
energia. Cada rotina de desenho é um gancho que anota onde começa a escrever; o dono
de uma primitiva é a última anotação antes dela. Dali saem quanto ela andou (120
fps), se é HUD (widescreen) e que código leva no mapa (aprimoramentos visuais).

| Rotina | Desenha |
|---|---|
| 0x80024334 | figura de um objeto |
| 0x80024920, 0x80024B9C | quadrilátero liso e em degradê |
| 0x8002588C | o jogador e as partes da armadura |
| 0x80026AA0, 0x80026CEC | camada do cenário; blocos soltos |
| 0x80025188, 0x80025588 | peça do HUD; barra de energia |

## Widescreen

- **Imagem** (xps_view.c): o jogo desenha 21 x 16 quadrados de 16 pixels por
  camada. Os que faltam nas margens são lidos do mapa da fase com a conta que o jogo
  faz ao rolar, e entram na lista de ordenação junto com a camada. Conferência: os
  quadrados da tela original refeitos assim são os do jogo (`psx-run --wide`).
- **Objetos** (xps_wide.c): cinco rotinas respondem "está na tela?" com folgas
  diferentes (0x8002B160, B1E8, B288, B318 e B3C0), mais a dos quadriláteros
  (0x800D46F4). A folga dos lados cresce com a margem.
- **Surgimento**: 0x80028FEC varre a lista da fase e cria o que está num retângulo.
  São duas varreduras: a dos objetos, contada da beira da tela larga, e a dos
  gatilhos (registro tipo 3: travas de câmera, música, portas), no lugar original.
  Os holofotes da Sky Lagoon têm lista própria (0x800B6EB4).
- **Tarja**: colunas pretas onde o mapa acaba, além dos limites da câmera e ao lado
  da torre da Bio Laboratory, que é uma figura da largura da tela original.
- **Fundo que acaba antes** (`find_ends`): o fundo anda mais devagar que o cenário e o
  mapa dele acaba antes. No começo de quase toda fase do X4, do X5 e do X6 as margens
  mostravam o vazio, com até 64 pixels. Agora ele continua espelhado até a beira.
  Condições: a camada anda em outro passo que a 0, cobre a metade da tela original desse
  lado, o mapa da fase chega até ali e não há outro fundo atrás. No mesmo lugar da lista
  de ordenação, a camada de número maior fica atrás.
- **HUD** na beira da tela larga; `mmx4.widescreen.hud = center` devolve ao lugar.

A janela em 16:9 pede 53 pixels de cada lado.

Aparecem de repente dentro da tela, e ficaram como estão: alguns objetos diversos
(tipos 20 e 40), o efeito 13 e o par tiro 56 e diverso 55.

## 120 fps

A imagem do meio é o quadro desenhado de novo com cada primitiva andando metade do
que andou desde o anterior: objetos pela posição, cenário pela rolagem da camada. O
par de um objeto é o de mesmo endereço e tipo. Mais de 32 pixels num quadro não é
movimento, é troca de lugar, e a primitiva fica onde está. Camadas que rolam sem
fim dão a volta numa faixa de blocos, e a volta é descontada.

O que andou um número ímpar de pixels para em meio pixel, como nos jogos do SNES
(docs/context/mmx1-120fps.md, "Meio pixel"). Os movimentos do meio (`mid_x` e `mid_y`
de `PsxPrimMove`, `mx` e `my` no xps_view.c) são em meios pixels. `PSX_VIEW_MID`
arredonda para baixo; se o quadro tem alguma coisa em meio pixel
(`PsxSceneFrame.halves`), a cena desenha também as vistas arredondadas para cima, na
horizontal, na vertical ou nas duas, e `psx_scene_detail` intercala tudo.

Conferência: `psx-run --mid-check` compara o meio com movimento zero com o quadro
do jogo.

## Dificuldade

mmx4_diff.c e xps_diff.c, com os níveis de docs/context/mmx1-dificuldade.md.

| Rotina | O que faz |
|---|---|
| 0x8002D9BC | encostou em algo que machuca (dano em +0x60 do objeto) |
| 0x80036470 | dano direto, sem objeto: agarrões |
| 0x8002DE30 | um tiro acertou um objeto: a tabela em +0x58 dá, por tiro, a reação e o dano |

A armadura do corpo corta o dano em dois terços antes da conta. A moto divide a vida
com o jogador; a armadura de combate tem a dela, e no Pesadelo ela não morre com um
golpe só.

## Roda de armas

xps_wheel.c, com o que é do X4 em mmx4_wheel.c. A troca é do próprio jogo: na rotina que lê L1 e R1 (0x80036F50), o
pedido entra como "próxima arma" com só a arma pedida disponível. Os tanques repetem
a tela de pausa, uma unidade a cada dois quadros, na rotina 0x80021340. A roda tem as
oito armas e o X-Buster, um tanque de vida e o tanque de armas. O Zero só tem os
tanques. Ver docs/context/roda-de-armas.md.

## Do liga até uma fase

mmx4_start.c leva o console recém-ligado até a seleção de fases ou até um ponto de
retorno, pelo caminho do "Continue" do fim de jogo: pula o filme, escreve o progresso
em 0x800F1D90 e põe o jogo no passo em que a escolha já foi feita. É usado para
carregar o salvamento automático e pelo treino. Leva uns 1.400 quadros, rodados sem
imagem e sem esperar a tela: a perto de 2 ms por quadro neste PC, uns 3 segundos.

## Carregamento rápido

As telas "Now Loading" duram perto de 750 quadros. Com `mmx4.fast_load`, enquanto o CD
está lendo e o som está mudo, o laço roda quadros sem esperar a tela, por até 13 ms de
cada vez. O jogo vê o mesmo CD, na mesma velocidade: só o relógio de quem joga anda
mais.

## Vibração

xps_rumble.c, com a tabela de mmx4_rumble.c, olha a RAM depois de cada quadro: dano (também no veículo), tiro meio
carregado, carregado e de plasma, arma carregada, Nova Strike, morte e explosões.

## Aprimoramentos visuais

As contas são as dos jogos do SNES (core/video/glow_fx) e a parte comum do PlayStation
é backends/psx/app/psx_glow. xps_glow.c, com as listas de mmx4_glow.c, diz o que é cada pixel, por um código de um
byte:

| Código | O que é |
|---|---|
| 0 | tela limpa |
| 1 a 6 | camada 0 a 2, atrás e na frente dos objetos |
| 7 a 0x1F | cenário aceso: uma regra do catálogo em uso |
| 0x20 a 0x7F | objetos |
| 0x80 a 0xFF | objetos que são luz, e o personagem: marcam mesmo translúcidos |

- **Objetos que são luz**: tabelas por tipo (`k_main_lit`, `k_visual_lit`...). Nos
  tiros dos inimigos a lista é a dos que não brilham (lâminas, bombas, gelo, mísseis).
  Levantadas com `compare.py --view --extra "--objects pasta/{name}"`, que recorta uma
  imagem de cada tipo que aparece.
- **Cenário que brilha**: `k_scenery`, por fase, trecho, camada e paleta (0x7900 +).
  Os quatro números são luminância mínima, saturação mínima, ganho do brilho e quanto
  ilumina em volta. Para achar uma paleta: `psx-run --vram` e um mapa das que a camada
  usa. A lava tem ganho menor, porque ocupa a tela toda.
- **Planos** (`k_near`): camadas 1 e 2 que andam junto com a 0 são o mesmo terreno. As
  outras são o fundo distante, que a profundidade desfoca e a sombra não alcança.
- **Sombra**: do X ou do Zero, e do veículo.

O rastro do dash não existe como opção: o X4 já desenha o dele.

Custo no PC, por quadro: 1,6 ms sem nada, 2,85 ms com todos os efeitos e 4,5 ms com
efeitos, widescreen e quadro do meio.

## O que não se aplica

- **Sprites sem limite**: a GPU do PlayStation não tem limite por linha.
- **Sem lentidão**: nas fases percorridas o jogo não perde quadros.
- **MSU-1**: a música é sequenciada (SEQ e VAB), e não há pacotes para ela.
- **Itens da fase** na margem do widescreen: não foi feito.

## Comparação

`games/mmx4/scripts/compare.py` roda o código gerado e o interpretador lado a lado, em
todas as fases, com botões automáticos, e exige o mesmo estado em todos os quadros
(CPU, RAM, VRAM, som, relógio). Em 29/12/2026: 0 divergências nas 24 entradas de fase
com o X e nas 24 com o Zero.

Isso prova que a tradução para C é fiel ao interpretador daqui, não que o console daqui
é fiel ao de verdade. Para isso serve a parte seguinte.

## O console daqui e o de verdade

`tests/psx/ps1_tests.py` roda o [ps1-tests](https://github.com/JaCzekanski/ps1-tests)
(MIT; build 158), programas pequenos com o resultado gravado num PlayStation de verdade.
Em 29/12/2026:

| Parte | Resultado |
|---|---|
| GTE | 1.150 de 1.150 contas iguais |
| GPU: triângulo, quadrilátero, retângulo, recorte, espelhamento, interpolação e transbordo de textura, cópia, máscara, página | idêntico, pixel a pixel |
| GPU: transparência | idêntico na área do teste (320 x 240); em volta, a foto do console tem restos de outro programa |
| GPU: linhas | idêntico, menos uma linha cuja cor o teste não define |
| MDEC (filmes), por DMA, como no X4 | mesma imagem, com o arredondamento de dentro do chip um pouco diferente: em 15 bits, um pixel em cada cinco muda em um tom; em 24 bits, 29% das componentes mudam em 1 a 4 níveis de 256 |
| MDEC lido pelo registrador (o X4 não usa) | o teste não termina: espera um aviso depois da última palavra, e a última faixa não aparece |
| DMA: controle (dpcr) | igual |
| DMA: lista vazia (otc) | 13 de 15: aqui o processador não para enquanto o DMA trabalha |
| SPU: memória | 7 de 9: os outros dois medem o tempo, e a transferência daqui é mais rápida |

Os testes acharam erros de verdade, corrigidos no mesmo dia: 300 contas do GTE, o passo
de cor e textura dos triângulos (12 bits de fração, a partir do vértice da esquerda), o
retângulo espelhado (começa em `u | 1`), o fim de bloco e o arredondamento do MDEC e um
DMA que se perdia quando pedido em cima do anterior.

**O que não é imitado**, e aparece nos outros testes: o tempo exato do barramento
(cdrom/timing, cpu/access-time, dma/chopping, gpu/bandwidth, timers), a memória interna
das paletas (gpu/clut-cache: 919 pixels), código rodando de dentro dos registradores e a exceção de
coprocessador desligado. O X4 não depende disso nas fases percorridas.

**Falta** a comparação com um emulador de fora rodando o próprio X4, que a regra do
projeto pede: não há BIOS nesta máquina, e um emulador que a dispense também refaz o
kernel do seu jeito. Os testes de hardware cobrem o GTE, a GPU, o vídeo e o DMA; o
kernel, o CD e o som foram conferidos só pelo jogo rodando.
