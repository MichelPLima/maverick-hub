# Código de terceiros fora dos submódulos

| Código | Onde está | Origem | Licença |
|---|---|---|---|
| Fork do `snes/ppu.c` do LakeSnes (widescreen, 120 fps e desenho por linha) | backends/snes/lakesnes/ppu.c | LakeSnes, commit f07a9e0 (submódulo ext/LakeSnes do snesrecomp) | MIT, texto em [licenses/LakeSnes.txt](licenses/LakeSnes.txt) e ao lado do fork |
| Fork do `snes/snes.c` do LakeSnes (relógio aos saltos) | backends/snes/lakesnes/snes.c | LakeSnes, commit f07a9e0 | MIT, texto em [licenses/LakeSnes.txt](licenses/LakeSnes.txt) e ao lado do fork |
| Fork do `snes/cart.c` do LakeSnes (cartucho com Cx4) | backends/snes/lakesnes/cart.c | LakeSnes, commit f07a9e0 | MIT, texto em [licenses/LakeSnes.txt](licenses/LakeSnes.txt) |
| Fork do `src/bus.c` do snesrecomp (diagnósticos sem getenv a cada escrita) | backends/snes/snesrecomp/bus.c | snesrecomp, commit 03bf617 | MIT, texto em [licenses/snesrecomp.txt](licenses/snesrecomp.txt) e ao lado do fork |
| Cx4 (HG51B), portado do ares para C | backends/snes/cx4/cx4.c | ares, commit 620acad1fa87ad7e04abc1994621e21932693064 (component/processor/hg51b e sfc/coprocessor/hitachidsp) | ISC, texto em [licenses/ares.txt](licenses/ares.txt) e ao lado do código |
| Tabela da interpolação gaussiana do SPU | backends/psx/psx_spu_gauss.h | psxe, commit 8459c63ed78c703f46e3c51daa65a2fdf96d02e6 (psx/dev/spu.c) | MIT, texto em [licenses/psxe.txt](licenses/psxe.txt) |

O SDL2 2.32.10 (zlib, https://www.libsdl.org) não está no repositório; é compilado da fonte e vai no APK.

Os submódulos (snesrecomp, com o LakeSnes dentro) trazem as próprias licenças.
