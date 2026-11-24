/***********************************************************
*                      K O U L E S                         *
*----------------------------------------------------------*
*  Atari ST / STDL backend                                 *
*----------------------------------------------------------*
*  stdl/sting.h  the parts of the STinG TCP/IP stack's     *
*                client interface network play uses        *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/

/*
 * Declared for a program built by gcc with 32-bit ints. STinG's
 * functions follow Pure C's cdecl convention: arguments on the stack at
 * their own sizes, a 16-bit int in two bytes, the caller removing them;
 * D0-D2, A0 and A1 may change, and the result, a pointer as much as an
 * integer, comes back in D0. So they are never called directly:
 * sting.c lays out each call's arguments as Pure C would and calls
 * through one small thunk. The layouts are STinG 1.26's (TRANSPRT.H),
 * two-byte aligned throughout, as the 68000 and Pure C have it. Taken
 * from atarist-sopwith's src/atari/sting.h, which found the ABI out.
 */

#ifndef KOULES_STING_H
#define KOULES_STING_H

#include <stdint.h>

/* the cookie STinG (and STiK before it) installs: the driver list */
#define STING_COOKIE      0x5354694BL   /* 'STiK' */
#define STING_MAGIC       "STiKmagic"
#define STING_TRANSPORT   "TRANSPORT_TCPIP"

typedef struct
{
  char            magic[10];
  void           *get_dftab;    /* DRV_HDR *get_dftab(const char *name) */
  void           *ETM_exec;
  void           *cfg;
  void           *basepage;
}
sting_drivers_t;

/* the transport layer (TPL): the client API, up to TCP_info */
typedef struct
{
  const char     *module;
  const char     *author;
  const char     *version;
  void           *KRmalloc, *KRfree, *KRgetfree, *KRrealloc;
  void           *get_err_text, *getvstr, *carrier_detect;
  void           *TCP_open, *TCP_close, *TCP_send, *TCP_wait_state,
                 *TCP_ack_wait;
  void           *UDP_open, *UDP_close, *UDP_send;
  void           *CNkick, *CNbyte_count, *CNget_char, *CNget_NDB,
                 *CNget_block;
  void           *housekeep, *resolve, *ser_disable, *ser_enable;
  void           *set_flag, *clear_flag, *CNgetinfo;
  void           *on_port, *off_port, *setvstr, *query_port, *CNgets;
  void           *ICMP_send, *ICMP_handler, *ICMP_discard;
  void           *TCP_info, *cntrl_port;
}
sting_tpl_t;

/* UDP_open's rport of 0: rhost points to a CAB, the whole address */
#define UDP_EXTEND 0

typedef struct
{
  uint16_t        lport;        /* local port, 0 for STinG to choose */
  uint16_t        rport;        /* remote port                       */
  uint32_t        rhost;        /* remote host, 0 passive            */
  uint32_t        lhost;        /* local host, 0 the route's         */
}
sting_cab_t;

typedef struct
{
  uint16_t        protocol;
  sting_cab_t     address;
  uint16_t        status;
}
sting_cib_t;

/* a received datagram (CNget_NDB): its block and itself are KRfree'd */
typedef struct sting_ndb
{
  char           *ptr;
  char           *ndata;
  uint16_t        len;
  struct sting_ndb *next;
}
sting_ndb_t;

/* error codes: every function returns one of these when it fails */
#define E_NORMAL        0
#define E_OBUFFULL      -1
#define E_NODATA        -2
#define E_EOF           -3
#define E_RRESET        -4
#define E_LISTEN        -10
#define E_NOCONNECTION  -12
#define E_LOCKED        -27

#endif
