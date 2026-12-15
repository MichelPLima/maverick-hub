/*
 * Idiomas do hub e dos menus: português (o texto do código), inglês e
 * espanhol. tr() recebe o texto em português e devolve o do idioma atual; o
 * que não está na tabela (nomes de mods, títulos dos jogos) volta como veio.
 *
 * Opção ui.language: auto (padrão: o idioma do sistema; fora dos três,
 * inglês), pt, en, es.
 */
#ifndef MMX_CORE_UI_I18N_H
#define MMX_CORE_UI_I18N_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Lang {
  LANG_PT,
  LANG_EN,
  LANG_ES,
} Lang;

/* Valores e rótulos da escolha no menu (mesma ordem). */
extern const char *const i18n_values[];
extern const char *const i18n_labels[];

/* "auto", "pt", "en" ou "es" (outro vale auto). */
void i18n_set(const char *value);
Lang i18n_lang(void);
/* Idioma do sistema (SDL_GetPreferredLocales). */
Lang i18n_detect(void);

const char *tr(const char *pt);

#ifdef __cplusplus
}
#endif

#endif
