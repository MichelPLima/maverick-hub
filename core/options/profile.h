/*
 * Modo Original / Remaster: liga ou desliga de uma vez as melhorias
 * recomendadas de todos os jogos do hub.
 *
 * Original deixa cada uma no padrão (desligada); Remaster liga todas. As duas
 * só mexem nas chaves da lista (profile.c): filtro, dificuldade, mods, volume,
 * controles, rebobinar e vibração são escolha à parte. Quem mexe em alguma
 * delas à mão fica em Personalizado; ao trocar de modo a partir dali, as
 * escolhas ficam guardadas ("custom.<chave>") e o modo Personalizado volta com
 * elas.
 *
 * O modo não é gravado: sai das próprias opções (profile_current).
 */
#ifndef MMX_CORE_PROFILE_H
#define MMX_CORE_PROFILE_H

#include <stdbool.h>

#include "options/options.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Profile { PROFILE_ORIGINAL, PROFILE_REMASTER, PROFILE_CUSTOM, PROFILE_COUNT } Profile;

/* Nomes nas opções ("original", "remaster", "custom") e nas telas; terminam em
 * NULL. */
extern const char *const profile_values[];
extern const char *const profile_labels[];

/* Chave virtual do item de menu: quem muda opções mantém o valor dela em dia. */
#define PROFILE_KEY "ui.profile"

/* ids: os jogos ("mmx1"...), n deles. */
Profile profile_current(const Options *o, const char *const *ids, int n);
/* Há escolhas guardadas para voltar ao Personalizado? */
bool profile_has_custom(const Options *o);
/* O próximo ao apertar o botão do hub: Original, Remaster e, se houver,
 * Personalizado. */
Profile profile_next(const Options *o, const char *const *ids, int n);

/* Muda para o modo p. Cada chave que muda passa por set(key, value, user),
 * que grava e aplica; as escolhas guardadas também. */
typedef void (*ProfileSet)(const char *key, const char *value, void *user);
void profile_apply(const Options *o, const char *const *ids, int n, Profile p, ProfileSet set, void *user);

/* Um jogo novo no hub (nada dele gravado ainda) entra no modo Remaster se os
 * outros já estão nele; senão o modo viraria Personalizado sozinho. true: mudou
 * algo. */
bool profile_join(const Options *o, const char *const *ids, int n, ProfileSet set, void *user);

#ifdef __cplusplus
}
#endif

#endif
