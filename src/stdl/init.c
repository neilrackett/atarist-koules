/***********************************************************
*                      K O U L E S                         *
*----------------------------------------------------------*
*  Atari ST / STDL backend                                 *
*----------------------------------------------------------*
*  stdl/init.c  start-up, shutdown and the main entry      *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/

#include <interface.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef __MINT__
#include <mint/osbind.h>
#endif

#include "../koules.h"
#include "../framebuffer.h"

#ifdef KOULES_SFP004
#include "atari_sfp004.h"
#endif

int             sprite_flags = 0;

#ifdef KOULES_CMINI
/* libcmini takes the stack's size from here; mintlib from the link's
 * --stack (Makefile.atari) */
long            _stksize = 32768;
#endif

/*
 * 256 colours and 240 rows on a TT or a Falcon (STDL's
 * stdl_responsive.h): what this build asks for, STDL_RESPONSIVE_
 * options or 0 (KOULES_RESPONSIVE; the bench build, KOULDB.TOS, takes
 * them from KOULBNCH.CFG), and whether the screen it got has the
 * colours. The rows set the playfield's height (gamedim.h).
 */
#ifndef KOULES_RESPONSIVE
#define KOULES_RESPONSIVE 0
#endif
#define KOULES_COLOUR_HEIGHT (STDL_RESPONSIVE_COLOUR | STDL_RESPONSIVE_HEIGHT)
int             kresponsive = KOULES_RESPONSIVE ? KOULES_COLOUR_HEIGHT : 0;
#ifndef KOULES_WIDE
int             k256;
#endif
#ifdef KOULES_BENCH
extern int      kb_on;
extern void     kbench_config (void);
extern void     kbench_run (void);
#endif

extern void     game (void);
extern void     setcustompalette (int, float);
extern void     starwars (void);

/* Cooperative sleep. STDL's clock is the 200Hz system timer, so the
 * resolution is 5ms; upstream only ever asks for whole frames or a
 * whole second. */
void
myusleep (unsigned long usec)
{
  STDL_Delay ((uint32_t) (usec / 1000UL));
}

void
uninitialize (void)
{
  STDL_Quit ();
}

#ifdef __MINT__
static long
freeram (void)
{
  return Malloc (-1L);
}
#else
static long
freeram (void)
{
  return 0;
}
#endif

static int
initialize (void)
{
  long            heap;
  uint32_t        vflags;
  int             vh = MAPHEIGHT + 20;

  if (STDL_Init (STDL_INIT_VIDEO | STDL_INIT_JOYSTICK) != 0)
    {
      fprintf (stderr, "STDL_Init: %s\n", STDL_GetError ());
      return -1;
    }
#ifdef NETSUPPORT
  /* keys as characters too, for typing an address (TypedKey) */
  STDL_EnableUNICODE (1);
#endif

#ifdef KOULES_SFP004
  /* The CIR at $FFFA40 is supervisor-only address space.  STDL_Init
     has just taken supervisor mode and the game keeps it until exit,
     so the dispatch can be armed for good right here. */
  sfp004_init ();
  sfp004_arm ();
  fprintf (stderr, "koules: 68882 %s\n",
	   sfp004_available ()
	   ? "found - physics sqrt on the FPU"
	   : "not found - soft float physics");
#endif

  /*
   * A second screen page is what stops the objects flickering: the
   * frame is drawn where nobody can see it and appears in one flip.
   * It costs 32KB, which a 512KB machine has not got once the
   * background surface, the sprites and the samples are in - and the
   * same Malloc(-1) probe that picks the sprite format answers this
   * one, before the mode is set rather than after.
   */
#ifdef KOULES_BENCH
  kbench_config ();
  /* each option by name: a variable would link them all, the ST's
     border code among them */
  if (kresponsive == KOULES_COLOUR_HEIGHT)
    {
      /* the game's own: 256 colours and the display's height */
      STDL_UseResponsive (KOULES_COLOUR_HEIGHT);
      vh = MAPHEIGHT_TALL + 20;
    }
  else if (kresponsive == STDL_RESPONSIVE_HEIGHT)
    {
      /* the tall screen in 16 colours, for timing a TT's present */
      STDL_UseResponsive (STDL_RESPONSIVE_HEIGHT);
      vh = MAPHEIGHT_TALL + 20;
    }
  else if (kresponsive == STDL_RESPONSIVE_COLOUR)
    STDL_UseResponsive (STDL_RESPONSIVE_COLOUR);
#elif defined(KOULES_WIDE)
  /* 640x480 in 16 colours: TT Medium, a Falcon's own; an ST has none */
  STDL_UseResponsive (STDL_RESPONSIVE_WIDE);
  vh = MAPHEIGHT_WIDE + 20;
#elif KOULES_RESPONSIVE
  /* 240 rows where the display has them, an ST's 200 where not */
  STDL_UseResponsive (KOULES_COLOUR_HEIGHT);
  vh = MAPHEIGHT_TALL + 20;
#endif
  heap = freeram ();
#ifdef KOULES_WIDE
  /* three of the display's pages, 153.6K each: a frame starts while
     the last waits for the display */
  vflags = STDL_TRIPLEBUF;
  backscreen = STDL_SetVideoMode (MAPWIDTH, vh, 4, vflags);
  if (backscreen != NULL && backscreen->w < MAPWIDTH)
    {
      fprintf (stderr, "Koules for a TT or a Falcon: no 640x480 screen "
	       "here (%s)\n", STDL_GetError ());
      return -1;
    }
#else
  vflags = (heap >= DOUBLEBUF_HEAP) ? STDL_DOUBLEBUF : 0;
  /* 8 bits: 256 colours where the model gives them, 16 on an ST */
  backscreen = STDL_SetVideoMode (MAPWIDTH, vh, 8, vflags);
#endif
  if (backscreen == NULL)
    {
      fprintf (stderr, "SetVideoMode: %s\n", STDL_GetError ());
      return -1;
    }
#ifndef KOULES_WIDE
  k256 = backscreen->format->BitsPerPixel == 8;
#endif
  /* the playfield is the rows given, less the status bar: 180 on an
     ST, 220 where a TT or a Falcon gave 240 */
  kmapheight_set (backscreen->h - 20);
  rocketcolor[0] = C_YELLOW;
  rocketcolor[1] = C_BLUE;
  rocketcolor[2] = C_RED;
  rocketcolor[3] = C_GREEN;
  rocketcolor[4] = C_GREY;
  fprintf (stderr, "koules: %d colours, %d rows\n", k256 ? 256 : 16,
	   backscreen->h);
  fprintf (stderr, "koules: heap %ld bytes, %s\n", heap,
	   (backscreen->flags & STDL_TRIPLEBUF) ? "triple buffered"
	   : (backscreen->flags & STDL_DOUBLEBUF)
	   ? "double buffered" : "single buffered (low memory)");
  SetScreen (backscreen);

  background = STDL_CreateSurface (MAPWIDTH, MAPHEIGHT + 20);
  if (background == NULL)
    {
      fprintf (stderr, "background: %s\n", STDL_GetError ());
      return -1;
    }
  starbackground = NULL;

  /* The stick drives player one and the menus; upstream's keyboard
   * code then needs no joystick branch at all. */
  STDL_JoystickKeyMapping (STDLK_UP, STDLK_DOWN, STDLK_LEFT, STDLK_RIGHT,
			   STDLK_RETURN);
  STDL_JoystickKeyEmulation (1);
  return 0;
}

#ifdef NETSUPPORT
/*
 * The playfield h rows high, or the screen's own for 0: a network
 * game is played on the host's field, which may be shorter than this
 * screen's (an ST's under a TT's or a Falcon's), never taller.
 */
void
kfield_set (int h)
{
  const int       own = backscreen->h - 20;

  if (h <= 0 || h > own)
    h = own;
  if (h == MAPHEIGHT)
    return;
  kmapheight_set (h);
  drawbackground ();
  SetScreen (backscreen);
  ClearScreen ();
}
#endif

int
main (int argc, char *argv[])
{
  uint32_t        t0, t1;
  long            free0;

  (void) argc;
  (void) argv;                  /* GEMDOS hands the desktop no argv */

  nrockets = 1;
  drawpointer = 0;

  srand (time (NULL));

  if (initialize () != 0)
    return 1;

  free0 = freeram ();
#ifdef KOULES_NOPRESHIFT
  sprite_flags = 0;
#else
  sprite_flags = (free0 >= PRESHIFT_HEAP) ? STDL_PRESHIFT : 0;
#endif
  fprintf (stderr, "koules: free %ld bytes, sprites %s\n", free0,
	   sprite_flags ? "pre-shifted" : "plain (low memory)");
  t0 = STDL_GetTicks ();

  setcustompalette (0, 1);
  create_bitmap ();
  drawbackground ();

  t1 = STDL_GetTicks ();
  fprintf (stderr, "koules: assets built in %lu ms, free %ld bytes\n",
	   (unsigned long) (t1 - t0), freeram ());

#ifdef SOUND
  /* After the sprites, deliberately: they have first claim on the
     heap, and whatever is left decides whether the samples fit or
     the YM has to stand in for them. */
  t0 = STDL_GetTicks ();
  init_sound ();
  t1 = STDL_GetTicks ();
  fprintf (stderr, "koules: sound ready in %lu ms\n",
	   (unsigned long) (t1 - t0));
  sound = sndinit;
#ifdef KOULES_SOUNDTEST
  {
    extern void     sound_selftest (void);
    sound_selftest ();
    uninitialize ();
    return 0;
  }
#endif
#endif

#ifdef KOULES_BENCH
  if (kb_on)
    {
      kbench_run ();
      uninitialize ();
      return 0;
    }
#endif
  gamemode = MENU;
#ifdef KOULES_STARTLEVEL
  /* diagnostic builds only: jump straight to a busy level so the
     frame cost of a full playfield can be measured */
  maxlevel = lastlevel = KOULES_STARTLEVEL - 1;
#endif

  keys[0][0] = STDLK_UP;
  keys[0][1] = STDLK_DOWN;
  keys[0][2] = STDLK_LEFT;
  keys[0][3] = STDLK_RIGHT;

  keys[1][0] = STDLK_w;
  keys[1][1] = STDLK_s;
  keys[1][2] = STDLK_a;
  keys[1][3] = STDLK_d;

  keys[2][0] = STDLK_i;
  keys[2][1] = STDLK_k;
  keys[2][2] = STDLK_j;
  keys[2][3] = STDLK_l;

  keys[3][0] = STDLK_KP8;
  keys[3][1] = STDLK_KP5;
  keys[3][2] = STDLK_KP4;
  keys[3][3] = STDLK_KP6;

  keys[4][0] = STDLK_t;
  keys[4][1] = STDLK_g;
  keys[4][2] = STDLK_f;
  keys[4][3] = STDLK_h;

  starwars ();
  game ();

  uninitialize ();
  return 0;
}
