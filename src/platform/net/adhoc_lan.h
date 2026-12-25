/* A stand-in for the PSP's ad hoc wireless network on a home network (LAN), for the
 * debug menu's SYSTEM > ADHOC test (docs/mod-features/debug-menu.md). A PC has no PSP
 * ad hoc mode, so a "group" here is the copies of the port on the same local network
 * that joined the same group name; they find each other by UDP broadcast on port
 * ADHOC_LAN_PORT (shared, so several copies on one PC can join too).
 *
 * What it carries, as the PSP calls it carries them:
 * - presence: each member announces itself once a second (the group's member list,
 *   sceNetAdhocctlGetPeerList);
 * - PDP datagrams (sceNetAdhocPdpSend / Recv): to one member's id or to all
 *   (FF:FF:FF:FF:FF:FF), on a PDP port;
 * - matching hellos (sceNetAdhocMatchingStart in host mode with hello data): a host
 *   sends its hello on a matching port every interval, a client on that port
 *   collects them.
 *
 * Each member's id is 6 random bytes made at join (the PSP uses its MAC address).
 * Nothing goes anywhere but the local network's broadcast address and 127.0.0.1, and
 * nothing is sent until a group is joined. Without ENet every call fails. */
#ifndef PLATFORM_ADHOC_LAN_H
#define PLATFORM_ADHOC_LAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ADHOC_LAN_PORT 47102
#define ADHOC_LAN_MAX_PEERS 16
#define ADHOC_LAN_MAX_DATA 1024
#define ADHOC_LAN_QUEUE 32

typedef struct AdhocLan AdhocLan;

/* Joins `group` (up to 8 characters, as sceNetAdhocctl's group name) on udp_port.
 * NULL when the network can't be used (adhoc_lan_error says why). */
AdhocLan *adhoc_lan_join(const char *group, uint16_t udp_port);
void adhoc_lan_leave(AdhocLan *a);
const char *adhoc_lan_error(void);
/* This member's 6-byte id. */
const uint8_t *adhoc_lan_id(const AdhocLan *a);
/* Sends what is due (presence, hellos) and reads what arrived. Call every frame. */
void adhoc_lan_update(AdhocLan *a);
/* The other members heard in the last 3 seconds; ids into out (6 bytes each). */
int adhoc_lan_peers(AdhocLan *a, uint8_t (*out)[6], int max);

/* PDP: binds a port (receives only after this), unbinds it. */
bool adhoc_lan_pdp_bind(AdhocLan *a, uint16_t port);
void adhoc_lan_pdp_unbind(AdhocLan *a, uint16_t port);
/* Sends from bound port `from` to member `to` (all members for FF:FF:FF:FF:FF:FF) on
 * port `to_port`. False if `from` isn't bound or size is too big. */
bool adhoc_lan_pdp_send(AdhocLan *a, uint16_t from, const uint8_t to[6], uint16_t to_port, const void *data,
                        size_t size);
/* The oldest datagram that arrived on bound port `port`: copies at most *size bytes
 * into buf, sets *size to the bytes copied and the sender's id and port. False when
 * none is waiting. */
bool adhoc_lan_pdp_recv(AdhocLan *a, uint16_t port, uint8_t from[6], uint16_t *from_port, void *buf, size_t *size);

/* Matching host: sends `hello` on matching port `port` every interval_ms (and at
 * once); size 0 stops. */
void adhoc_lan_hello(AdhocLan *a, uint16_t port, const void *hello, size_t size, uint32_t interval_ms);
/* Matching client: listens for hellos on matching port `port` (0 stops). */
void adhoc_lan_hello_listen(AdhocLan *a, uint16_t port);
/* The oldest hello heard while listening, as adhoc_lan_pdp_recv. */
bool adhoc_lan_hello_recv(AdhocLan *a, uint8_t from[6], void *buf, size_t *size);

#endif
