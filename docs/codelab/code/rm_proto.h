/* Codelab steps 3-5 protocol: HANG never returns, PING is instant. */
#ifndef RM_PROTO_H_INCLUDED
#define RM_PROTO_H_INCLUDED

#include <devctl.h>

#define RM_DCMD_HANG __DION(_DCMD_MISC, 0xC1)
#define RM_DCMD_PING __DION(_DCMD_MISC, 0xC2)

#endif
