/*
 * NETPROBE - the STinG datagram layer (src/stdl/sock.c) between two
 * machines, in upstream Koules's handshake's shape: a client's first
 * packet to the server's port, a reply naming a port of the client's
 * own on the server, a second socket of the client's sending there,
 * then 50 round trips timed on the 200Hz clock.
 *
 * NETPROBE.CFG beside it says which end it is: "server" or
 * "client A.B.C.D" (the server's address). It prints "NETPROBE: ..."
 * lines and ends; the server serves one client.
 *
 * Copyright(c)2026 by Neil Rackett, GPL-2.0-or-later as Koules.
 */
#include <stdio.h>
#include <string.h>
#include <stdl/stdl.h>
#include "sock.h"

#define PORT 12345
#define TRIPS 50

static unsigned long
ticks (void)
{
  return *(volatile unsigned long *) 0x4BAUL;
}

/* a datagram on fd within limit ticks, or -1 */
static int
wait_for (int fd, char *buf, int size, unsigned long limit)
{
  const unsigned long t0 = ticks ();
  while (ticks () - t0 < limit)
    if (SocketReadable (fd))
      return DgramReceiveAny (fd, buf, size);
  return -1;
}

static int
server (void)
{
  char            buf[64], host[16];
  int             lis, cli, n, i;
  unsigned        port;

  lis = CreateDgramSocket (PORT);
  printf ("NETPROBE: server listening on %d (socket %d)\n", PORT, lis);
  if ((n = wait_for (lis, buf, sizeof (buf), 200L * 120)) <= 0)
    return printf ("NETPROBE: no client in 2 minutes\n"), 1;
  buf[n < 63 ? n : 63] = 0;
  strcpy (host, DgramLastaddr ());
  printf ("NETPROBE: '%s' from %s:%d\n", buf, host, DgramLastport ());
  cli = CreateDgramSocket (0);
  port = (unsigned) GetPortNum (cli);
  sprintf (buf, "port %u", port);
  DgramSend (lis, host, DgramLastport (), buf, (int) strlen (buf) + 1);
  printf ("NETPROBE: told it %s\n", buf);
  for (i = 0; i < TRIPS + 1; i++)
    {
      if ((n = wait_for (cli, buf, sizeof (buf), 200L * 10)) <= 0)
	return printf ("NETPROBE: client went quiet after %d\n", i), 1;
      DgramSend (cli, DgramLastaddr (), DgramLastport (), buf, n);
    }
  printf ("NETPROBE: echoed %d, from %s:%d\n", i, DgramLastaddr (),
	  DgramLastport ());
  SocketClose (cli);
  SocketClose (lis);
  printf ("NETPROBE: server done\n");
  return 0;
}

static int
client (char *host)
{
  char            buf[64];
  int             a, b, n, i, lost = 0;
  unsigned        port = 0;
  unsigned long   t, total = 0, worst = 0;

  a = CreateDgramSocket (0);
  for (i = 0; i < 10; i++)
    {
      DgramSend (a, host, PORT, (char *) "Koules hello", 13);
      if ((n = wait_for (a, buf, sizeof (buf), 200)) > 0)
	break;
    }
  if (i == 10)
    return printf ("NETPROBE: no answer from %s:%d\n", host, PORT), 1;
  buf[n < 63 ? n : 63] = 0;
  sscanf (buf, "port %u", &port);
  printf ("NETPROBE: server said '%s' (try %d)\n", buf, i + 1);
  SocketClose (a);
  b = CreateDgramSocket (0);
  for (i = 0; i < TRIPS + 1; i++)
    {
      sprintf (buf, "trip %d", i);
      t = ticks ();
      DgramSend (b, host, (int) port, buf, (int) strlen (buf) + 1);
      if ((n = wait_for (b, buf, sizeof (buf), 200)) <= 0)
	{
	  lost++;
	  continue;
	}
      t = ticks () - t;
      if (i > 0)                /* the first opens the server's socket */
	{
	  total += t;
	  if (t > worst)
	    worst = t;
	}
    }
  printf ("NETPROBE: %d trips, %d lost, round trip %lu ms mean, %lu worst\n",
	  TRIPS, lost, total * 5 / (TRIPS - lost > 0 ? TRIPS - lost : 1),
	  worst * 5);
  SocketClose (b);
  printf ("NETPROBE: client done\n");
  return lost != 0;
}

int
main (void)
{
  char            line[64] = "", role[16] = "", host[32] = "";
  const char     *why;
  FILE           *f = fopen ("NETPROBE.CFG", "r");

  if (f != NULL)
    {
      if (fgets (line, sizeof (line), f) == NULL)
	line[0] = 0;
      fclose (f);
    }
  sscanf (line, "%15s %31s", role, host);
  STDL_Init (0);                /* supervisor mode, as the game has it */
  if ((why = NetInit ()) != NULL)
    {
      printf ("NETPROBE: %s\n", why);
      STDL_Quit ();
      return 1;
    }
  if (strcmp (role, "server") == 0)
    return server ();
  if (strcmp (role, "client") == 0 && host[0])
    return client (host);
  printf ("NETPROBE: NETPROBE.CFG says neither 'server' nor 'client A.B.C.D'\n");
  return 1;
}
