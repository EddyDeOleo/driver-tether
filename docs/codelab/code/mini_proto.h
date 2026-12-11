/* Codelab step 1 protocol: identity devctl shared by mini_rm/client.
 *
 * Server reply shape ([16B struct _io_devctl_reply][payload] as ONE
 * _RESMGR_PTR part) verified on Day 1: without the header the client
 * gets rc=0 with a zeroed buffer (spikes/s2_rm/README.md section 6).
 */
#ifndef MINI_PROTO_H_INCLUDED
#define MINI_PROTO_H_INCLUDED

#include <devctl.h>
#include <sys/types.h>

typedef struct {
    pid_t pid;
    char label[64];
} mini_ident_t;

/* Custom devctl, class _DCMD_MISC (devctl.h), arbitrary sub-command. */
#define MINI_DCMD_IDENT __DIOTF(_DCMD_MISC, 0xC0, mini_ident_t)

#endif
