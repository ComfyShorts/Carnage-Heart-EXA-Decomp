/* The F1 Network page's connection check (docs/mod-features/network-play-pc.md): a
 * small test room on top of the transport (pcnet.h), so two PCs can check that they
 * reach each other before playing. Port-only: the game has nothing like it.
 *
 * One PC hosts (and announces itself on the LAN); the others find it in the list or
 * type its address. Connected players swap their names and see each other's ping. It
 * runs while net_check_update is called (the F1 page calls it every frame it draws). */
#ifndef PLATFORM_NET_CHECK_H
#define PLATFORM_NET_CHECK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pcnet.h"

enum { NET_CHECK_OFF, NET_CHECK_HOSTING, NET_CHECK_FINDING, NET_CHECK_CONNECTING, NET_CHECK_CONNECTED };

bool net_check_host(uint16_t port, uint16_t lan_port, const char *name);
bool net_check_find(uint16_t lan_port);
bool net_check_connect(const char *address, uint16_t port, const char *name);
void net_check_stop(void);
void net_check_update(void);
int net_check_state(void);
/* Rooms heard while finding: the host's name is in `payload` after "CHEXA-CHECK ". */
int net_check_rooms(PcNetLanHost *out, int max);
/* One line per connected player ("Name, 192.168.1.20:47100, ping 3 ms") and the last
 * event or error, for the page. */
size_t net_check_status(char *buf, size_t size);

#endif
