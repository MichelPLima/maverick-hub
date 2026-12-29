# X1: salvamento automático e save state

Pedido do usuário em 16/12/2026: salvamento automático, com o disquete no
canto superior direito, a cada item especial e a cada fim de fase, e uma
opção de save state. Decidido com ele: o salvamento guarda só o progresso,
como a senha, e carregar volta à seleção de fases (o item pego fica salvo
mesmo saindo da fase); carregar fica no menu de pausa. O save state tinha um
lugar só; desde 24/12/2026 tem seis e há o rebobinar (pedido do usuário). Vale
para os três jogos do SNES; o X4 está em "X4", no fim.

## Salvamento automático

`mmx1.autosave` (padrão off; menu Melhorias). Código em
games/common/mmx_save.c (comum ao X2; endereços em mmx1_game.c); arquivo `mmx1-progresso.txt` na pasta de dados
do usuário (texto: armadura e sub-tanques, corações, chefes, introdução).

O que é guardado é o que a senha guarda:

| Valor | RAM |
| --- | --- |
| armadura (bits 0-3) e sub-tanques (4-7) | $1F99 |
| corações | $1F9C |
| chefes vencidos | bit 6 de $1F88 + 2k (arma k, k = 0 a 7) |
| introdução concluída | $1F9B ($10) |

Grava quando um desses muda com $00D1 = 2 neste quadro e no anterior: ao
pegar coração, sub-tanque ou cápsula, e ao vencer um chefe (o bit da arma
liga no fim da luta, com $00D3 = 8). O jogo novo ($8094E7 zera tudo) e a
senha escrevem o progresso com $00D1 = 0, e isso não grava. Se o progresso
novo não tem tudo o que o arquivo tem (jogo novo, outra senha), o arquivo
anterior vira `mmx1-progresso.txt.bak` antes.

As fases do Sigma ($1F7B) e o Hadouken ($1F7E) não entram, como na senha.

### Carregar

Menu de pausa, "Carregar jogo salvo" (funciona com a opção desligada, se
houver arquivo). Reinicia o console (`snesrecomp_reset`) com o carregamento
armado, e três ganchos agem só enquanto ele está armado:

- $80810C (a tarefa dorme A quadros): A = 1, para a abertura passar rápido.
- $80863B (na abertura, a pergunta "botão apertado?"): vai para $808695, a
  saída da abertura por botão.
- $8086A9 (`JMP $8C4E`, o título): vai para $80932B, o caminho da senha
  aceita: desmonta o título e chama a tela da senha.
- $809341 (`JSR $EE85`, a tela da senha): escreve o progresso e segue em
  $809344, que põe $00D1 = 2 e vai para o laço principal; como $1F9B não é
  zero, vem a seleção de fases.

O progresso é escrito como o decodificador da senha ($80F234-$80F2C7)
escreve: $1F99 e $1F9C; um sub-tanque vazio ($80 em $1F83 em diante) por bit
de $1F99 de 7 a 4; vida máxima $1F9A = $10 + 2 x corações; armas $40 nos
chefes vencidos; $1F7C = $40 com os oito; $1F98 = $40; duas vidas; $1F7A,
$1F7B e $1F7E zerados.

Pular a abertura inteira (de $808542 direto para $80932B ou para $808695)
deixa a tela preta para sempre na seleção ($00D3 = 1): alguma coisa entre
$808544 e $808628 é necessária. Pelo caminho acima, a seleção de fases
aparece uns 130 quadros depois do reinício (a tela de copyright passa).
Conferido do boot e no meio da fase do Armored Armadillo, com widescreen e
sem lentidão ligados.

### Pergunta no começo do jogo

Pedido do usuário em 18/12/2026. Com o salvamento automático ligado e um
arquivo válido, ao abrir o jogo (pelo hub ou pela linha de comando) aparece
"Jogo salvo encontrado", antes do primeiro quadro, por cima do hub:
"Carregar jogo salvo" (o rodapé resume o arquivo: chefes de 8, corações,
sub-tanques e peças da armadura, por `mmx1_save_summary`) ou "Começar do
início". Voltar (B, Esc) também começa do início; nada é apagado (o arquivo
só é trocado, com o .bak, quando o jogo novo gravar). Carregar faz o mesmo
que o menu de pausa (`load_saved_game`), logo no boot.

Não aparece em execuções de teste que dependem do boot (`--load-state`,
`--pad`, `--shot`, `--window-shot`, `--exit-frame`, `MMX_MENU_TEST`,
`MMX_STATE_AT`, `SNESRECOMP_PAD_SCRIPT`). `MMX_SAVE_ASK_TEST=arquivo.png`
força a pergunta, captura a janela e começa do início; com `:load` no fim,
carrega.

No menu de pausa, "Continuar" virou "Voltar ao jogo" (com a explicação
"Fecha o menu e o jogo segue de onde parou."): o usuário achou que era um
jeito de continuar o jogo salvo.

## Save state

Menu de pausa, "Salvar estado" e "Carregar estado": uma tela com seis lugares,
cada um com a imagem do momento, a fase e a data (core/ui/slots.c,
backends/snes/app/snes_slots.c). Trocar um lugar ocupado que não é o último
usado pede confirmação. F5 e F8 no teclado salvam e carregam direto no último
lugar usado (`<jogo>.state_slot`).

Arquivos na pasta de dados: `mmx1-estado.sav` (o lugar 1, o mesmo arquivo de
antes), `mmx1-estado-2.sav` a `-6.sav`; ao lado de cada um, `.img` (miniatura
de 128 x 112, fase e data) e `.msu` (um byte: o SPC está calado porque a música
vai pelo MSU-1). Ao carregar, a faixa do MSU-1 recomeça do início; gravado com a
música no SPC, ela continua lá.

Os dois (salvamento e estado) só existem com o jogo interpretado (`--recomp
off`, o padrão) e sem `--compare`: as tarefas em fibers não entram no save
state.

O disquete é desenhado pelo core (core/ui/save_icon.c, arte própria) por
cima da imagem do jogo, no canto superior direito, por 1,6 s e some em 0,4
s. Cabe acima da linha 12, onde começam os itens da fase no widescreen.

## Rebobinar

`game.rewind` (padrão off; menu Geral > Rebobinar). Segurar R no teclado, L2 no
controle ou o botão de setas acima do direcional, no toque. Um aviso no alto
mostra quantos segundos ainda dá para voltar.

backends/snes/snes_rewind.c guarda um estado a cada dois quadros, como
diferença (XOR + RLE) para o seguinte, num anel de 32 MiB: uns 5 KB por estado
e 0,05 ms por quadro nesta máquina, o que dá alguns minutos. Para isso o
statehandler.c do LakeSnes tem uma versão nossa que copia as memórias de uma
vez (backends/snes/lakesnes/statehandler.c).

O som cala enquanto volta. A música do SPC segue do ponto certo, porque o
estado inclui o SPC; a faixa do MSU-1 recomeça se a volta passou pelo começo
dela e segue de onde estava se não passou. No treino de chefes, voltar para
antes do golpe final desfaz a vitória ou a derrota, e não dá para voltar para
antes da luta.

Conferido nos três jogos em 24/12/2026: imagem, sequência do jogo depois de
voltar e som gravado, com e sem MSU-1 (`MMX_REWIND_AT`).
tests/snes/test_rewind.c compara byte a byte os estados devolvidos.

## X4 (29/12/2026)

- **Salvamento automático** (`mmx4.autosave`; games/mmx4/src/mmx4_save.c): guarda o
  que o memory card do jogo guarda, um arquivo para o X e outro para o Zero
  (`mmx4-progresso.txt` e `mmx4-progresso-zero.txt`). Grava ao pegar um item, vencer
  um chefe ou avançar na história. A pergunta do começo mostra os dois. Carregar
  reinicia o console e volta à seleção de fases pelo "Continue" do próprio jogo.
- **Memory card**: o do jogo funciona como no console, sempre ligado, e fica em
  `mmx4-card.mcr` na pasta de dados (o formato dos emuladores, 128 KB).
- **Save state e rebobinar**: as mesmas telas, teclas e opções. Funcionam com o código
  recompilado, que no X4 vem ligado. Um estado tem uns 4 MB; no rebobinar, cada um
  ocupa em média 11 KB.

## Falta

- Ver uma coleta de item de verdade gravando (nos testes a mudança foi feita
  com `MMX_RAM_POKE`; nenhum trajeto gravado pega item).
- MSU-1 depois de carregar o estado: não testado com um pacote.
- Android: sem F5/F8; só pelo menu.
- Rebobinar: custo não medido no Odin.
