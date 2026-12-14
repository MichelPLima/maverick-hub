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

Todo o código gerado sai da ROM e fica em `games/mmx1/gen/`, que nunca vai para o git.

```
cd scratch
..\build\windows-msvc\Release\mmx1.exe --headless "..\roms\Mega Man X (USA) (Rev 1).sfc" --profile 8192 2> profile.log
cd ..
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/profile.log games/mmx1/gen --prefix mmx1
cmake --preset windows-msvc
cmake --build --preset windows-release
```

Para que o profile seja salvo, use `SNESRECOMP_EXIT_FRAME` ou feche a janela normalmente.

Vários profiles se acumulam em `games/mmx1/gen/routines.txt`: rode um para o boot, outro para uma fase e assim por diante.

Depois de gerar, confira as rotinas com `--recomp validate`. O modo `validate` roda a ROM original e, a cada chamada, compara memória e registradores com o que a rotina gerada produziria. Ao sair, imprime uma linha `VALIDATE` por rotina.
