/* fantom-shim settings: environment variable, else fantom-shim.conf, else NULL.
 *   key           environment            meaning
 *   bridge        FANTOM_SHIM_BRIDGE       nxtbridge binary (Windows or Unix path) or "off"
 *   bridge_args   FANTOM_SHIM_BRIDGE_ARGS  extra options for an auto-started nxtbridge
 *   port          NXTBRIDGE_PORT           bridge TCP port on 127.0.0.1
 *   log           FANTOM_SHIM_LOG          API trace: "stderr" or a file path
 * The file is $FANTOM_SHIM_CONF, or (Windows build) fantom-shim.conf next to fantom.dll:
 *   # comment
 *   bridge_args = --mock -v
 */
#ifndef SETTINGS_H
#define SETTINGS_H

const char *shim_setting(const char *key);

#ifdef _WIN32
#include <wchar.h>
/* Directory of fantom.dll with a trailing backslash; 0 on success. */
int shim_dll_dir(wchar_t *out, size_t cap);
#endif

#endif
