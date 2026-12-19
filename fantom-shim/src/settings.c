/* fantom-shim settings: environment variable, else fantom-shim.conf, else NULL. See settings.h. */
#include "settings.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <pthread.h>
#endif

#define MAX_KEYS 16
#define MAX_LINE 1024

static const struct { const char *key, *env; } env_names[] = {
    { "bridge", "FANTOM_SHIM_BRIDGE" },
    { "bridge_args", "FANTOM_SHIM_BRIDGE_ARGS" },
    { "port", "NXTBRIDGE_PORT" },
    { "log", "FANTOM_SHIM_LOG" },
};

static struct { char key[32]; char *value; } conf[MAX_KEYS];
static int n_conf;

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static void parse(FILE *f)
{
    char line[MAX_LINE];
    while (fgets(line, sizeof line, f) && n_conf < MAX_KEYS) {
        char *l = trim(line);
        if (!*l || *l == '#' || *l == ';' || *l == '[') continue;
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(l), *v = trim(eq + 1);
        size_t vl = strlen(v);
        if (vl >= 2 && v[0] == '"' && v[vl - 1] == '"') { v[vl - 1] = 0; v++; }
        if (!*k || strlen(k) >= sizeof conf[0].key) continue;
        for (char *c = k; *c; c++) *c = (char)tolower((unsigned char)*c);
        snprintf(conf[n_conf].key, sizeof conf[n_conf].key, "%s", k);
        conf[n_conf].value = strdup(v);
        if (conf[n_conf].value) n_conf++;
    }
}

#ifdef _WIN32
int shim_dll_dir(wchar_t *out, size_t cap)
{
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)shim_dll_dir, &self)) return -1;
    DWORD n = GetModuleFileNameW(self, out, (DWORD)cap);
    if (!n || n >= cap) return -1;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash) return -1;
    slash[1] = 0;
    return 0;
}

static BOOL CALLBACK load(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    const char *p = getenv("FANTOM_SHIM_CONF");
    FILE *f = NULL;
    if (p && *p) f = fopen(p, "r");
    else {
        wchar_t path[MAX_PATH + 32];
        if (shim_dll_dir(path, MAX_PATH) == 0) {
            wcscat(path, L"fantom-shim.conf");
            f = _wfopen(path, L"r");
        }
    }
    if (f) { parse(f); fclose(f); }
    return TRUE;
}
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static void load_once(void) { InitOnceExecuteOnce(&once, load, NULL, NULL); }
#else
static void load(void)
{
    const char *p = getenv("FANTOM_SHIM_CONF");
    FILE *f = p && *p ? fopen(p, "r") : NULL;
    if (f) { parse(f); fclose(f); }
}
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void load_once(void) { pthread_once(&once, load); }
#endif

const char *shim_setting(const char *key)
{
    for (size_t i = 0; i < sizeof env_names / sizeof *env_names; i++)
        if (!strcmp(env_names[i].key, key)) {
            const char *e = getenv(env_names[i].env);
            if (e && *e) return e;
        }
    load_once();
    for (int i = 0; i < n_conf; i++)
        if (!strcmp(conf[i].key, key)) return conf[i].value;
    return NULL;
}
