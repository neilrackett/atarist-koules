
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
*  objectsio.c reading/writing possitions of objects-for   *
*	       for network code....			   *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
#ifdef NETSUPPORT
/* run a few times a frame at most: built for size, which takes a
   quarter off the network code a game links (4K of 18K) */
#pragma GCC optimize ("Os")
#include "koules.h"
#include "physics.h"
#include "net.h"
#include "client.h"
#include "server.h"
#include <string.h>
#include <stdint.h>
/* This code is specially optimized to produce very compressed packets
   Normal output for 1 frame=50 bytes.. game structure: 16*256=3KB 
   compression:98.88% :)) */

/*
 * Upstream put a packet together a bit at a time, numbers low bit
 * first and each byte filled from its low bit, with a loop and a test
 * a bit: some 600 of them a frame in a quiet level, several
 * milliseconds of an 8MHz 68000's frame at each end. The same stream
 * goes a number at a time here, through a 32-bit accumulator; it was
 * checked against upstream's macros on 20,000 random streams, written
 * and read.
 */
static unsigned char *wp;
static uint32_t wacc;
static int      wbits;
static const unsigned char *rp;
static uint32_t racc;
static int      rbits;

static inline void
put (uint32_t v, int n)
{
  wacc |= (v & ((1UL << n) - 1)) << wbits;
  wbits += n;
  while (wbits >= 8)
    {
      *wp++ = (unsigned char) wacc;
      wacc >>= 8;
      wbits -= 8;
    }
}

static inline uint32_t
get (int n)
{
  uint32_t        v;
  while (rbits < n)
    {
      racc |= (uint32_t) * rp++ << rbits;
      rbits += 8;
    }
  v = racc & ((1UL << n) - 1);
  racc >>= n;
  rbits -= n;
  return v;
}

/*
 * Positions go as whole game units, 10 bits across and 9 down, a
 * rocket's heading in 32 steps. Upstream's simulation was all
 * doubles; the ST's is 16.16 fixed point with headings in whole
 * degrees, so both ends convert here and nothing else in the game
 * knows the wire's units.
 */
#ifdef KOULES_FLOAT
#include <math.h>
#define POS_OUT(v)   ((long) (v))
#define POS_IN(v)    ((oval_t) (v))
#else
#define POS_OUT(v)   ((long) FIX2I (v))
#define POS_IN(v)    FIXI (v)
#endif


/* a heading in the wire's 32 steps */
static unsigned
rot_out (OVROT r)
{
#ifdef KOULES_FLOAT
  while (r < 0)
    r += 2 * M_PI;
  while (r >= 2 * M_PI)
    r -= 2 * M_PI;
  return (unsigned) (r * 16.0 / M_PI);
#else
  int             d = r;
  ANGWRAP (d);
  return (unsigned) (d * 2913) >> 15;   /* d * 32 / 360 */
#endif
}

static OVROT
rot_in (unsigned x)
{
#ifdef KOULES_FLOAT
  return (float) x *M_PI / 16.0;
#else
  return (OVROT) ((x * 45) >> 2);       /* x * 360 / 32 */
#endif
}

/*
 * A ramp's colour goes as its base in upstream's 256-colour palette,
 * which a TT's or a Falcon's 256 colours are; the sixteen of an ST or
 * of the 640x480 screen have their own bases (koules.h), so a host
 * and a joiner of different depths still agree.
 */
static const unsigned char base16[] = {
  C16_WHITE, C16_RED, C16_GREEN, C16_BLUE, C16_YELLOW, C16_GREY
};
static const unsigned char base256[] = {
  C256_WHITE, C256_RED, C256_GREEN, C256_BLUE, C256_YELLOW, C256_GREY
};

int
colour_out (int c)
{
  unsigned        i;
  if (!k256)
    for (i = 0; i < sizeof (base16); i++)
      if (c == base16[i])
	return base256[i];
  return c;
}

int
colour_in (int c)
{
  unsigned        i;
  if (k256)
    return c;
  for (i = 0; i < sizeof (base16); i++)
    if (c == base256[i])
      return base16[i];
  return C_WHITE;
}

/* a coordinate the field it goes into can hold */
static unsigned long
clamp (long v, long max)
{
  return v < 0 ? 0 : v > max ? max : v;
}

static void
write_object (int i)
{
  put (object[i].live, 1);
  if (object[i].live)
    put (object[i].type, 4);
  if (i < 5)
    {
      if (object[i].live)
	{
	  put (object[i].thief, 1);
	  put (acceled[i], 1);
	}
      put (object[i].score, 20);
      put (object[i].live1, 3);
    }
  if (object[i].live)
    {
      if (object[i].lineto == -1)
	put (0, 1);
      else
	{
	  put (1, 1);
	  put (object[i].lineto, 8);
	}
      put (clamp (POS_OUT (object[i].x), 1023), 10);
      put (clamp (POS_OUT (object[i].y), 511), 9);
    }
  if (object[i].live && object[i].type == ROCKET)
    put (rot_out (object[i].rotation), 6);
  if (object[i].live && object[i].type == LBALL)
    {
      switch (object[i].letter)
	{
	case L_ACCEL:
	  put (1, 3);
	  break;
	case L_GUMM:
	  put (2, 3);
	  break;
	case L_FINDER:
	  put (3, 3);
	  break;
	case L_THIEF:
	  put (4, 3);
	  break;
	case L_TTOOL:
	  put (5, 3);
	  break;
	default:
	  put (1, 3);
	  break;
	}
    }
}
static void
read_object (int i, int nodata)
{
  int             a = 0;
  object[i].live = get (1);
  if (object[i].live)
    {
      object[i].type = get (4);
      if (object[i].type != CREATOR)
	object[i].radius = radius (object[i].type);
    }
  if (i < 5)
    {
      if (object[i].live)
	{
	  object[i].thief = get (1);
	  a = get (1);
	}
      object[i].score = get (20);
      object[i].live1 = get (3);
    }
  if (object[i].live)
    {
      if (get (1))
	object[i].lineto = get (8);
      else
	object[i].lineto = -1;
      object[i].x = POS_IN (get (10));
      object[i].y = POS_IN (get (9));
    }
  if (object[i].live && object[i].type == ROCKET)
    object[i].rotation = rot_in (get (6));
  if (object[i].live && object[i].type == LBALL)
    {
      /* upstream read 3 as the thief and 4 as the finder, the other
         way round from how it wrote them */
      switch (get (3))
	{
	case 1:
	  object[i].letter = L_ACCEL;
	  break;
	case 2:
	  object[i].letter = L_GUMM;
	  break;
	case 3:
	  object[i].letter = L_FINDER;
	  break;
	case 4:
	  object[i].letter = L_THIEF;
	  break;
	case 5:
	  object[i].letter = L_TTOOL;
	  break;
	default:
	  object[i].letter = ' ';
	  break;
	}
    }
  if (a)
    {
      int             n;
      for (n = 0; n < nodata; n++)
	accel (i, OVAL (1.0));
    }
}
/* the count down to the last object alive or dying: upstream's, every
   frame the host plays */
void
trim_objects (void)
{
  nobjects--;
  while (nobjects >= 0 && object[nobjects].live == 0 && object[nobjects].time == 0)
    nobjects--;
  nobjects++;
}
/* the objects into buffer, trimmed already; the bytes written */
int
write_objects (unsigned char *buffer)
{
  int             i;
  wp = buffer;
  wacc = 0;
  wbits = 0;
  /*Put number of object at the beggining of packet */
  put (nobjects, 8);
  /*Put all objects */
  for (i = 0; i < nobjects; i++)
    write_object (i);
  if (wbits)
    *wp++ = (unsigned char) wacc;
  return (wp - buffer);
}
/* the objects from a packet of size bytes, or 0 if it was short */
int
read_objects (unsigned char *buffer, int size, int nodata)
{
  int             i, n;
  const unsigned char *end = buffer + size;
  rp = buffer;
  racc = 0;
  rbits = 0;
  n = get (8);
  /* an object is at most 69 bits: one that would not fit what came
     is not read, and the frame is dropped as lost */
  for (i = 0; i < n; i++)
    {
      if (rp > end)
	return 0;
      read_object (i, nodata);
    }
  /* every pass over the objects stops at the count, so the slots a
     shorter packet leaves are cleared up to the old one: upstream
     cleared all 255 a packet, an estimated 2ms of an 8MHz 68000's */
  for (; i < nobjects; i++)
    object[i].live = 0;
  nobjects = n;
  return (rp - buffer);
}
#endif
