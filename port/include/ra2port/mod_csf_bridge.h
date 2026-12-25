// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#ifdef __cplusplus
extern "C" {
#endif
int ra2port_mod_active(void);
int ra2port_add_mod_csf(void const *data, unsigned int size, char const *source);
int ra2port_add_mod_csf_deferred(void const *data, unsigned int size, char const *source);
void ra2port_finish_mod_csf(void);
#ifdef __cplusplus
}
#endif
