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

Variáveis de ambiente do snesrecomp úteis para testes reproduzíveis:

- `SNESRECOMP_SHOT_FRAMES=600,900`: salva screenshots no diretório corrente nesses quadros.
- `SNESRECOMP_EXIT_FRAME=1500`: sai nesse quadro.
- `SNESRECOMP_PAD_SCRIPT="900:START"`: controle por script; quando está definido, a entrada ao vivo é ignorada.

## 5. Gerar o código recompilado

Todo o código gerado sai da ROM e fica em `games/mmx1/gen/`, que nunca vai para o git. O script de controle `games/mmx1/scripts/pad_intro.sh` leva o jogo do boot até a fase de introdução, sempre com as mesmas entradas.

O ciclo tem quatro passos: profile, geração, validação e filtro.

```
# 1. Profile: quais rotinas rodam (pode repetir com outros trajetos; as listas se acumulam)
. games/mmx1/scripts/pad_intro.sh
SNESRECOMP_EXIT_FRAME=9001 build/windows-msvc/Release/mmx1.exe --headless "roms/Mega Man X (USA) (Rev 1).sfc" --profile 8192 2> scratch/profile.log

# 2. Geração: autogen do snesrecomp, excluindo o que chega ao escalonador (recomp.toml)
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
- Se o modo `on` travar, faça bisseção com `--recomp-range` para achar a rotina. Se o stderr mostrar `recomp_interp: $XXXXXX exceeded ... pc=80:8097`, a rotina chega ao escalonador por um caminho que a análise estática não vê: acrescente o endereço a `yield` no `recomp.toml`.
