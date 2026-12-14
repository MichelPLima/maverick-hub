# Instruções para a IA

Responda e documente em português do Brasil. Nomes de código, funções e arquivos em inglês.

Nunca adicione ao repositório ROM, imagem de disco, BIOS, código gerado a partir da ROM nem arte extraída de jogos. Tudo derivado da ROM vai para games/*/gen ou scratch, que estão no .gitignore.

Não copie código de repositórios sem licença declarada, como os do mstan. Pode ler para entender a abordagem e reescrever do seu jeito. Código MIT, ISC ou zlib pode ser reaproveitado, mantendo o aviso de licença em third_party.

Toda melhoria fica atrás de uma opção e começa desligada. O comportamento original tem que continuar acessível.

Desenvolva e teste primeiro no build de desktop. Android só depois que a funcionalidade estiver correta no PC.

Para validar o código recompilado, compare memória e quadro a quadro contra um emulador de referência rodando a mesma ROM com a mesma entrada.

Código específico de um jogo fica em games/<jogo>. Código que serve para mais de um jogo fica em core ou backends.

Ao terminar uma sessão de trabalho, atualize docs/ai/estado-atual.md com o que foi feito, o que está quebrado e o próximo passo.
