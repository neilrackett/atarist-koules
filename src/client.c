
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
*  client.c network client routines                        *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
/*
 * Joining a game: the host runs every object, and this machine draws
 * what it sends, plays its sounds and explosions, and sends back its
 * own players' controls. Upstream's client had a loop of its own; the
 * game loop (koules.c) calls join_poll() at a frame's start and
 * join_frame() at its end instead, and runs no physics while client
 * is set. A failure, the host's leaving or its silence ends the game
 * and goes back to the menu, where upstream's client exited.
 */
/* run a few times a frame at most: built for size, which takes a
   quarter off the network code a game links (4K of 18K) */
#pragma GCC optimize ("Os")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sock.h"
#include "net.h"
#include "koules.h"
#include "client.h"
#ifdef NETSUPPORT
extern void     setnplayers (int n);
extern int      read_objects (unsigned char *buffer, int size, int nodata);
extern void     effect (int nos);
extern int      colour_in (int c);
extern void     cmenu2 (unsigned char *message, int size);
extern void     net_ended (const char *why);
extern void     net_menu_refresh (void);
extern void     net_takekeys (void);
extern int      ssound;
char            servername[16];
int             join_newframe;
static int      sock = -1;
static int      nodata;
static int      quited;
static int      port;
static int      allframes, realdisplayed;
static int      silent;
static long     rpos;
static long     rcount = 1;
static long     rrcount = 0;
static long     timeout = 1;
static int      nodisplayco = 0;
static unsigned char *buffer;	/* a message being put together */
struct c_table
  {
    void            (*func) (unsigned char *message, int size);
  };
static unsigned char *obuffer;	/* a datagram going out */
static unsigned char *ibuffer;	/* one received */
static unsigned char *rbuffer;	/* reliable messages not yet acknowledged */
static int      rposition;
static int      obufferpos;
#define WAITTIME 5
static void     csendbegining (unsigned char *message, int size);

static void
csetrrcount (long scount)
{
  int             size, pos = 0;
  long            count;
  if (scount <= rrcount)
    return;			/*Old repeated message */
  do
    {
      if (pos + 6 > rposition)
	break;
      GETLONG ((rbuffer + pos), count);
      GETSHORT ((rbuffer + pos) + 4, size);
      pos += size;
    }
  while (count < scount);
  if (pos > rposition)
    pos = rposition;
  memmove (rbuffer, rbuffer + pos, rposition - pos);
  rposition -= pos;
  rrcount = scount;
}

static void
cflushreliable (void)
{
  if (rposition)
    {
      PUTHEAD (SRELIABLE) memcpy (buffer + HEADSIZE, rbuffer, rposition);
      csendbegining (buffer, rposition + HEADSIZE);
    }
}

static void
csendbuffer (void)
{
  if (timeout)
    {
      timeout--;
      if (!timeout)
	{
	  cflushreliable ();
	  timeout = WAITTIME;
	}
    }
  if (!obufferpos)
    return;
  PUTLONG ((obuffer), rpos);
  if (DgramSend (sock, servername, port, (char *) obuffer, obufferpos + 4) <= 0
      && timeout == WAITTIME)
    timeout = 1;
  obufferpos = 0;
}
static void
csendbegining (unsigned char *message, int size)	/*send at more reliable beggining of packet */
{
  if (obufferpos + size + 6 > NETBUFFERSIZE)
    csendbuffer ();
  if (obufferpos + size + 6 > NETBUFFERSIZE)
    return;
  memmove (obuffer + size + 6, obuffer + 4, obufferpos);
  PUTSHORT ((obuffer + 4), size + 2);
  memcpy (obuffer + 6, message, size);
  obufferpos += size + 2;
}
static void
csendreliable (unsigned char *message, int size)
{
  if (size == 0)
    return;
  if (rposition + size + 6 > NETBUFFERSIZE)
    {
      join_close ("The host stopped answering");
      return;
    }
  PUTLONG ((rbuffer + rposition), rcount);
  rcount++;
  PUTSHORT ((rbuffer + rposition + 4), (size + 6));
  memcpy (rbuffer + rposition + 6, message, size);
  rposition += size + 6;
  timeout = 1;
}

static void
csend (unsigned char *message, int size)
{
  if (obufferpos + size + 2 + 4 > NETBUFFERSIZE)
    csendbuffer ();
  PUTSHORT ((obuffer + obufferpos + 4), size + 2);
  memcpy (obuffer + obufferpos + 6, message, size);
  obufferpos += size + 2;
}
static void
register_players (int n)
{
  PUTHEAD (SREGISTER);
  PUTCHAR ((buffer + 1), n);
  csendreliable (buffer, HEADSIZE + 1);
}
/* the menu's READY: upstream's START GAME */
void
start_game (void)
{
  if (!client)
    return;
  PUTHEAD (SSTART);
  csendreliable (buffer, HEADSIZE);
}
static void
GetPos (void)
{
  int             x = realdisplayed + 5;
  PUTHEAD (SPOS);
  PUTCHAR (buffer + HEADSIZE, x);
  csendreliable (buffer, HEADSIZE + 1);
}
static void
SendKeys (int player, int c)
{
  PUTHEAD (SKEY);
  PUTCHAR (buffer + HEADSIZE, c);
  PUTCHAR (buffer + HEADSIZE + 1, player);
  csendreliable (buffer, HEADSIZE + 2);
}
static void
SendRotation (int player, int c)
{
  PUTHEAD (SROT);
  PUTCHAR (buffer + HEADSIZE, c);
  PUTCHAR (buffer + HEADSIZE + 1, player);
  csendreliable (buffer, HEADSIZE + 2);
}
static void
SendControls (void)
{
  static struct control c[MAXROCKETS];
  int             i;
  for (i = 0; i < MAXROCKETS; i++)
    {
      if (control[i] && memcmp ((char *) &controls[i], (char *) &c[i], sizeof (controls[i])))
	{
	  memcpy ((char *) &c[i], (char *) &controls[i], sizeof (controls[i]));
	  switch (c[i].type)
	    {
	    case C_KEYBOARD:
	      SendKeys (i, c[i].mask);
	      break;
	    case C_RKEYBOARD:
	      SendRotation (i, c[i].mask);
	      break;
	    }
	}
    }
}
static void
Ready (void)
{
  PUTHEAD (SREADY);
  csendreliable (buffer, HEADSIZE);
}
static void
print (unsigned char *message, int size)
{
}
static void
quit (unsigned char *message, int size)
{
  char            why[48];
  int             n = size < (int) sizeof (why) - 1 ? size : (int) sizeof (why) - 1;
  if (n < 0)
    n = 0;
  memcpy (why, message, n);
  why[n] = 0;
  join_close (why[0] ? why : "The host ended the game");
}
static void
cexplosion (unsigned char *message, int size)
{
  int             x, y, type, letter, n;
  GETSHORT (message, x);
  GETSHORT ((message + 2), y);
  GETCHAR ((message + 4), type);
  GETCHAR ((message + 5), letter);
  GETCHAR ((message + 6), n);
  explosion (x, y, type, letter, n);
}
static void
coutro (unsigned char *message, int size)
{
  outro2 ();
  join_close ("The game is over");
}
static void
ccreatord_points (unsigned char *message, int size)
{
  int             x, y, radius, color;
  GETSHORT (message, x);
  GETSHORT ((message + 2), y);
  GETSHORT ((message + 4), radius);
  GETCHAR ((message + 6), color);
  creators_points (radius, x, y, colour_in (color));
}
static void
csound (unsigned char *message, int size)
{
  int             s;
  GETCHAR (message, s);
  Effect (s, next);
}

static void
cplayers (unsigned char *message, int size)
{
  int             s;
  GETCHAR (message, s);
  if (s > MAXROCKETS)
    s = MAXROCKETS;
  setnplayers (s);
  net_menu_refresh ();
}
static void
creg (unsigned char *message, int size)
{
  int             s;
  for (s = 0; s < MAXROCKETS; s++)
    if (message[s])
      control[s] = 1;
    else
      control[s] = 0;
  net_takekeys ();
  net_menu_refresh ();
}
static void
cpos (unsigned char *message, int size)
{
  if (gamemode != GAME || !read_objects ((unsigned char *) message, size, nodata))
    return;
  join_newframe = 1;
  nodata = 0;
}
static void
clevel (unsigned char *message, int size)
{
  int             nos;
  GETCHAR (message, lastlevel);
  GETCHAR (message + 1, nos);
  GETCHAR (message + 2, gameplan);
  gamemode = GAME;
#ifdef SOUND
  sound = ssound;
#endif
  gameplan_init ();
  clearpoints ();
  effect (nos);
  nodisplayco = 10;
  silent = 0;
  Ready ();
}
static void
cgame (unsigned char *message, int size)
{
  /* the level that follows brings the game (server.c) */
}
static void     creliable (unsigned char *message, int size);
static struct c_table ctable[NCMESSAGES] =
{
  {print},
  {quit},
  {cpos},
  {cexplosion},
  {ccreatord_points},
  {csound},
  {cplayers},
  {creg},
  {cmenu2},
  {clevel},
  {cgame},
  {creliable},
  {coutro}
};
static void
creliable (unsigned char *message, int size)
{
  int             pos = 0;
  while (pos + 7 <= size && !quited)
    {
      long            rpos1;
      int             size1;
      GETLONG ((message + pos), rpos1);
      if (rpos1 > rpos + 1)
	return;			/* one went missing: the next resend has it */
      GETSHORT ((message + pos + 4), size1);
      if (size1 < 7)
	return;
      if (rpos1 <= rpos)
	{
	  pos += size1;
	  continue;
	}
      rpos = rpos1;
      if (message[pos + 6] < NCMESSAGES && message[pos + 6] != CRELIABLE)
	ctable[message[pos + 6]].func ((message + pos + 7), size1 - 7);
      pos += size1;
    }
}
static void
process_message (void)
{
  int             bytes, pos = 4;
  long            scount;
  if ((bytes = DgramReceiveAny (sock, (char *) ibuffer, NETBUFFERSIZE)) < 4)
    return;
  silent = 0;
  GETLONG (ibuffer, scount);
  csetrrcount (scount);
  while (pos + 2 < bytes && !quited)
    {
      int             size;
      GETSHORT (ibuffer + pos, size);
      if (size < 3)
	break;
      if (pos + size <= bytes && ibuffer[pos + 2] < NCMESSAGES)
	ctable[ibuffer[pos + 2]].func ((ibuffer + pos + 3), size - 3);
      pos += size;
    }
}
static void
release (void)
{
  if (sock != -1)
    SocketClose (sock);
  sock = -1;
  free (buffer);
  buffer = obuffer = ibuffer = rbuffer = NULL;
}
#define VERSION 0
const char     *
join_open (void)
{
  static char     why[64];
  const char     *e;
  int             socket_c, bytes, gx, gy, tries;
  long            p;
  int             localplayers = nrockets;
  if ((e = NetInit ()) != NULL)
    return e;
  if ((buffer = malloc (4 * NETBUFFERSIZE)) == NULL)
    return "Not enough memory to join";
  obuffer = buffer + NETBUFFERSIZE;
  ibuffer = obuffer + NETBUFFERSIZE;
  rbuffer = ibuffer + NETBUFFERSIZE;
  rposition = obufferpos = 0;
  rpos = 0, rcount = 1, rrcount = 0, timeout = 1;
  quited = 0;
  if ((socket_c = CreateDgramSocket (0)) == -1)
    {
      release ();
      return "STinG would not open a port";
    }
/*Create connection message */
  memset (buffer, 0, INITPACKETSIZE);
  strcpy ((char *) buffer, "Koules");
  PUTCHAR (buffer + 7, VERSION);
  PUTSHORT (buffer + 8, GAMEWIDTH);
  PUTSHORT (buffer + 10, GAMEHEIGHT);
  p = (long) STDL_GetTicks () & 0xffffff;	/* upstream's pid */
  PUTLONG (buffer + 12, p);
  /* ask once a second for ten seconds; Esc gives up */
  bytes = 0;
  for (tries = 0; tries < 10 && bytes != REPLYSIZE; tries++)
    {
      uint32_t        t0 = STDL_GetTicks ();
      if (DgramSend (socket_c, servername, initport,
		     (char *) buffer, INITPACKETSIZE) == -1 && errno == EINVAL)
	{
	  SocketClose (socket_c);
	  release ();
	  return "That is not an address";
	}
      while (STDL_GetTicks () - t0 < 1000 && bytes != REPLYSIZE)
	{
	  UpdateInput ();
	  if (IsPressedEsc ())
	    {
	      while (IsPressedEsc ())
		UpdateInput ();
	      SocketClose (socket_c);
	      release ();
	      return "Gave up";
	    }
	  if (SocketReadable (socket_c))
	    bytes = DgramReceiveAny (socket_c, (char *) ibuffer, NETBUFFERSIZE);
	}
    }
  SocketClose (socket_c);
  if (bytes != REPLYSIZE)
    {
      release ();
      return "No answer: is a game hosted there?";
    }
  GETLONG (ibuffer, port);
  GETSHORT ((ibuffer + 4), gx);
  GETSHORT ((ibuffer + 6), gy);
  if (port == 0 && gy > GAMEHEIGHT)
    {
      release ();
      sprintf (why, "The host's field is too tall for this screen");
      return why;
    }
  if (port == 0 || gx != GAMEWIDTH)
    {
      release ();
      return "The host is full, or playing";
    }
  if ((sock = CreateDgramSocket (0)) == -1)
    {
      release ();
      return "STinG would not open a port";
    }
  /* the host's field: this screen's, or shorter (net.c) */
  if (gy / DIV != MAPHEIGHT)
    {
      extern void     kfield_set (int h);
      kfield_set (gy / DIV);
    }
  client = 1;
  for (p = 0; p < MAXROCKETS; p++)
    control[p] = 0;
  PUTHEAD (SINIT);
  p = GetPortNum (sock);
  PUTLONG (buffer + HEADSIZE, p);
  csendreliable (buffer, 4 + HEADSIZE);
  Ready ();
  register_players (localplayers);
  realdisplayed = 25;
  GetPos ();
  realdisplayed = 0;
  allframes = 0;
  silent = 0;
  nodata = 0;
  csendbuffer ();
  return (NULL);
}
void
join_close (const char *why)
{
  static int      n;
  if (!client || quited)
    return;
  quited = 1;
  PUTHEAD (SQUIT);
  strcpy ((char *) (buffer + HEADSIZE), why);
  for (n = 0; n < 5; n++)
    {				/*repeat quiting messages to make sure that
				   all clients received it */
      csend (buffer, strlen (why) + HEADSIZE + 1);
      csendbuffer ();
    }
  release ();
  client = 0;
  net_ended (why);
}
void
join_poll (void)
{
  int             n = 0;
  if (!client)
    return;
  join_newframe = 0;
  if (nodisplayco)
    nodisplayco--;
  nodata++;
  while (!quited && n++ < 8 && SocketReadable (sock))
    process_message ();
  if (client && ++silent > NETSILENCE * 3)
    join_close ("Lost the host");
  if (nodisplayco)
    join_newframe = 0;
}
void
join_frame (int displayed)
{
  if (!client)
    return;
  if (displayed)
    realdisplayed++;
  if (++allframes == 25)
    {
      GetPos ();
      allframes = 0;
      realdisplayed = 0;
    }
  SendControls ();
  csendbuffer ();
}
#endif
