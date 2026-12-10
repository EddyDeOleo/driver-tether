/* S2 protocol: identity devctl shared by s2_rm.c and s2_client.c.
 *
 * Server reply format (verified against libi2c-master.a send.o,
 * then empirically): [16B struct _io_devctl_reply][s2_ident_t payload],
 * returned as ONE _RESMGR_PTR part. hdr={0,0,sizeof(payload),0}.
 */
#ifndef S2_PROTO_H_INCLUDED
#define S2_PROTO_H_INCLUDED

#include <devctl.h>
#include <sys/types.h>

typedef struct {
    pid_t pid;
    char label[64];
} s2_ident_t;

/* Custom devctl: class _DCMD_MISC (0x05, devctl.h:109), arbitrary sub-cmd. */
#define S2_DCMD_IDENT __DIOTF(_DCMD_MISC, 0xE0, s2_ident_t)

#endif
