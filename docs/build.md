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

Variáveis de ambiente do snesrecomp úteis para testes reproduzíveis:

- `SNESRECOMP_SHOT_FRAMES=600,900`: salva screenshots no diretório corrente nesses quadros.
- `SNESRECOMP_EXIT_FRAME=1500`: sai nesse quadro.
- `SNESRECOMP_PAD_SCRIPT="900:START"`: controle por script; quando está definido, a entrada ao vivo é ignorada.

## 5. Gerar o código recompilado

Todo o código gerado sai da ROM e fica em `games/mmx1/gen/`, que nunca vai para o git. O script de controle `games/mmx1/scripts/pad_intro.sh` leva o jogo do boot até a fase de introdução, sempre com as mesmas entradas.

Há dois ciclos. O primeiro (validação por rotina) foi o original. O segundo (comparação por quadro) é o atual: ele confere também as rotinas que caem no interpretador no meio e as que cedem a vez ao escalonador, que o validador por rotina não consegue conferir.

### Ciclo por quadro (atual)

```
# 1. Profile, como no ciclo antigo (abaixo).
# 2. Geração de tudo o que o autogen aceita, inclusive o que cede a vez
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/profile.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml --fibers
cmake --preset windows-msvc && cmake --build --preset windows-release

# 3. Bisseção em grupo com o comparador por quadro (paralela; cerca de 1 min por rodada)
python -I tools/recompiler/bisect_compare.py build/windows-msvc/Release/mmx1.exe "roms/Mega Man X (USA) (Rev 1).sfc" games/mmx1/gen scratch/bisect --fibers --frames 4500 [--base aprovadas.txt]

# 4. Uso: só as aprovadas
build/windows-msvc/Release/mmx1.exe "roms/Mega Man X (USA) (Rev 1).sfc" --recomp on --fibers on --recomp-only scratch/bisect/approved.txt
```

O bisect_compare.py roda cada grupo de rotinas candidatas junto com a base e reprova o grupo se o comparador vir um quadro divergente ou se o jogo travar (lag demais). Os grupos reprovados são divididos até isolar a rotina. O resultado fica em `approved.txt` e `rejected.txt`.

O pad do bisect_compare.py não é o pad_intro.sh: depois do quadro 2400 ele joga a fase de introdução, andando para a direita, atirando e pulando. Use `--frames 6200` ou mais. Com 4.500 quadros, a divergência da $80EFBE, que começa perto do quadro 5.800, passa sem ser vista.

Cada execução tem limite de tempo (`--timeout`, padrão 600 s). Uma execução que estoura conta como reprovada. Sem esse limite, um grupo que leva a CPU à armadilha $808097 prende a bisseção para sempre, porque o interpretador aborta cada chamada só depois de 20 milhões de instruções e o executável nunca chega ao quadro de saída. Com 14 execuções em paralelo, uma bisseção completa de 4.500 quadros leva cerca de 25 minutos.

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
