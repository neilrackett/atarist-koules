/***********************************************************
*                      K O U L E S                         *
*----------------------------------------------------------*
*  Atari ST / STDL backend                                 *
*----------------------------------------------------------*
*  stdl/sock.c  upstream's datagram calls (sock.h) over    *
*               the STinG TCP/IP stack's UDP               *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/

/*
 * Upstream's network code speaks UDP through a handful of BSD socket
 * calls (sock.h): sockets bound to a local port that send to anyone and
 * receive from anyone. STinG has no sockets. It has connections, each
 * one local port and one remote host and port, or a passive one (no
 * remote) that takes the first datagram for its port from anyone and
 * belongs to that sender from then on. So a socket here is a local
 * port and the connections that share it:
 *
 *   - a passive connection, opened with the socket, which takes what
 *     arrives from a sender the socket has not met (a client's first
 *     packet to the server), and which then belongs to that sender;
 *     a socket given its port (the server's, which every client's
 *     first packet comes to) opens another for the next sender, and
 *     one choosing its own port talks to one peer and needs none;
 *   - a connection to each remote the socket sends to, opened at the
 *     first send with the socket's own local port (UDP_open's extended
 *     addressing: STinG takes the port as given, sharing it).
 *
 * A datagram goes to the connection bound to its sender if there is
 * one, which STinG prefers, and the socket's reads look at all of them.
 *
 * STinG does its work from its own 200Hz timer, so nothing here waits;
 * a connection found empty is not asked again within the same tick, as
 * asking holds its lock against STinG's own work. In supervisor mode,
 * where the game runs, STinG answers E_LOCKED where it would wait,
 * which is "not now". The STinG UDP source (th-otto/STinG,
 * proto/udp/udp.c) unlinks a closed connection with a loop that never
 * ends unless it is the newest open, so connections are closed newest
 * first: a socket closed early leaves its connections open, drained and
 * ignored, until everything opened after them has gone too.
 *
 * The call layer (the Pure C thunk and finding STinG) is
 * atarist-sopwith's src/atari/tcpcomm_sting.c's, which found the ABI out.
 */

#ifdef NETSUPPORT

/* run a few times a frame at most: built for size, which takes a
   quarter off the network code a game links (4K of 18K) */
#pragma GCC optimize ("Os")
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <mint/osbind.h>
#include <stdl/stdl_time.h>

#include "sock.h"
#include "sting.h"


#define NSOCK     10            /* the server's listener and per-client
                                   sockets, a client's two, the host's
                                   own client's                         */
#define NCONN     40            /* STinG connections over all of them   */
#define EPHEMERAL 23000         /* local ports this program chooses     */

typedef struct
{
  int16_t         handle;       /* STinG's                              */
  int8_t          fd;           /* the socket it belongs to             */
  uint8_t         dead;         /* its socket closed: waiting its turn  */
  uint32_t        rhost;        /* its remote: 0 while passive and not  */
  uint16_t        rport;        /* yet bound to a sender                */
  uint32_t        empty;        /* the tick it was last found empty     */
}
kconn_t;

static sting_tpl_t *tpl;
static kconn_t  conns[NCONN];   /* in the order they were opened        */
static int      nconns;
static uint16_t lports[NSOCK];  /* a socket's local port, 0 unused      */
static uint8_t  listens[NSOCK]; /* given its port: hears new senders    */
static uint16_t nextport = EPHEMERAL;
static uint32_t lastip;         /* the last datagram's sender           */
static int      lastport;
static uint32_t drained;        /* when the dead were last emptied      */

/* -1, with errno set */
static int
fail (int e)
{
  errno = e;
  return -1;
}

/* ---- calling STinG (atarist-sopwith's) -------------------------------- */

/* STinG function fn with the n bytes of arguments at args, laid out as
 * Pure C pushes them, first argument first and two-byte ints; D0 comes
 * back, which is a pointer as much as an integer */
static long
CallSting (void *fn, const void *args, int n)
{
  register long   d0 __asm__ ("d0");
  register const uint8_t *a0 __asm__ ("a0") = (const uint8_t *) args + n;
  register void  *a1 __asm__ ("a1") = fn;
  register long   d1 __asm__ ("d1") = n / 2;

  __asm__ volatile ("move.l	%%sp,%%a2\n\t"
		    "bra.s	2f\n"
		    "1:\tmove.w	-(%%a0),-(%%sp)\n"
		    "2:\tdbra	%%d1,1b\n\t"
		    "jsr	(%%a1)\n\t"
		    "move.l	%%a2,%%sp"
		    : "=r" (d0), "+r" (a0), "+r" (a1), "+r" (d1)
		    :
		    : "d2", "a2", "cc", "memory");
  return d0;
}

/* an argument block's size, checked against Pure C's */
#define ARGS(a, size) (void) sizeof (char[(sizeof (a) == (size)) ? 1 : -1])

static int16_t
UDP_open (uint32_t host, uint16_t port)
{
  struct { uint32_t host; uint16_t port; } a = { host, port };
  ARGS (a, 6);
  return (int16_t) CallSting (tpl->UDP_open, &a, sizeof (a));
}

static int16_t
UDP_close (int16_t handle)
{
  struct { int16_t handle; } a = { handle };
  ARGS (a, 2);
  return (int16_t) CallSting (tpl->UDP_close, &a, sizeof (a));
}

static int16_t
UDP_send (int16_t handle, const void *buf, int16_t len)
{
  struct { int16_t handle; const void *buf; int16_t len; } a =
    { handle, buf, len };
  ARGS (a, 8);
  return (int16_t) CallSting (tpl->UDP_send, &a, sizeof (a));
}

static int16_t
CNbyte_count (int16_t handle)
{
  struct { int16_t handle; } a = { handle };
  ARGS (a, 2);
  return (int16_t) CallSting (tpl->CNbyte_count, &a, sizeof (a));
}

static sting_ndb_t *
CNget_NDB (int16_t handle)
{
  struct { int16_t handle; } a = { handle };
  ARGS (a, 2);
  return (sting_ndb_t *) CallSting (tpl->CNget_NDB, &a, sizeof (a));
}

static sting_cib_t *
CNgetinfo (int16_t handle)
{
  struct { int16_t handle; } a = { handle };
  ARGS (a, 2);
  return (sting_cib_t *) CallSting (tpl->CNgetinfo, &a, sizeof (a));
}

static void
KRfree (void *p)
{
  struct { void *p; } a = { p };
  ARGS (a, 4);
  (void) CallSting (tpl->KRfree, &a, sizeof (a));
}

/* whether p could be memory this machine has: past the system variables
 * and below the ROMs in the first 16MB, or a TT's or Falcon's fast RAM up
 * to ramtop (in supervisor mode, as the game runs) */
static int
InRam (const void *p)
{
  uintptr_t       a = (uintptr_t) p;
  uintptr_t       ramtop = *(volatile uint32_t *) 0x5a4L;
  uint32_t        ramvalid = *(volatile uint32_t *) 0x5a8L;

  return (a >= 0x800 && a < 0x00e00000L)
    || (ramvalid == 0x1357bd13L && a >= 0x01000000L && a < ramtop);
}

static void    *
GetTable (sting_drivers_t * drivers, const char *name)
{
  struct { const char *name; } a = { name };
  const char    **table;

  ARGS (a, 4);
  table = (const char **) CallSting (drivers->get_dftab, &a, sizeof (a));
  if (InRam (table) && ((uintptr_t) table & 1) == 0
      && InRam (table[0]) && strcmp (table[0], name) == 0)
    return table;
  return NULL;
}

/* ---- finding STinG, and letting it go -------------------------------- */

static void
close_from (int keep)
{
  while (nconns > keep)
    {
      nconns--;
      (void) UDP_close (conns[nconns].handle);
    }
}

/* however the program ends, STinG must have the ports back: left open,
 * they are held until the machine is reset. atexit covers an orderly
 * exit, GEMDOS's terminate vector abort(), a failed assert and a crash */
static void     (*old_term) (void);

static void
term_handler (void)
{
  (void) Setexc (0x102, (void (*)()) old_term);
  close_from (0);
  if (old_term != NULL)
    old_term ();
}

static void
net_exit (void)
{
  close_from (0);
}

/* the cookie, read in supervisor mode (the game holds it throughout) */
static long
sting_cookie (void)
{
  long           *jar = *(long **) 0x5a0L;

  for (; jar != NULL && jar[0] != 0; jar += 2)
    if (jar[0] == STING_COOKIE)
      return jar[1];
  return 0;
}

const char     *
NetInit (void)
{
  sting_drivers_t *drivers;
  sting_tpl_t    *found = NULL;

  if (tpl != NULL)
    return NULL;
  drivers = (sting_drivers_t *) sting_cookie ();
  if (InRam (drivers) && ((uintptr_t) drivers & 1) == 0
      && memcmp (drivers->magic, STING_MAGIC, sizeof (STING_MAGIC)) == 0)
    found = GetTable (drivers, STING_TRANSPORT);
  if (found == NULL)
    return "Network play needs STinG, which is not loaded";
  if (!InRam (found->version) || strcmp (found->version, "01.20") < 0)
    return "Network play needs STinG 1.20 or later";
  tpl = found;
  atexit (net_exit);
  old_term = (void (*)(void)) Setexc (0x102, (void (*)()) term_handler);
  return NULL;
}

/* ---- addresses -------------------------------------------------------- */

/* a dotted quad, or 0 (names are not looked up) */
static uint32_t
parse_ip (const char *s)
{
  uint32_t        ip = 0;
  int             i;

  for (i = 0; i < 4; i++)
    {
      unsigned        v = 0, digits = 0;
      while (*s >= '0' && *s <= '9' && digits < 4)
	v = v * 10 + (unsigned) (*s++ - '0'), digits++;
      if (!digits || v > 255 || (i < 3 && *s++ != '.'))
	return 0;
      ip = ip << 8 | v;
    }
  return *s ? 0 : ip;
}

static void
format_ip (char *buf, uint32_t ip)
{
  sprintf (buf, "%u.%u.%u.%u", (unsigned) (ip >> 24),
	   (unsigned) (ip >> 16) & 255, (unsigned) (ip >> 8) & 255,
	   (unsigned) ip & 255);
}

/* this machine's address as others reach it, for the host to show its
 * players: the local end STinG gives a connection to somewhere out on
 * the default route, opened and closed at once (the newest, so closing
 * it is safe); NULL without STinG or a default route */
const char     *
NetLocalAddr (void)
{
  static char     buf[16];
  sting_cab_t     cab;
  sting_cib_t    *cib;
  uint32_t        ip = 0;
  int16_t         h;

  if (tpl == NULL)
    return NULL;
  cab.lport = 0;
  cab.rport = 9;
  cab.rhost = 0x01010101L;
  cab.lhost = 0;
  h = UDP_open ((uint32_t) (uintptr_t) & cab, UDP_EXTEND);
  if (h < 0)
    return NULL;
  cib = CNgetinfo (h);
  if (InRam (cib))
    ip = cib->address.lhost;
  (void) UDP_close (h);
  if (ip == 0)
    return NULL;
  format_ip (buf, ip);
  return buf;
}

/* ---- connections ------------------------------------------------------ */

static int
open_conn (int fd, uint32_t rhost, uint16_t rport)
{
  sting_cab_t     cab;
  int16_t         h;

  if (nconns >= NCONN)
    return -1;
  cab.lport = lports[fd];
  cab.rport = rport;
  cab.rhost = rhost;
  cab.lhost = 0;
  h = UDP_open ((uint32_t) (uintptr_t) & cab, UDP_EXTEND);
  if (h < 0)
    return -1;
  conns[nconns].handle = h;
  conns[nconns].fd = (int8_t) fd;
  conns[nconns].dead = 0;
  conns[nconns].rhost = rhost;
  conns[nconns].rport = rport;
  conns[nconns].empty = 0;
  return nconns++;
}

/* the sender a connection talks to, 0 for a passive one still waiting
 * for its first: STinG binds it to that sender for good, so it is asked
 * until it has one and remembered from then on; a listener then waits
 * for the next sender on another passive connection */
static uint32_t
bound (kconn_t * c)
{
  if (c->rhost == 0)
    {
      sting_cib_t    *cib = CNgetinfo (c->handle);
      if (InRam (cib) && cib->address.rhost)
	{
	  c->rhost = cib->address.rhost;
	  c->rport = cib->address.rport;
	  if (listens[c->fd])
	    (void) open_conn (c->fd, 0, 0);
	}
    }
  return c->rhost;
}

static uint32_t
tick (void)
{
  return STDL_GetHz200 ();
}

/* datagrams waiting on connection i, asked of STinG at most once a tick
 * while it has none; the dead ones' are thrown away */
static int
waiting (int i)
{
  kconn_t        *c = &conns[i];
  const uint32_t  now = tick ();
  int16_t         n;

  if (c->empty == now)
    return 0;
  n = CNbyte_count (c->handle);
  if (n > 0 && c->dead)
    {
      sting_ndb_t    *ndb;
      while (InRam (ndb = CNget_NDB (c->handle)))
	KRfree (ndb->ptr), KRfree (ndb);
      n = 0;
    }
  if (n <= 0)
    c->empty = now;
  return n > 0;
}

/* ---- sock.h ----------------------------------------------------------- */

int
CreateDgramSocket (int port)
{
  int             fd;

  if (tpl == NULL)
    return fail (ENOSYS);
  for (fd = 0; fd < NSOCK && lports[fd]; fd++)
    ;
  if (fd == NSOCK)
    return fail (EMFILE);
  listens[fd] = port != 0;
  if (port == 0)
    {
      port = nextport++;
      if (nextport >= EPHEMERAL + 2000)
	nextport = EPHEMERAL;
    }
  lports[fd] = (uint16_t) port;
  if (open_conn (fd, 0, 0) < 0)
    {
      lports[fd] = 0;
      return fail (ENOMEM);
    }
  return fd;
}

int
SocketClose (int fd)
{
  int             i, keep = nconns;

  if (fd < 0 || fd >= NSOCK || !lports[fd])
    return -1;
  for (i = 0; i < nconns; i++)
    if (conns[i].fd == fd)
      conns[i].dead = 1;
  lports[fd] = 0;
  /* newest first: the dead ones on top go now, the others wait */
  while (keep > 0 && conns[keep - 1].dead)
    keep--;
  close_from (keep);
  return 1;
}

int
GetPortNum (int fd)
{
  return fd >= 0 && fd < NSOCK ? lports[fd] : -1;
}

int
SocketReadable (int fd)
{
  int             i;

  for (i = 0; i < nconns; i++)
    if (conns[i].fd == fd && !conns[i].dead && waiting (i))
      return 1;
  /* the dead (a closed socket's, waiting for those opened after them)
     are drained as anyone reads, once a second */
  if (tick () - drained >= 200)
    {
      drained = tick ();
      for (i = 0; i < nconns; i++)
	if (conns[i].dead)
	  (void) waiting (i);
    }
  return 0;
}

/* the next datagram on fd, taken straight from the connections not
 * found empty this tick (SocketReadable has just counted them) */
int
DgramReceiveAny (int fd, char *buf, int size)
{
  const uint32_t  now = tick ();
  int             i;

  for (i = 0; i < nconns; i++)
    {
      kconn_t        *c = &conns[i];
      sting_ndb_t    *ndb;
      int             n;

      if (c->fd != fd || c->dead || c->empty == now)
	continue;
      ndb = CNget_NDB (c->handle);
      if (!InRam (ndb))
	{
	  c->empty = now;
	  continue;
	}
      n = ndb->len < size ? ndb->len : size;
      memcpy (buf, ndb->ndata, (size_t) n);
      KRfree (ndb->ptr);
      KRfree (ndb);
      lastip = bound (c);
      lastport = c->rport;
      return n;
    }
  return fail (EWOULDBLOCK);
}

/* the live connection of fd to ip:port, or -1; with ask, the passive
 * ones STinG may have bound since they were last read are asked too */
static int
find (int fd, uint32_t ip, int port, int ask)
{
  int             i;

  for (i = 0; i < nconns; i++)
    {
      kconn_t        *c = &conns[i];
      if (c->fd == fd && !c->dead && (c->rhost || (ask && bound (c)))
	  && c->rhost == ip && c->rport == port)
	return i;
    }
  return -1;
}

int
DgramSend (int fd, char *host, int port, char *sbuf, int size)
{
  const uint32_t  ip = parse_ip (host);
  int             i, r;

  if (fd < 0 || fd >= NSOCK || !lports[fd] || ip == 0)
    return fail (EINVAL);
  if ((i = find (fd, ip, port, 0)) < 0 && (i = find (fd, ip, port, 1)) < 0
      && (i = open_conn (fd, ip, (uint16_t) port)) < 0)
    return fail (ENOMEM);
  r = UDP_send (conns[i].handle, sbuf, (int16_t) size);
  if (r < 0)
    return fail (EWOULDBLOCK);
  return size;
}

/* formatted when asked: the host asks only of a new player's packets */
char           *
DgramLastaddr (void)
{
  static char     buf[16];
  static uint32_t shown;

  if (lastip != shown)
    {
      format_ip (buf, lastip);
      shown = lastip;
    }
  return buf;
}

int
DgramLastport (void)
{
  return lastport;
}

#endif /* NETSUPPORT */
