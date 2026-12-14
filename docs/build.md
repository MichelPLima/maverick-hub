# Build no desktop (Windows)

## Pré-requisitos

- Ferramentas de Build do Visual Studio 2022, com o compilador C/C++ (MSVC)
- CMake 3.20 ou mais novo
- Python 3 (para as ferramentas de recompilação)
- git

## 1. Submódulos

```
git submodule update --init --recursive
```

Isso baixa o `third_party/snesrecomp` e, dentro dele, o LakeSnes.

## 2. SDL2

O pacote de desenvolvimento do SDL2 para Visual C++ fica em `deps/`, que está fora do git. O preset espera a versão 2.32.10:

```
mkdir deps\download
gh release download release-2.32.10 -R libsdl-org/SDL -p SDL2-devel-2.32.10-VC.zip -D deps\download
```

Depois extraia o zip dentro de `deps/`, de modo que exista `deps/SDL2-2.32.10/cmake/sdl2-config.cmake`.

SHA-256 do zip conferido em 14/12/2026: `af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e`.

## 3. Compilar e testar

```
cmake --preset windows-msvc
cmake --build --preset windows-debug      (ou windows-release)
ctest --preset windows-debug
```

O teste `rom_mmx1` só é registrado se a ROM do X1 estiver em `roms/`.

## 4. Rodar o X1

```
build\windows-msvc\Release\mmx1.exe "roms\Mega Man X (USA) (Rev 1).sfc"
```

Antes de iniciar, o executável confere a ROM contra `games/mmx1/config/rom.toml`.

Opções:

- `--headless`: roda sem janela e sem áudio.
- `--profile N`: ao sair, lista as N rotinas mais chamadas.
- `--recomp off|validate|on`: escolhe o uso do código gerado (ver abaixo).
- `--fibers off|on`: com `on`, as rotinas geradas rodam em fibers e as que cedem a vez ao escalonador de tarefas também são usadas (ver docs/context/mmx1-escalonador.md). Só com `--recomp on`.
- `--compare N`: confere cada quadro contra a ROM original rodada a partir do mesmo estado e detalha até N quadros divergentes. Com N negativo, para no primeiro. `MMX_CMP_IGNORE="7E0100-7E02FF"` ignora endereços de WRAM. `MMX_CMP_DUMP="1776,3356"` grava a WRAM dos dois lados nesses quadros.
- `--recomp-only arquivo`: usa só as rotinas listadas (um endereço por linha).
- `--pad arquivo`: controle por script lido do arquivo, sem limite de passos (o `SNESRECOMP_PAD_SCRIPT` do snesrecomp para em 256). A sintaxe é a mesma, com `#` para comentários e quebras de linha entre os passos. Os trajetos prontos ficam em `games/mmx1/scripts/pads/` (ver abaixo).
- `--exit-frame N`: sai ao fim do quadro N, contado do boot, mesmo com `--load-state`.
- `--save-state N:arquivo`: salva o estado da máquina (save state do LakeSnes) ao fim do quadro N. Pode repetir. Não vale com `--fibers on`, porque as tarefas suspensas em fibers não entram no save state. Faça os estados com `--recomp off`.
- `--load-state N:arquivo`: começa do estado salvo no quadro N. A contagem do `--pad`, do `--save-state` e do `--exit-frame` continua do N, então o mesmo pad serve com e sem o estado.

### Trajetos (games/mmx1/scripts/pads)

| Pad | Até o quadro | O que cobre |
|---|---|---|
| `intro.pad` | 9000 | boot, título, GAME START e fase de introdução; o X morre perto do quadro 5800 e volta ao começo da fase |
| `menus.pad` | 4600 | OPTION MODE (teclas, som, BGM, S.E.), volta ao título, PASS WORD com uma senha inválida |
| `attract.pad` | 18500 | sem entrada: abertura, título e as duas demos do modo de atração (fase interna e mina do Armored Armadillo, com a tela de armas) |

Os quadros valem para a ROM base do rom.toml. Para conferir um trajeto novo, use `SNESRECOMP_SHOT_FRAMES` e veja os PNGs. Com save states perto do ponto que interessa, cada tentativa leva segundos.

Variáveis de ambiente do snesrecomp úteis para testes reproduzíveis:

- `SNESRECOMP_SHOT_FRAMES=600,900`: salva screenshots no diretório corrente nesses quadros.
- `SNESRECOMP_EXIT_FRAME=1500`: sai nesse quadro.
- `SNESRECOMP_PAD_SCRIPT="900:START"`: controle por script; quando está definido, a entrada ao vivo é ignorada.

## 5. Gerar o código recompilado

Todo o código gerado sai da ROM e fica em `games/mmx1/gen/`, que nunca vai para o git. Os trajetos de `games/mmx1/scripts/pads/` levam o jogo pelos mesmos caminhos, sempre com as mesmas entradas. O antigo `games/mmx1/scripts/pad_intro.sh` (variável `SNESRECOMP_PAD_SCRIPT`) tem a mesma entrada do `intro.pad`, mas perde os passos depois do 256.

Há dois ciclos. O primeiro (validação por rotina) foi o original. O segundo (comparação por quadro) é o atual: ele confere também as rotinas que caem no interpretador no meio e as que cedem a vez ao escalonador, que o validador por rotina não consegue conferir.

### Ciclo por quadro (atual)

```
# 1. Profile de cada trajeto (ROM pura) e um log só com todos
EXE=build/windows-msvc/Release/mmx1.exe; ROM="roms/Mega Man X (USA) (Rev 1).sfc"; P=games/mmx1/scripts/pads
$EXE --headless "$ROM" --pad $P/intro.pad --exit-frame 9000 --profile 8192 2> scratch/prof/intro.log
$EXE --headless "$ROM" --pad $P/menus.pad --exit-frame 4600 --profile 8192 2> scratch/prof/menus.log
$EXE --headless "$ROM" --pad $P/attract.pad --exit-frame 18500 --profile 8192 2> scratch/prof/attract.log
cat scratch/prof/intro.log scratch/prof/menus.log scratch/prof/attract.log > scratch/prof/all.log

# 2. Geração de tudo o que o autogen aceita, inclusive o que cede a vez
python -I tools/recompiler/build_gen.py "$ROM" scratch/prof/all.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml --fibers
cmake --preset windows-msvc && cmake --build --preset windows-release

# 3. Save states no começo dos trechos que interessam (ROM pura), para pular o boot
$EXE --headless "$ROM" --pad $P/menus.pad --save-state 1700:scratch/states/menus_1700.sav --exit-frame 1700
$EXE --headless "$ROM" --pad $P/attract.pad --save-state 8900:scratch/states/attract_8900.sav --exit-frame 8900

# 4. Bisseção em grupo com o comparador por quadro, um trajeto por vez (paralela)
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_intro --fibers --pad $P/intro.pad --frames 9000
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_menus --fibers --pad $P/menus.pad --frames 4600 --load-state 1700:scratch/states/menus_1700.sav
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_attract --fibers --pad $P/attract.pad --frames 18500 --load-state 8900:scratch/states/attract_8900.sav

# 5. Uso: só as aprovadas em todos os trajetos (interseção das listas approved.txt)
build/windows-msvc/Release/mmx1.exe "roms/Mega Man X (USA) (Rev 1).sfc" --recomp on --fibers on --recomp-only scratch/bisect/approved.txt
```

Opções úteis do bisect_compare.py:

- `--pad arquivo`: o trajeto (padrão: o do pad_intro.sh).
- `--load-state N:arquivo`: cada execução começa do save state do quadro N, o que pula o boot. `--frames` continua contando do boot.

O bisect_compare.py roda cada grupo de rotinas candidatas junto com a base e reprova o grupo se o comparador vir um quadro divergente ou se o jogo travar (lag demais). Os grupos reprovados são divididos até isolar a rotina. O resultado fica em `approved.txt` e `rejected.txt`. No fim, ele roda a base com todas as aprovadas juntas. Se essa execução falhar, a falha vem de uma interação entre rotinas que passam sozinhas: o script minimiza o conjunto (delta debugging, ddmin) até um conjunto mínimo que ainda falha, reprova uma rotina dele e repete. Os conjuntos achados ficam em `interactions.txt`.

Vários profiles podem ser concatenados num só log para o build_gen. Uma rotina vista com M/X diferente em dois logs, ou diferente da lista acumulada em `gen/routines.txt`, vira MULTI-MX e fica registrada em `gen/multi_mx.txt`, de onde não sai mais.

Sem `--pad`, o bisect_compare.py usa a entrada do `intro.pad` (boot, título e fase de introdução jogada com direita, tiro e pulo). Use `--frames 9000`: o X morre perto do quadro 5800, e esse trecho já expôs dois problemas ($80EFBE e o estouro do interpretador).

Cada execução tem limite de tempo (`--timeout`, padrão 600 s). Uma execução que estoura conta como reprovada. Sem esse limite, um grupo que leva a CPU à armadilha $808097 prende a bisseção para sempre, porque o interpretador aborta cada chamada só depois de 20 milhões de instruções e o executável nunca chega ao quadro de saída. Com 14 execuções em paralelo, uma bisseção completa de 4.500 quadros leva cerca de 25 minutos.

O build_gen troca as chamadas do C gerado (`func_table_call_jsr`/`func_table_call`) por `snes_call_jsr`/`snes_call_jsl` (backends/snes/snes_call). Quando o alvo não tem versão nativa, esse fallback interpreta com a pilha como está, sem o retorno sentinela do snesrecomp, e adia as interrupções para o laço temporizado (ver propostas 8 e 9 em docs/upstream/snesrecomp-propostas.md). Um gen de antes dessa troca é recusado pelo executável (versão da tabela 4).

O build_gen passa `--call-width propagate` ao autogen_ext.py (padrão). Depois de JSR/JSL, o código gerado continua com o M/X em que a rotina chamada volta, e não com o de antes da chamada, como faz o autogen original. Rotinas em que isso dá duas larguras no mesmo endereço não são geradas. `--call-width off` volta ao comportamento original, e `refuse` recusa todo chamador de rotina que volta com outra largura. Detalhes na proposta 7 de docs/upstream/snesrecomp-propostas.md.

### Ciclo por rotina (original)

O ciclo tem quatro passos: profile, geração, validação e filtro.

```
# 1. Profile: quais rotinas rodam (pode repetir com outros trajetos; as listas se acumulam)
. games/mmx1/scripts/pad_intro.sh
SNESRECOMP_EXIT_FRAME=9001 build/windows-msvc/Release/mmx1.exe --headless "roms/Mega Man X (USA) (Rev 1).sfc" --profile 8192 2> scratch/profile.log

# 2. Geração: autogen do snesrecomp, excluindo o que chega ao escalonador ([recomp.tasks] do recomp.toml)
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/profile.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml
cmake --preset windows-msvc && cmake --build --preset windows-release

# 3. Validação lockstep de todas as chamadas (lento: cerca de 7 min até o quadro 5000)
SNESRECOMP_VALIDATE_MAX=1000000 SNESRECOMP_EXIT_FRAME=5001 build/windows-msvc/Release/mmx1.exe --headless "roms/Mega Man X (USA) (Rev 1).sfc" --recomp validate 2> scratch/validate.log

# 4. Filtro: só ficam as rotinas aprovadas (sem falha e sem chamada pulada)
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/vazio.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml --validated scratch/validate.log
cmake --build --preset windows-release
```

Repita os passos 3 e 4 até o número de rotinas parar de mudar. `scratch/vazio.log` é um arquivo vazio: sem profile novo, a lista acumulada é usada como está. O motivo de cada rotina excluída fica em `games/mmx1/gen/excluded.txt`.

Observações:

- O validador aceita no máximo 256 rotinas por execução. Acima disso, use `--recomp-range a:b` em execuções separadas.
- Se o modo `on` travar, faça bisseção com `--recomp-range` para achar a rotina. Se o stderr mostrar `recomp_interp: $XXXXXX exceeded ... pc=80:8097`, a execução saiu dos trilhos e caiu num BRK ou COP: $808097 é a armadilha desses vetores, não o escalonador (ver docs/context/mmx1-escalonador.md). Exclua a rotina no `recomp.toml` (em `yield`, se os chamadores também precisarem sair, ou em `[recomp.exclude]`) e investigue a causa.
