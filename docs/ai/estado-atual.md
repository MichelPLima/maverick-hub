# Estado atual

Fase: 1 (X1 no desktop até a tela de título).

## Feito

- ROM base do X1: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está em games/mmx1/config/rom.toml.
- Repositório git iniciado. O trabalho desta sessão está na branch fase1-rom-verify.
- Build de desktop com CMake e o compilador da Microsoft (Ferramentas de Build do VS 2022) via CMakePresets.json. O passo a passo está em docs/build.md. O SDL2 2.32.10 fica em deps/, fora do git.
- core/util/sha256 (implementação própria) e core/launcher/rom_verify (lê o rom.toml e confere arquivo ou buffer, ignorando header de copiador). CLI em tools/rom-verify. Testes passam no CTest: vetores do NIST, casos sintéticos e a ROM real.
- third_party/snesrecomp entrou como submódulo (MIT, com LakeSnes dentro). O runtime compila sem alterações.
- games/mmx1/src/main.c gera o executável mmx1: confere a ROM, roda no modo "timed" do snesrecomp e tem as opções --profile N, --recomp off|validate|on e --recomp-range a:b.
- No modo off, o X1 dá boot até a tela de título (copyright, logo da Capcom, introdução do Dr. Cain, título). Aqui é a ROM original na CPU emulada.
- tools/recompiler/build_gen.py: transforma o log do --profile em lista para o autogen.py do snesrecomp. Exclui rotinas que alcançam o escalonador de tarefas do jogo (config em games/mmx1/config/recomp.toml) e acrescenta a tabela de rotinas usada pelo mmx1. A saída vai para games/mmx1/gen/, fora do git.
- Resultado com o profile do boot (65 rotinas):
  - 10 rotinas excluídas por alcançarem o escalonador.
  - 5 recusadas pelo autogen.
  - 50 geradas. Na validação lockstep até a tela de título, 34 passam, 6 divergem e 10 não puderam ser validadas.
  - No modo on, as 50 rodam (5.356 chamadas desviadas) e a tela de título no quadro 1500 é idêntica byte a byte à do modo off.

## Descobertas sobre o X1

- $808100 e $80810C são o yield do escalonador cooperativo de tarefas. Eles guardam o S da tarefa (TSC / STA $34,x) e saltam para $8080B9. Uma rotina que chega a eles não pode virar função C comum. Esta é a maior barreira para recompilar o X1: a lógica de jogo roda em tarefas que trocam de pilha.
- O handler de NMI fica em $808168 (vetor $FFEA → $FFA4 → JML). Ele faz INC $0B9E (contador de quadros) e escreve em $0BA0.
- As 6 divergências na validação ($8086C6, $8087B0, $8087D6, $80BAC1, $80BB54, $80DB3F) aparecem em $0B9E e $0BA0. Para $80DB3F, que só zera de $0BA8 em diante, isso é falso positivo comprovado: um NMI dispara durante a rotina original e a cópia nativa roda sem NMI. Nas outras cinco o primeiro byte divergente é o mesmo, mas ainda não vi a lista completa de bytes diferentes. Várias delas falam com o SPC700 ($2140-$2143).
- As 10 rotinas "não validadas" caem no interpretador no meio, ao chamar uma rotina não gerada, e a validação as pula.
- O crawler estático (callgraph.py) só alcança 70 funções, cerca de 0,1% da ROM. O profiler em tempo de execução é que acha as rotinas.

## Quebrado ou em aberto

- Deriva de tempo no modo on: o código gerado usa custos de ciclo estimados, então a sequência do boot anda alguns quadros adiantada em relação à ROM original (quadros 300 a 1200 diferem; o 1500 é igual). Isso conflita com a regra de comparar quadro a quadro. É preciso decidir se a meta é igualdade de quadros (exige custo de ciclo exato) ou igualdade de estado nos pontos de sincronização.
- O validador do snesrecomp não descarta efeitos de NMI, o que gera falsos positivos. Falta confirmar as outras cinco divergências ou propor upstream um jeito de ignorar escritas do NMI.
- O --record precisa do ffmpeg no PATH, que não foi verificado.

## Próximo passo

1. Confirmar se as 5 divergências restantes vêm só do NMI. Um caminho é rodar a validação com o NMI desligado em volta da chamada ou comparar só os bytes que a rotina escreve.
2. Fazer profile de um trecho de jogo (fase de introdução) para ampliar a cobertura, acumulando em games/mmx1/gen/routines.txt.
3. Estudar o escalonador de tarefas ($8080B9, tabela em $30,x / $34,x) e decidir como recompilar as tarefas: corrotinas em C, máquina de estados por ponto de yield ou manter o escalonador no interpretador.

## Pendências de decisão

- Definir o nome final do projeto.
- Critério de validação no modo on (ver "Quebrado ou em aberto").
