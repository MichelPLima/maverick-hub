# Estado atual

Fase: 1 (X1 no desktop até a tela de título). A meta de boot até o título foi atingida, e o código recompilado já roda no gameplay da fase de introdução, conferido quadro a quadro contra a ROM. O que ainda falta na fase 1 está em "Próximo passo".

## Feito

- ROM base do X1: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está em games/mmx1/config/rom.toml.
- Repositório git iniciado. O trabalho está na branch fase1-rom-verify (a main tem só o commit inicial). Todo o trabalho de 14/12/2026 está commitado: a primeira parte em c1408b6 e a da tarde no commit seguinte.
- Build de desktop com CMake e o compilador da Microsoft (Ferramentas de Build do VS 2022). O passo a passo completo, inclusive os ciclos de geração, está em docs/build.md. O SDL2 2.32.10 fica em deps/, fora do git.
- core/util/sha256 (implementação própria) e core/launcher/rom_verify, com CLI em tools/rom-verify.
- third_party/snesrecomp é submódulo (MIT, com LakeSnes). Compila sem alterações.
- Executável mmx1 (games/mmx1/src/main.c): confere a ROM e roda no modo "timed" do snesrecomp.
  - Opções: --profile N, --recomp off|validate|on, --recomp-range a:b, --recomp-only arquivo, --fibers off|on, --compare N, --pad arquivo, --exit-frame N, --save-state N:arquivo e --load-state N:arquivo.
  - Uma lista vazia em --recomp-only quer dizer "nenhuma rotina".
- Feito em 14/12/2026:
  - **core/fiber**: troca de contexto, com backend win32 (CreateFiberEx) testado e ucontext escrito, mas não compilado. O teste fica em tests/core/test_fiber.c.
  - **backends/snes/task_fibers**: as rotinas geradas que cedem a vez rodam em fibers, e o yield original roda na CPU emulada. O desenho está em docs/context/mmx1-escalonador.md, seção "Fibers". Fica atrás de `--fibers on`, que vem desligado.
  - **backends/snes/frame_compare**: comparador por quadro no mesmo processo. Ele salva o estado, roda o quadro na ROM pura, restaura, roda o quadro recompilado e compara WRAM, VRAM, CGRAM e OAM. As máscaras do X1 ficam no main.c (pilha morta, descompressor do slot 6 e as temporizações de $0BA0 e do slot 6). Fica atrás de `--compare N`.
  - **tools/recompiler/bisect_compare.py**: bisseção em grupos com o comparador, em paralelo e com timeout por execução.
  - **tools/recompiler/autogen_ext.py**: `--extern`, para que um JMP para um ponto de troca vire chamada de cauda, e `--call-width propagate`, para que o M/X depois de JSR/JSL seja o que a rotina chamada devolve.
  - **build_gen.py --fibers**: gera também as rotinas que cedem a vez, marcadas como needs_fiber.
  - **Correções**:
    - pad_intro.sh: os START extras pausavam o jogo.
    - Banco do retorno de rotina interceptada.
    - Interceptação só com o M/X de entrada certo.
    - M/X depois de chamadas no gerador.
  - **docs/upstream/snesrecomp-propostas.md**: 7 propostas ao snesrecomp, com rascunho em inglês. Nenhum PR aberto.
  - **Licença do dizProjects**: não tem (registrado em docs/context/projeto.md). Serve só como referência de leitura.

- Feito na tarde de 14/12/2026 (ampliação da cobertura):
  - **backends/snes/pad_script**: script de controle lido de arquivo, sem o limite de 256 passos do snesrecomp (`--pad`). Os scripts antigos valem como estão: o mesmo estado no quadro 3000 com os dois.
  - **Save states** no mmx1: `--save-state N:arquivo`, `--load-state N:arquivo` (a contagem de quadros continua do N) e `--exit-frame N`. Conferido: o estado no quadro 6000 é idêntico com e sem o load no 3000.
  - **Trajetos** em games/mmx1/scripts/pads: `intro.pad` (o mesmo do pad_intro.sh, completo), `menus.pad` (OPTION MODE e PASS WORD) e `attract.pad` (sem entrada: as duas demos do modo de atração, uma fase interna e a mina do Armored Armadillo com a tela de armas).
  - **bisect_compare.py**: `--pad`, `--load-state` e minimização (ddmin) quando as aprovadas falham juntas (interactions.txt).
  - **build_gen.py**: rotina com M/X diferente entre profiles, ou contra a lista acumulada, vira MULTI-MX e fica em gen/multi_mx.txt. Antes valia a última largura, sem aviso.
  - **backends/snes/snes_call**: fallback próprio para o interpretador. O do snesrecomp empilhava um retorno sentinela além do retorno que o código gerado já empilhou; uma rotina interpretada que cedia a vez deixava a pilha da tarefa 2 bytes diferente da ROM. Era a causa da $80EFBE e da $80EE85. O fallback novo também adia NMI e IRQ para o laço temporizado e anda o contador da leitura automática do controle ao ler $4212. Acabaram os abortos do interpretador ($80:87B0, com o NMI preso em $80:819B) e as IRQs perdidas ($0BA0). O build_gen troca as chamadas no C gerado; versão da tabela 4.
  - **$80EFBE** saiu das exclusões.
  - **Comparador**: o frame_mask recebe a WRAM do início do quadro. Máscara do descompressor pela frente de escrita no banco $7F (a faixa fixa $7F0000–$7F7FFF dava falso positivo além de $7F8000); temporização do fim do laço do escalonador ($0B9D e $A0), do NMI na virada do quadro ($0B9E ±1) e do fim do descompressor ($F4). Detalhes em docs/context/mmx1-escalonador.md.
  - **docs/upstream/snesrecomp-propostas.md**: propostas 8 (NMI dentro do interpretador e $4212) e 9 (retorno sentinela). Nenhuma aberta.

## Resultado atual

- Profiles dos três trajetos: 437 rotinas distintas. A lista acumulada tem 406 (31 MULTI-MX fora, 8 delas antes geradas). O autogen gera 351, das quais 24 cedem a vez; só os pontos de troca ficam excluídos.
- Bisseção com `--recomp on --fibers on` nos três trajetos: as 351 aprovadas em todos, nenhuma rejeitada. Execuções finais com as 351 e o mesmo executável:
  - intro, do boot ao quadro 9000: 0 divergências, 16 quadros de lag; 1.234 yields (5 do interpretador), todos retomados;
  - menus, do boot ao 4600: 0 divergências, 7 de lag;
  - atração, do save state 8900 ao 18500: 0 divergências, 370 de lag (a base sem rotinas também tem 370);
  - nenhum aborto do interpretador, nenhuma fiber descartada.

## Descobertas sobre o X1

- O escalonador cooperativo está em docs/context/mmx1-escalonador.md. Resumo:
  - sete slots de 16 bytes a partir de $30;
  - laço em $808099;
  - yield em $808100 (1 quadro) e em $80810C (A quadros);
  - criação em $80813B e saída em $8080F8;
  - o slot 6 é a tarefa de segundo plano (descompressor) e só cede a vez depois do NMI ($808121).
- $808097 é a armadilha de COP, BRK e ABORT. O `pc=80:8097` no estouro do interpretador quer dizer que a execução saiu dos trilhos.
- $0B9B conta quadros lógicos e $0B9E conta NMIs.
- Algumas rotinas voltam com outro M/X: $82:833E faz `REP #$30` e só `SEP #$20` antes do RTL, devolvendo X em 16 bits. Os chamadores contam com isso. Era a causa de $819435 (menu do título) e de $8193B2 travarem.
- A temporização de IRQ ($0BA0) e o progresso do slot 6 variam com a velocidade do código nativo, sem mudar o resultado. O comparador conta esses casos à parte e não os trata como divergência.
- O validador lockstep por rotina do snesrecomp dá falsos positivos de NMI (o primeiro byte divergente é $0B9E ou $0BA0). O comparador por quadro substituiu esse validador no ciclo.

## Quebrado ou em aberto

- Nove rotinas deixaram de ser geradas com `--call-width propagate`, porque o autogen só admite uma largura por endereço: $8193B2, $819435, $8199D3, $81F6AB, $839B56, $83C316, $83FD7B, $8491BE e $87A07F. Antes elas eram geradas erradas sem aviso. Rodam no original.
- core/fiber: o backend ucontext (Linux e macOS) nunca foi compilado. O Android ainda não tem backend (candidatos: libco, ISC, ou asm próprio).
- Com fibers, o SMK_RECOMP_MAXDEPTH (limite de profundidade da tabela de despacho) fica desligado.
- O gancho padrão do snesrecomp (modo on sem fibers) ainda tem o bug do banco no retorno e o limite de 128 interceptações. Com `--fibers on` o gancho é o nosso, sem esses problemas. As chamadas feitas pelo código gerado já passam pelo snes_call nos dois modos. Propostas 2 e 5.
- O pad_intro.sh (variável SNESRECOMP_PAD_SCRIPT) continua cortado em 256 passos pelo snesrecomp; use games/mmx1/scripts/pads/intro.pad com `--pad`.
- As 31 rotinas MULTI-MX não são geradas. Como o gancho com fibers só intercepta quando o M/X de entrada bate, daria para gerar cada uma para a largura mais comum.
- 53 rotinas da lista não são geradas pelo autogen (largura dupla, construções recusadas); ver a saída do build_gen.
- A fase de introdução não é jogada até o fim: o X morre perto do quadro 5800 e volta ao começo. Sem senha válida conhecida, a seleção de fases e as fases dos chefes só aparecem nas demos.
- 42 alvos de chamada não podem ser analisados pelo `--call-width` (pilha manipulada, salto indireto) e são supostos preservando o M/X.
- O --record precisa do ffmpeg no PATH, o que não foi verificado.

## Decisões tomadas

As cinco decisões técnicas de 14/12/2026 estão na seção "Decisões técnicas" de docs/context/projeto.md: execução híbrida, validação por quadro lógico, fibers para o escalonador, contribuições upstream e diferencial em relação ao mstan.

## Próximo passo

1. Mais cobertura de jogo de verdade:
   - roteirizar a fase de introdução até o fim, para chegar à seleção de fases, com save states a cada trecho e screenshots (cada tentativa leva segundos);
   - ou descobrir uma senha válida (a rotina de conferência roda no END da tela de senha; o menus.pad já passa por ela) para pular direto para fases com chefes vencidos;
   - depois, profiles das fases dos chefes, nova geração e bisseção.
2. Gerar as MULTI-MX para a largura mais comum, contando com a checagem de M/X de entrada do gancho.
3. Gerar as nove rotinas de largura dupla (ensinar o autogen_ext a duplicar o trecho a partir do ponto em que as larguras se encontram).
4. Propostas ao snesrecomp: abrir issues ou PRs só com confirmação do usuário. As mais importantes agora são a 9 (retorno sentinela), a 5 (banco no retorno) e a 7 (M/X depois de chamadas).
5. Backend de fiber para Android, quando o Android entrar.

## Pendências de decisão

- Definir o nome final do projeto.
