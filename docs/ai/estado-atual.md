# Estado atual

Fase: 1 (X1 no desktop até a tela de título).

Feito: estrutura de pastas e documentação inicial. ROM base do X1 definida: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está registrado em games/mmx1/config/rom.toml.

Próximo passo: adicionar sp00nznet/snesrecomp como submódulo em third_party, compilar o runtime no desktop e criar tools/rom-verify, que lê games/mmx1/config/rom.toml e confere o SHA-256 da ROM fornecida.

Pendências em aberto: definir o nome final do projeto.
