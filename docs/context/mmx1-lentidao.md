# X1: lentidão e overclock

Estado em 16/12/2026. Opção `mmx1.overclock` (padrão off), menu Melhorias >
Sem lentidão.

## De onde vem a lentidão

O escalonador do X1 (docs/context/mmx1-escalonador.md) espera o NMI girando
em $8080A1 (`LDA $0B9D; BEQ`). Quando a lógica de um quadro não termina antes
do NMI, o quadro lógico fica para o seguinte: o jogo anda mais devagar. Para
contar, compare $0B9E (NMIs) com $0B9B (quadros lógicos), os dois de 8 bits.

Medido no primeiro passeio de carrinho da fase do Armored Armadillo (estado
scratch/states/armadillo_start_3699.sav, direita do 4200 ao 4800 e pulo no
carrinho do 4350 ao 4370), quadros 4300 a 4800:

| Configuração | Quadros perdidos |
|---|---|
| original | 11 |
| widescreen | 47 (mais objetos vivos na margem) |
| widescreen + overclock 2x ou 3x | 0 |

O último passeio de carrinho da fase, onde o usuário viu a lentidão mais
forte, não foi medido: não há trajeto até lá com widescreen (o checkpoint 1,
$1F81 = 1, começa no x 8016 e o primeiro fosso com espinhos derrubou todas as
tentativas da busca automática).

## Overclock

backends/snes/snes_overclock.c troca os handlers de leitura, escrita e
espera da CPU do LakeSnes (o `Cpu` guarda ponteiros para eles; o submódulo não
muda). Cada acesso custa 1/F dos ciclos de verdade (o resto fica guardado para
o próximo); o DMA recebe os ciclos inteiros. A PPU, o som, as interrupções e o
DMA seguem o tempo do console, então o NMI e a IRQ chegam na mesma linha. A
CPU faz F vezes mais trabalho por quadro. WAI/STP e o laço de espera do jogo
(marcado com `snes_overclock_set_idle`, $8080A1 a $8080A6 no X1) andam no tempo
normal: sem isso a espera giraria F vezes mais instruções à toa.

Fator 3 no X1 (`MMX_OVERCLOCK=N` troca, para testes). Custo no PC: a emulação
foi de 8,9 para 9,1 a 9,6 ms por quadro no passeio do carrinho, com 2x ou 3x.

Efeitos: o descompressor de segundo plano (slot 6) também termina antes, então
as telas carregam mais cedo e os trajetos gravados deixam de valer (o
intro_full.pad se perde). A comparação por quadro roda sem overclock (o
`--compare` não o liga). Só vale para código na CPU emulada; com a
recompilação ligada, as rotinas recompiladas contam os próprios ciclos.

## Falta

- Ver o último passeio de carrinho da fase do Armored Armadillo no Odin.
- Medir o custo num aparelho.
