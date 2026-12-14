# Estado atual

Fase: 1 (X1 no desktop até a tela de título). A meta de boot até o título foi atingida, e o código recompilado já roda no gameplay da fase de introdução, conferido quadro a quadro contra a ROM. O que ainda falta na fase 1 está em "Próximo passo".

## Feito

- ROM base do X1: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está em games/mmx1/config/rom.toml.
- Repositório git iniciado. O trabalho está na branch fase1-rom-verify (a main tem só o commit inicial). O trabalho de 14/12/2026 ainda não foi commitado.
- Build de desktop com CMake e o compilador da Microsoft (Ferramentas de Build do VS 2022). O passo a passo completo, inclusive os ciclos de geração, está em docs/build.md. O SDL2 2.32.10 fica em deps/, fora do git.
- core/util/sha256 (implementação própria) e core/launcher/rom_verify, com CLI em tools/rom-verify.
- third_party/snesrecomp é submódulo (MIT, com LakeSnes). Compila sem alterações.
- Executável mmx1 (games/mmx1/src/main.c): confere a ROM e roda no modo "timed" do snesrecomp.
  - Opções: --profile N, --recomp off|validate|on, --recomp-range a:b, --recomp-only arquivo, --fibers off|on e --compare N.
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

## Resultado atual

- O profile tem 317 rotinas distintas. O autogen gera 277 e a configuração exclui uma ($80EFBE); ficam 276, das quais 17 cedem a vez.
- Com `--recomp on --fibers on --compare 5` e o pad do bisect_compare.py (boot, título e fase de introdução jogada com direita, tiro e pulo), foram 9.000 quadros:
  - 0 quadros divergentes da ROM e 16 com lag (não comparados);
  - 1.222 yields do código nativo, todos retomados;
  - nenhum yield fora de fiber e nenhuma fiber descartada.
- Controles até o quadro 6200: com `--recomp off` e com lista vazia, 0 divergências.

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

- $80EFBE excluída. Com ela nativa, a tarefa 0 cede a vez com o S 2 bytes mais fundo a partir do quadro ~5800. Detalhes em docs/context/mmx1-escalonador.md, "Em aberto".
- Nove rotinas deixaram de ser geradas com `--call-width propagate`, porque o autogen só admite uma largura por endereço: $8193B2, $819435, $8199D3, $81F6AB, $839B56, $83C316, $83FD7B, $8491BE e $87A07F. Antes elas eram geradas erradas sem aviso. Rodam no original.
- core/fiber: o backend ucontext (Linux e macOS) nunca foi compilado. O Android ainda não tem backend (candidatos: libco, ISC, ou asm próprio).
- Com fibers, o SMK_RECOMP_MAXDEPTH (limite de profundidade da tabela de despacho) fica desligado.
- O gancho padrão do snesrecomp (modo on sem fibers) ainda tem o bug do banco no retorno e o limite de 128 interceptações. Com `--fibers on` o gancho é o nosso, sem esses problemas. Propostas 2 e 5.
- O pad_intro.sh tem 278 passos, acima do PAD_SCRIPT_MAX 256 do snesrecomp. Os últimos passos são ignorados. O pad do bisect_compare.py tem o mesmo problema.
- 36 alvos de chamada não podem ser analisados pelo `--call-width` (pilha manipulada, salto indireto) e são supostos preservando o M/X.
- O --record precisa do ffmpeg no PATH, o que não foi verificado.

## Decisões tomadas

As cinco decisões técnicas de 14/12/2026 estão na seção "Decisões técnicas" de docs/context/projeto.md: execução híbrida, validação por quadro lógico, fibers para o escalonador, contribuições upstream e diferencial em relação ao mstan.

## Próximo passo

1. Ampliar a cobertura (passo 5 antigo): profiles de outros trajetos (menu de fases, outras fases, password), depois regerar e rodar o bisect_compare.py com mais quadros. Para isso:
   - subir o limite do pad script, ou dividir o pad em trechos com save state;
   - usar 6.200 quadros ou mais, porque a $80EFBE só aparecia depois do quadro 5.800.
2. Investigar a $80EFBE com MMX_TRAP_PC e MMX_CMP_DUMP no quadro 5795, usando a base de 128 rotinas e o pad do bisect.
3. Gerar as nove rotinas de largura dupla. O caminho é ensinar o autogen_ext a duplicar o trecho a partir do ponto em que as duas larguras se encontram, ou aceitar o caso em que só um `SEP`/`REP` fica entre elas.
4. Commitar o trabalho de 14/12/2026, mas só quando o usuário pedir.
5. Propostas ao snesrecomp (docs/upstream/snesrecomp-propostas.md): abrir issues ou PRs só com confirmação do usuário. As mais importantes são a 5 (banco no retorno) e a 7 (M/X depois de chamadas).
6. Backend de fiber para Android, quando o Android entrar.

## Pendências de decisão

- Definir o nome final do projeto.
