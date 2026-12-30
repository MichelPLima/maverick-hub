/* Listas de nomes das opções do X6 e a máscara de bits de cada uma: as
 * correções (mmx6_fix.h) e as partes da Reforma (mmx6_reform.h). */
#ifndef MMX6_NAMES_H
#define MMX6_NAMES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* "all" ou nomes separados por vírgula; names acaba em NULL. false: nome
 * desconhecido. */
static inline bool mmx6_names_parse(const char *const *names, const char *text, uint32_t *mask) {
  *mask = 0;
  if (strcmp(text, "all") == 0) {
    for (int i = 0; names[i]; i++) *mask |= 1u << i;
    return true;
  }
  do {
    const size_t n = strcspn(text, ",");
    int i = 0;
    while (names[i] && (strlen(names[i]) != n || strncmp(names[i], text, n) != 0)) i++;
    if (!names[i]) return false;
    *mask |= 1u << i;
    text += n + (text[n] == ',');
  } while (*text);
  return true;
}

#endif
