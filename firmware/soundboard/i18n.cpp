#include "i18n.h"

#define I18N_DE(id, de, en) de,
#define I18N_EN(id, de, en) en,
static const char *const DE[T_COUNT] = {I18N_STRINGS(I18N_DE)};
static const char *const EN[T_COUNT] = {I18N_STRINGS(I18N_EN)};
static const char *const *table = DE;

void i18nSetLang(const String &lang) { table = lang == "en" ? EN : DE; }
const char *tr(StrId id) { return id < T_COUNT ? table[id] : ""; }
