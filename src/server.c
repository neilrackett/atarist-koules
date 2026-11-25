
/***********************************************************
*                      K O U L E S                         *
*----------------------------------------------------------*
*  C1995 JAHUSOFT                                          *
*        Jan Hubicka                                       *
*        Dukelskych Bojovniku 1944                         *
*        390 03 Tabor                                      *
*        Czech Republic                                    *
*        Phone: 0041-361-32613                             *
*        eMail: hubicka@limax.paru.cas.cz                  *
*----------------------------------------------------------*
*   Copyright(c)1995,1996 by Jan Hubicka.See README for    *
*                    licence details.                      *
*----------------------------------------------------------*
*  server.c network server routines                        *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
/* Server part of network code..It is bit ugly but - my first network
   program at all. It use nice and powerfull socklib from xpilot game.
   Thanks to authors. It use unreiable UDP datagram sockets because
   stream ones are too slow for as fast game. It needs to transfer packet
   to every client by every frame= 25*number of clients packets per second.
   Game packet has folowin format:

   1 byte header + data. Header is number of function(event).

   Game packets are buffered and sent in bigger ones every freame.
   They have following format:

   2 byte size, Game packet, 2 byte size, Game packet .....4byte number
   of last reiable packet.

   I also use special code for reiable packets. (some of events are critical
   so they must be transfered-as registering of players,changing of game mode,
   starting new level etc...I use special buffer for them..They are buffered
   and sent to clients every 5 frames util server will not receive piggyback
   from client(at the end of normal packet) Reiable packets are transfered as
   normal game packets using special CREIABLE ans SREIABLE Game function.
 */
/*
 * The Atari's host. Upstream's server was a process of its own with
 * no screen, and every player a client; a TOS machine runs one
 * program, so the host here is the game itself, playing with its own
 * players as well as serving everyone else's (a listen server). Its
 * players are rockets 0 up, the others' after them; the game loop
 * (koules.c) calls host_poll() before a frame's physics and
 * host_frame() after it, where upstream had a loop of its own.
 *
 * The wire is upstream's, message for message, so its clients can
 * join (untested). What changed besides: the buffers are allocated
 * when hosting starts, and are 4K rather than 64K (net.h); a client
 * that leaves or goes silent drops out rather than ending the game;
 * a failure ends the game rather than the program; and upstream's
 * conn[client] - `client', the global "this is a client" flag, 0 on
 * a server - where conn[i] was meant, is conn[i].
 */
/* run a few times a frame at most: built for size, which takes a
   quarter off the network code a game links (4K of 18K) */
#pragma GCC optimize ("Os")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sock.h"
#include "koules.h"
#include "server.h"
#include "net.h"
#ifdef NETSUPPORT
#define MAXCLIENTS (MAXROCKETS - 1)	/* the host plays too */
char            acceled[5];
int             initport = DEFAULTINITPORT;
const char     *host_address;
int             host_lobby;
static int      Socket = -1;
static unsigned char *buffer;	/* a message being put together */
static unsigned char *ibuffer;	/* a datagram received          */
static int      connected;
static int      hostplayers;	/* rockets 0 up are the host's  */
static int      pregame;	/* frames waiting for "ready"   */
static int      started;	/* the game has begun: no joins */
#define WAITTIME 5		/*time for piggybacking in frames(1/25 sec) */
static struct conn
  {
    int             socket;	/*socket to client */
    int             port;	/*port of client */
    long            magic;	/*magic number */
    char            hostname[16];
    unsigned char   obuffer[NETBUFFERSIZE];	/*output buffer for unreliable messages */
    unsigned char   rbuffer[NETBUFFERSIZE];	/*reliable messages */
    unsigned char   initmessage[REPLYSIZE];	/*initialization message */
    int             counter;
    int             itimeout;	/*timeout for resending initialization packet */
    int             timeout;
    int             failed;
    int             sent;
    int             opos;	/*possition in output buffer */
    int             rpos;	/*possition in reliable */
    int             dispframes;
    int             sentframes;
    int             allframes;
    long            rcount;	/*counter of reiable messages */
    long            rrcount;	/*counter of reiable messages received from client */
    long            ircount;	/*counter of reiable messages sent by client */
    int             ready;	/*is client ready to receive messages? */
    int             started;	/*has it said it is ready to start? */
    int             gone;	/*left, or silent too long */
    int             silent;	/*frames since it last sent */
    int             idle;	/*frames since it was sent anything */
  }
               *conn;
static unsigned char Clientmap[MAXROCKETS];	/* rocket -> client */
struct s_table
  {
    void            (*func) (int client, unsigned char *message, int size);
  };

static void     ssend (int client, unsigned char *message, int size);
static void     ssendbegining (int client, unsigned char *message, int size);
static void     ssendreliable (int client, unsigned char *message, int size);
static void     ssendallreliable (unsigned char *message, int size);
static void     ssendbuffers (void);
extern int      write_objects (unsigned char *buffer);
extern int      colour_out (int c);
extern void     net_ended (const char *why);

/* the client's players let go of their controls */
static void
drop (int client, const char *why)
{
  int             i;
  if (conn[client].gone)
    return;
  conn[client].gone = 1;
  conn[client].ready = 1;	/* nobody waits for it */
  for (i = hostplayers; i < nrockets; i++)
    if (Clientmap[i] == client)
      controls[i].type = C_KEYBOARD, controls[i].mask = 0;
  if (!started)
    {
      /* gone before the start: its players go too, where nobody
         joined after it (they would otherwise have to be renumbered) */
      unsigned char   m[HEADSIZE + 1];
      while (nrockets > hostplayers && conn[Clientmap[nrockets - 1]].gone)
	nrockets--;
      PUTCHAR (m, CPLAYERS);
      PUTCHAR (m + HEADSIZE, nrockets);
      ssendallreliable (m, HEADSIZE + 1);
    }
  host_lobby++;
}

static void
sinit (int client, unsigned char *message, int size)
{
  long            port;
  GETLONG (message, port);
  if (!port)
    {
      drop (client, "refused the connection");
      return;
    }
  /* where its datagrams come from, not the port it names: behind a
     router that translates addresses the two are not the same */
  conn[client].port = DgramLastport ();
  conn[client].itimeout = 0;
  host_lobby++;
}
static void
sprint (int client, unsigned char *message, int size)
{
}
static void
squit (int client, unsigned char *message, int size)
{
  drop (client, "left");
}
static void
spos (int client, unsigned char *message, int s)
{
  if (conn[client].ready)
    {
      int             x;
      GETCHAR (message, x);
      conn[client].dispframes = x * 2;	/*Take some time for transfer next information */
      conn[client].allframes = 25 * 2;
      conn[client].sentframes = 0;
    }
}
/* a remote player's controls, if the player is the client's */
static int
theirs (int client, int p)
{
  return p >= hostplayers && p < nrockets && Clientmap[p] == client;
}
static void
sjoystick (int client, unsigned char *message, int s)
{
  int             p, x;
  GETCHAR (message + 5, p);
  if (!theirs (client, p))
    return;
  controls[p].type = C_JOYSTICK1;
  GETSHORT (message, x);
  controls[p].jx = x;
  GETSHORT (message + 2, x);
  controls[p].jy = x;
  GETCHAR (message + 4, controls[p].mask);
}
static void
smouse (int client, unsigned char *message, int s)
{
  int             p;
  GETCHAR (message + 5, p);
  if (!theirs (client, p))
    return;
  controls[p].type = C_MOUSE;
  GETSHORT (message, controls[p].mx);
  GETSHORT (message + 2, controls[p].my);
  GETCHAR (message + 4, controls[p].mask);
}
static void
skeys (int client, unsigned char *message, int s)
{
  int             p;
  GETCHAR (message + 1, p);
  if (!theirs (client, p))
    return;
  controls[p].type = C_KEYBOARD;
  GETCHAR (message, controls[p].mask);
#ifdef KOULES_NETTEST
  fprintf (stderr, "koulnet: player %d keys %d\n", p + 1, controls[p].mask);
#endif
}
static void
srot (int client, unsigned char *message, int s)
{
  int             p;
  GETCHAR (message + 1, p);
  if (!theirs (client, p))
    return;
  controls[p].type = C_RKEYBOARD;
  GETCHAR (message, controls[p].mask);
}
static void
sready (int client, unsigned char *message, int s)
{
  conn[client].ready = 1;
  conn[client].dispframes = 0;	/*Take some time for transfer next information */
  conn[client].allframes = 0;
  conn[client].sentframes = 0;
}
static void
sreg (int client, unsigned char *message, int s)
{
  int             n, i;
  GETCHAR (message, n)
    PUTHEAD (CREG);
  if (started)
    n = 0;			/* too late: the game has begun */
  for (i = 0; i < MAXROCKETS; i++)
    buffer[i + HEADSIZE] = 0;
  for (i = nrockets; i < nrockets + n && i < MAXROCKETS; i++)
    {
      buffer[i + HEADSIZE] = 1;
      Clientmap[i] = client;
      controls[i].type = C_KEYBOARD;
      controls[i].mask = 0;
    }
  nrockets = i;
  ssendreliable (client, buffer, HEADSIZE + MAXROCKETS);
  PUTHEAD (CPLAYERS);
  PUTCHAR (buffer + 1, nrockets)
    ssendallreliable (buffer, HEADSIZE + 1);
  /* upstream waited for every client to register; here a client
     sets its controls up as soon as it has its players */
  PUTHEAD (CMENU2);
  ssendreliable (client, buffer, HEADSIZE);
  host_lobby++;
}
void
SEffect (int level, int nos)
{
  int             i;
  PUTHEAD (CLEVEL);
  PUTCHAR (buffer + 1, lastlevel)
    PUTCHAR (buffer + 2, nos)
    PUTCHAR (buffer + 3, gameplan)
    for (i = 0; i < connected; i++)
    if (!conn[i].gone)
      conn[i].ready = 0;
  ssendallreliable (buffer, HEADSIZE + 3);
  /* now, before the host's own briefing holds this machine */
  ssendbuffers ();
  pregame = 0;
}
static void
sstart (int client, unsigned char *message, int s)
{
  conn[client].started = 1;
  host_lobby++;
}
static void     sreliable (int i, unsigned char *message, int size);
static struct s_table stable[NSMESSAGES] =
{
  {sprint},
  {squit},
  {spos},
  {sreg},
  {sstart},
  {sready},
  {sjoystick},
  {smouse},
  {srot},
  {skeys},
  {sreliable},
  {sinit},
};
static void
sreliable (int i, unsigned char *message, int size)
{
  int             pos = 0;
  while (pos + 7 <= size)
    {
      long            rpos1;
      int             size1;
      GETLONG ((message + pos), rpos1);
      if (rpos1 > conn[i].ircount + 1)
	return;			/* one went missing: the next resend has it */
      GETSHORT ((message + pos + 4), size1);
      if (size1 < 7)
	return;
      if (rpos1 <= conn[i].ircount)
	{
	  pos += size1;
	  continue;
	}
      conn[i].ircount = rpos1;
      if (message[pos + 6] < NSMESSAGES && message[pos + 6] != SRELIABLE)
	stable[message[pos + 6]].func (i, (message + pos + 7), size1 - 7);
      pos += size1;
    }
}

static void
sflushreliable (int i)
{
  if (conn[i].rpos)
    {
      PUTHEAD (CRELIABLE) memcpy (buffer + HEADSIZE, conn[i].rbuffer, conn[i].rpos);
      ssendbegining (i, buffer, conn[i].rpos + HEADSIZE);
    }
}
static void
ssendbuffer (int client)
{
  int             result;
  if (conn[client].gone)
    {
      conn[client].opos = 0;
      return;
    }
  if (conn[client].itimeout)
    {
      conn[client].itimeout--;
      if (!conn[client].itimeout)
	{
	  if (Socket != -1)
	    DgramSend (Socket, conn[client].hostname, conn[client].port,
		       (char *) conn[client].initmessage, sizeof (conn[client].initmessage));
	  conn[client].itimeout = WAITTIME;
	}
      return;
    }
  if (conn[client].timeout)
    {
      conn[client].timeout--;
      if (!conn[client].timeout)
	{
	  sflushreliable (client);
	  conn[client].timeout = WAITTIME;
	}
    }
  /* nothing to say for a second: the header alone, which carries
     what has been received and says the host is still there */
  if (!conn[client].opos && ++conn[client].idle < 25)
    return;
  conn[client].idle = 0;
  PUTLONG (conn[client].obuffer, conn[client].ircount);
  conn[client].failed = 0;
  if ((result = DgramSend (conn[client].socket, conn[client].hostname, conn[client].port,
		(char *) conn[client].obuffer, conn[client].opos + 4)) <= 0)
    {
      if (errno == EWOULDBLOCK || errno == EAGAIN || result >= 0)
	{
	  if (conn[client].timeout == WAITTIME)
	    conn[client].timeout = 1;
	  conn[client].failed = 1;
	}
      else
	drop (client, "could not be sent to");
    }
  conn[client].opos = 0;
}

static void
ssendbuffers (void)
{
  int             i;
  for (i = 0; i < connected; i++)
    ssendbuffer (i);
}
static void
setrrcount (int i, long scount)
{
  int             size, pos = 0;
  long            count;
  if (scount <= conn[i].rrcount)
    return;			/*Old repeated message */
  do
    {
      if (pos + 6 > conn[i].rpos)
	break;
      GETLONG ((conn[i].rbuffer + pos), count);
      GETSHORT ((conn[i].rbuffer + pos) + 4, size);
      pos += size;
    }
  while (count < scount);
  if (pos > conn[i].rpos)
    pos = conn[i].rpos;
  memmove (conn[i].rbuffer, conn[i].rbuffer + pos, conn[i].rpos - pos);
  conn[i].rpos -= pos;
  conn[i].rrcount = scount;
}
static void
ssendreliable (int client, unsigned char *message, int size)
{
  if (size == 0 || conn[client].gone)
    return;
  if (conn[client].rpos + size + 6 > NETBUFFERSIZE)
    {
      drop (client, "stopped answering");
      return;
    }

  PUTLONG ((conn[client].rbuffer + conn[client].rpos), conn[client].rcount);
  conn[client].rcount++;
  PUTSHORT ((conn[client].rbuffer + conn[client].rpos + 4), (size + 6));
  memcpy (conn[client].rbuffer + conn[client].rpos + 6, message, size);
  conn[client].rpos += size + 6;
  conn[client].timeout = 1;
}
static void
ssend (int client, unsigned char *message, int size)
{
  if (conn[client].opos + size + 6 > NETBUFFERSIZE)
    ssendbuffer (client);
  if (conn[client].opos + size + 6 > NETBUFFERSIZE)
    return;
  PUTSHORT ((conn[client].obuffer + conn[client].opos + 4), size + 2);
  memcpy (conn[client].obuffer + conn[client].opos + 6, message, size);
  conn[client].opos += size + 2;
}
static void
ssendbegining (int client, unsigned char *message, int size)	/*send at more reliable beggining of packet */
{
  if (conn[client].opos + size + 6 > NETBUFFERSIZE)
    ssendbuffer (client);
  if (conn[client].opos + size + 6 > NETBUFFERSIZE)
    return;
  memmove (conn[client].obuffer + size + 6, conn[client].obuffer + 4, conn[client].opos);
  PUTSHORT ((conn[client].obuffer + 4), size + 2);
  memcpy (conn[client].obuffer + 6, message, size);
  conn[client].opos += size + 2;
}
/* to those playing, for what only matters while it is seen */
static void
ssendallr (unsigned char *message, int size)
{
  int             n;
  for (n = 0; n < connected; n++)
    {
      if (conn[n].ready && !conn[n].gone)
	ssend (n, message, size);
    }
}
static void
ssendallreliable (unsigned char *message, int size)
{
  int             n;
  for (n = 0; n < connected; n++)
    {
      ssendreliable (n, message, size);
    }
}
static void
ssendall (unsigned char *message, int size)
{
  int             n;
  for (n = 0; n < connected; n++)
    {
      if (!conn[n].gone)
	ssend (n, message, size);
    }
}
static void
closeSockets (void)
{
  int             n;
  /* newest first, as STinG wants them (stdl/sock.c) */
  for (n = connected - 1; n >= 0; n--)
    SocketClose (conn[n].socket);
  if (Socket != -1)
    SocketClose (Socket);
  Socket = -1;
}
void
host_close (const char *why)
{
  int             n, i;
  if (!server)
    return;
  PUTHEAD (CQUITS);
  strcpy ((char *) (buffer + HEADSIZE), why);
  for (n = 0; n < 5; n++)
    {				/*repeat quiting messages to make sure that
				   all clients received it */
      ssendall (buffer, strlen (why) + HEADSIZE + 1);
      ssendbuffers ();
    }
  closeSockets ();
  free (conn);
  free (buffer);
  conn = NULL;
  buffer = ibuffer = NULL;
  server = 0;
  connected = 0;
  for (i = 0; i < MAXROCKETS; i++)
    control[i] = 1;
  nrockets = hostplayers;
  net_ended (why);
}
int
PlaySound (int s)
{
  PUTHEAD (CSOUND);
  PUTCHAR ((buffer + HEADSIZE), s);
  ssendallr (buffer, HEADSIZE + 1);
  return 0;
}
void
Explosion (int x, int y, int type, int letter, int n)
{
  PUTHEAD (CEXPLOSSION);
  PUTSHORT ((buffer + HEADSIZE), x);
  PUTSHORT ((buffer + HEADSIZE + 2), y);
  PUTCHAR ((buffer + HEADSIZE + 4), type);
  PUTCHAR ((buffer + HEADSIZE + 5), letter);
  PUTCHAR ((buffer + HEADSIZE + 6), n);
  ssendallr (buffer, HEADSIZE + 7);
}
void
Outro (void)
{
  int             i;
  PUTHEAD (COUTRO);
  ssendallreliable (buffer, HEADSIZE);
  for (i = 0; i < connected; i++)
    conn[i].ready = 0;
  ssendbuffers ();
}
void
CreatorsPoints (int radius, int x, int y, int color)
{
  PUTHEAD (CCREATOR);
  PUTSHORT ((buffer + HEADSIZE), x);
  PUTSHORT ((buffer + HEADSIZE + 2), y);
  PUTSHORT ((buffer + HEADSIZE + 4), radius);
  PUTCHAR ((buffer + HEADSIZE + 6), colour_out (color));
  ssendallr (buffer, HEADSIZE + 7);
}

static int
contact (void)
{
  int             bytes;
  int             sock, my_port;
  int             accept = 1;
  struct conn    *connp;
  if ((bytes = DgramReceiveAny (Socket, (char *) ibuffer, NETBUFFERSIZE)) <= 3)
    return 0;
/*It is client's connection message? */
  if (memcmp ("Koules", ibuffer, 7) || bytes != INITPACKETSIZE)
    return 0;
  {
    int             x;
    GETSHORT (ibuffer + 8, x);
    if (x < GAMEWIDTH)
      accept = 0;
    GETSHORT (ibuffer + 10, x);
    if (x < GAMEHEIGHT)
      accept = 0;
    if (connected >= MAXCLIENTS || nrockets >= MAXROCKETS || started)
      accept = 0;
  }
  connp = conn + (connected < MAXCLIENTS ? connected : MAXCLIENTS - 1);
  {
    int             i;
    long            magic;
    GETLONG (ibuffer + 12, magic);
    for (i = 0; i < connected; i++)
      {
	if (conn[i].magic == magic && !strcmp (conn[i].hostname, DgramLastaddr ()))
	  return 0;
	/* We've received old repeated message */
      }
    if (accept)
      {
	memset (connp, 0, sizeof (*connp));
	connp->magic = magic;
      }
  }
  if (!accept)
    {
      /* port 0: refused, with the size of the field it would need */
      unsigned char   no[REPLYSIZE];
      PUTLONG (no, 0);
      PUTSHORT (no + 4, GAMEWIDTH);
      PUTSHORT (no + 6, GAMEHEIGHT);
      DgramSend (Socket, DgramLastaddr (), DgramLastport (), (char *) no, sizeof (no));
      return 0;
    }
  strcpy (connp->hostname, DgramLastaddr ());
  connp->rcount = 1;
  if ((sock = CreateDgramSocket (0)) == -1)
    return 0;
  if ((my_port = GetPortNum (sock)) <= 0)
    {
      SocketClose (sock);
      return 0;
    }
  connp->socket = sock;
  connp->port = DgramLastport ();
  connp->itimeout = WAITTIME;
  PUTLONG (connp->initmessage, my_port);
  PUTSHORT ((connp->initmessage) + 4, GAMEWIDTH);
  PUTSHORT ((connp->initmessage) + 6, GAMEHEIGHT);
  DgramSend (Socket, DgramLastaddr (), DgramLastport (),
	     (char *) connp->initmessage, sizeof (connp->initmessage));
  connected++;
  host_lobby++;
  return 1;
}
static void
client_message (int i)
{
  long            scount;
  int             bytes, pos = 4;
  struct conn    *c = &conn[i];
  if ((bytes = DgramReceiveAny (c->socket, (char *) ibuffer, NETBUFFERSIZE)) <= 4)
    return;
  c->silent = 0;
  if (c->gone)
    return;
  GETLONG (ibuffer, scount);
  setrrcount (i, scount);
  while (pos + 2 < bytes)
    {
      int             size;
      GETSHORT (ibuffer + pos, size);
      if (size < 3)
	break;
      if (pos + size <= bytes && ibuffer[pos + 2] < NSMESSAGES)
	stable[ibuffer[pos + 2]].func (i, (ibuffer + pos + 3), size - 3);
      pos += size;
    }
}
static void
wposs (void)
{
  int             size;
  int             i;
  PUTHEAD (CPOS);
  size = write_objects (buffer + 1);
  for (i = 0; i < connected; i++)
    {
      conn[i].sent = 0;
      if (conn[i].gone)
	continue;
      if ((conn[i].dispframes >
	   conn[i].sentframes && conn[i].ready) || (
				 conn[i].failed && conn[i].sent))
	{
	  conn[i].counter += conn[i].dispframes;
	  if ((conn[i].counter > conn[i].allframes) ||
	      (conn[i].failed && conn[i].sent))
	    {
	      conn[i].sent = 1;
	      conn[i].sentframes++;
	      conn[i].counter -= conn[i].allframes;
	      ssend (i, buffer, size + HEADSIZE);
	    }
	}
    }
  for (i = 0; i < 5; i++)
    acceled[i] = 0;
}

void
host_poll (void)
{
  int             i;
  if (!server)
    return;
  if (Socket != -1)
    while (SocketReadable (Socket))
      if (!contact ())
	break;
  for (i = 0; i < connected; i++)
    {
      int             n = 0;
      /* a few a frame: one slow frame must not become a backlog */
      while (n++ < 8 && SocketReadable (conn[i].socket))
	client_message (i);
      if (!conn[i].gone && ++conn[i].silent > NETSILENCE * 3)
	drop (i, "went silent");
    }
  if (gamemode == PREGAME)
    {
      /* the level starts when everyone has its briefing over, or
         after ten seconds without the slow */
      int             all = 1;
      for (i = 0; i < connected; i++)
	if (!conn[i].ready)
	  all = 0;
      if (all || ++pregame > NETSILENCE)
	gamemode = GAME, tbreak = 1;
    }
}
void
host_frame (void)
{
  if (!server)
    return;
  if (gamemode == GAME || gamemode == PREGAME)
    wposs ();
  ssendbuffers ();
}
void
host_start (void)
{
  int             i;
  if (Socket != -1)
    SocketClose (Socket), Socket = -1;	/* no more joining */
  started = 1;
  for (i = 0; i < connected; i++)
    if (!conn[i].gone && conn[i].itimeout)
      drop (i, "did not finish joining");
  /* upstream sent CGAME here, and its clients answer it "ready",
     which would cross the level's CLEVEL that follows at once: the
     level brings every client into the game by itself */
}
int
host_joined (void)
{
  int             i, n = 0;
  for (i = 0; server && i < connected; i++)
    if (!conn[i].gone)
      n++;
  return n;
}
/* player n's machine, its state in brackets; NULL for the host's */
const char     *
host_player (int n)
{
  static char     s[32];
  struct conn    *c;
  if (!server || n < hostplayers || n >= nrockets)
    return NULL;
  c = &conn[Clientmap[n]];
  sprintf (s, "%s%s", c->hostname,
	   c->gone ? " LEFT" : c->started ? " READY" : "");
  return s;
}
const char     *
host_open (void)
{
  const char     *why;
  int             i;
  if ((why = NetInit ()) != NULL)
    return why;
  conn = malloc (MAXCLIENTS * sizeof (*conn));
  buffer = malloc (2 * NETBUFFERSIZE);
  if (conn == NULL || buffer == NULL)
    {
      free (conn), free (buffer);
      conn = NULL, buffer = NULL;
      return "Not enough memory to host";
    }
  ibuffer = buffer + NETBUFFERSIZE;
  if ((Socket = CreateDgramSocket (initport)) == -1)
    {
      free (conn), free (buffer);
      conn = NULL, buffer = NULL;
      return "STinG would not listen on port 12345";
    }
  host_address = NetLocalAddr ();
  connected = 0;
  started = 0;
  hostplayers = nrockets;
  for (i = 0; i < MAXROCKETS; i++)
    control[i] = i < hostplayers;
  server = 1;
  host_lobby++;
  return NULL;
}
#endif
