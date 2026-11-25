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
*  menu.c                                                  *
*   GUI menuing system					   *
***********************************************************/
/* Changes for joystick "accelerate by deflection"         *
 *  (c) 1997 by Ludvik Tesar (Ludv\'{\i}k Tesa\v{r})       *
 ************************LT*********************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/

#include "koules.h"
#ifdef NETSUPPORT
#include "net.h"
#include "client.h"
#include "server.h"
#endif
#ifdef JOYSTICK
#include <sys/ioctl.h>
#endif
typedef struct
  {
    char           *text;
    void            (*func) ();
  }
Menu;

typedef struct
  {
    int             x, y, *number, max, min;
    int             line;
    void            (*func) ();
  }
Numbers;

/*
 * The menu is an overlay that only changes when the player changes
 * it, so the ST build repaints it on demand rather than every frame
 * (measured: 420 glyphs a frame is 207ms on an 8MHz 68000, which is
 * five frames a second before anything else happens).  Everything
 * that alters what draw_menu() would put on screen sets this.
 *
 * The selection frame is *not* one of those things: it slides every
 * frame and is drawn separately by draw_selector(), over the top of
 * the painted menu.  Marking the menu changed for it would repaint
 * the lot five times per keypress, which is what the port used to do
 * and what "flickers as the cursor moves" was.
 */
int             menuchanged = 1;

int             ssound = 1;
static Numbers  minim[2], maxim[2];
static int      nmenu;
static int      nnumbers;
static Menu     menu[20];
static int      selected = 0;
/*
 * The four edges of the selection frame, in 16.16 fixed point.
 * Upstream carries them as floats and slides them a fifth of the way
 * per frame for MENUTIME frames; this is per-frame work and soft
 * float costs hundreds of cycles an operation on a 68000, so it
 * follows the rest of the port into fixed point.  t* is where the
 * slide ends, and the last step is assigned rather than accumulated:
 * a sum of five truncated increments lands a pixel short about as
 * often as not, and one pixel puts the frame through the bottom row
 * of the glyphs it is supposed to enclose.
 */
static oval_t   mx1, my1, mx1p, my1p;
static oval_t   mx2, my2, mx2p, my2p;
static int      tx1, ty1, tx2, ty2;
static int      mtime;
static char     playertext[] = " 1  PLAYER";
static char     leveltext[] = "LEVEL  000 ";
static char     urltext[] = "neilrackett.com";
/* a long menu (the main one has nine items with network play) starts
   a little lower, clear of the PRESS P line */
#define YPOSITION(i) (MAPHEIGHT/2+20-5*nmenu+10*i+(nmenu>8?5:0))
#define XPOSITION(i) (MAPWIDTH/2-4*strlen(menu[i].text))
#define XPOSITION1(i) (MAPWIDTH/2+4*strlen(menu[i].text))
static int      player, keynum, lastplayer;
#ifdef JOYSTICK
static int      joystick, joypos;
static struct JS_DATA_TYPE js_data;
#endif

static void     main_menu ();
static void     change_menu ();
#ifdef NETSUPPORT
static void     net_menu ();
static void     net_host ();
static void     net_join ();
static void     join_ready ();
static int      joinready;
#endif
#ifdef JOYSTICK
static void
calibrate_init ()
{
  int             status;
  long            tmpl;

  if (joystickdevice[joystick]<0)
    {
      printf("Joystick %c not found during initialization.", joystick+'A');
      joystickplayer[joystick] = -2;
      gamemode = MENU;
      change_menu ();
      return;
    }	
	
  status = ioctl (joystickdevice[joystick], JS_GET_TIMELIMIT, &tmpl);
  if (status == -1)
    {
      perror ("Joystick");
      joystickplayer[joystick] = -2;
      gamemode = MENU;
      change_menu ();
      return;
    }	

  tmpl = 10; /* 10miliseconds */
  status = ioctl (joystickdevice[joystick], JS_SET_TIMELIMIT, &tmpl);
  if (status == -1)
    {
      perror ("Joystick");
      joystickplayer[joystick] = -2;
      gamemode = MENU;
      change_menu ();
      return;
    }
}
#endif


static void
player_change ()
{
  player = (selected - 2) / 2;
  lastplayer = (selected - 2) / 2;
#ifdef MOUSE
  if (player == mouseplayer)
    return;
#endif
#ifdef JOYSTICK
  if (player == joystickplayer[0])
    {
      joystick = 0;
      joypos = 0;
      gamemode = JOY;
      calibrate_init ();
      return;
    }
  if (player == joystickplayer[1])
    {
      joystick = 1;
      joypos = 0;
      gamemode = JOY;
      calibrate_init ();
      return;
    }
#endif
  keynum = 0;
  gamemode = KEYS;
}


static void
control_change ()
{
  int             player;
  player = (selected - 1) / 2;
#ifdef NETSUPPORT
  if (client && !control[player])
    return;
#endif
#ifdef MOUSE
   if(mouseplayer<0) mouseplayer=-1;
   if(mouseplayer>=nrockets) mouseplayer=-1;
#endif
#ifdef JOYSTICK
   if(joystickplayer[0]<0) joystickplayer[0]=-1;
   if(joystickplayer[0]>=nrockets) joystickplayer[0]=-1;
   if(joystickplayer[1]<0) joystickplayer[1]=-1;
   if(joystickplayer[1]>=nrockets) joystickplayer[1]=-1;
#ifdef NETSUPPORT
  if(client && !control[joystickplayer[0]]) joystickplayer[0]=-1;
  if(client && !control[joystickplayer[1]]) joystickplayer[1]=-1;
  if (client && !control[player])
    return;
#endif
#endif
#ifdef MOUSE
#ifdef NETSUPPORT
  if(client && !control[mouseplayer]) mouseplayer=-1;
#endif
#endif

   if (rotation[player]==1)
      {
         rotation[player] = 0;
#ifdef MOUSE
	 if (mouseplayer == -1 && !nomouse) mouseplayer = player;
#ifdef JOYSTICK
         else goto maybejoystick; 
	   /* mouse couldn't be chosen, but let's offer joystick if available*/
#endif
      }
   else if (player == mouseplayer)
      {
         mouseplayer = -1;
#endif
#ifdef JOYSTICK
#ifdef MOUSE
maybejoystick:;
#endif
         if((joystickplayer[0] == -1)&&(joystickdevice[0]>=0))
            {
               joystickplayer[0]=player;
	       joystickmul[0]=JOYMUL1;
	    }
         else if((joystickplayer[1] == -1)&&(joystickdevice[1]>=0))
            {
   	       joystickplayer[1]=player;
	       joystickmul[1]=JOYMUL1;
	    }
      }
   else if(player==joystickplayer[0])
      {
         if(joystickmul[0]==JOYMUL1)joystickmul[0]=JOYMUL2;
	 else
	    {
	       joystickplayer[0]=-1;
	       if((joystickplayer[1] == -1)&&(joystickdevice[1]>=0))
	          {
		     joystickplayer[1]=player;
                     joystickmul[1]=JOYMUL1;
	          }
	    }
      }
   else if(player==joystickplayer[1])
      {
	 if(joystickmul[1]==JOYMUL1)joystickmul[1]=JOYMUL2;
	 else joystickplayer[1]=-1;
#endif
      }
   else if (rotation[player]==0)
      {
         rotation[player] = 1;
      }
   change_menu ();
}

void
start ()
{
  int             i;
#ifdef JOYSTICK
  if (joystickplayer[0] >= 0 && !calibrated[0])
    {
      joystick = 0;
      joypos = 0;
      gamemode = JOY;
      calibrate_init ();
      return;
    }
  if (joystickplayer[1] >= 1 && !calibrated[1])
    {
      joystick = 1;
      joypos = 0;
      gamemode = JOY;
      calibrate_init ();
      return;
    }
#endif
  for (i = 0; i < nrockets; i++)
    {
      object[i].score = 0;
#ifdef JOYSTICK
      if(joystickplayer[0]==i)
	  {
	     object[i].joymulx = joystickmul[0]/center[0][0];
	     object[i].joymuly = joystickmul[0]/center[0][1];
	     object[i].joythresh = joystickthresh[0];
	  }
      else if(joystickplayer[1]==i)
	  {
	     object[i].joymulx = joystickmul[1]/center[1][0];
	     object[i].joymuly = joystickmul[1]/center[1][1];
	     object[i].joythresh = joystickthresh[1];
	  }
#endif
    }
  sound = ssound;
  gamemode = GAME;
  gameplan_init ();
  init_objects ();
}


static void
playerchange ()
{
/*  nrockets++;
   if (nrockets > 5)
   nrockets = 1; */
  if (playertext[1] != nrockets + '0')
    menuchanged = 1;
  playertext[1] = nrockets + '0';
}
static void
levelchange ()
{
  char            old[sizeof (leveltext)];
  strcpy (old, leveltext);
  sprintf (leveltext, "LEVEL  %03i ", lastlevel + 1);
  if (strcmp (old, leveltext))
    menuchanged = 1;
}


static void
quit ()
{
#ifdef NETSUPPORT
  if (client)
    {
      join_close ("The player left");
      return;
    }
  if (server)
    {
      host_close ("The host ended the game");
      return;
    }
#endif
  uninitialize ();
  exit (0);
}

static void
fit_selector ()
{
  mtime = MENUTIME;
  tx1 = XPOSITION (selected) - 2;
  tx2 = XPOSITION1 (selected) + 1;
  ty1 = YPOSITION (selected) - 2;
  ty2 = YPOSITION (selected) + 8 + 0;
  mx1p = (FIXI (tx1) - mx1) / mtime;
  mx2p = (FIXI (tx2) - mx2) / mtime;
  my1p = (FIXI (ty1) - my1) / mtime;
  my2p = (FIXI (ty2) - my2) / mtime;
}

static void
to_main_menu ()
{
  save_rc ();
  main_menu ();
}
static void
change_menu ()
{
  static char     s[2][5][40], *s1;
  int             i;
  menuchanged = 1;              /* the item list is being rebuilt */
#ifdef NETSUPPORT
  if (client)
    {
      menu[0].text = joinready ? "WAITING FOR THE HOST" : "READY";
      menu[0].func = join_ready;
    }
  else
#endif
    {
      menu[0].text = "BACK TO MAIN MENU";
      menu[0].func = to_main_menu;
    }
  nnumbers = 0;
  for (i = 0; i < nrockets; i++)
    {
#ifdef NETSUPPORT
      if (control[i] == 0 && client)
	s1 = "REMOTE";
      else
#endif
#ifdef MOUSE
      if (i == mouseplayer)
	s1 = "MOUSE";
      else
#endif
#ifdef JOYSTICK
      if (i == joystickplayer[0])
	 {
	    if(joystickmul[0]==JOYMUL1)s1 = "JOYSTICK A button";
	    else s1 = "JOYSTICK A deflection";
	 }
      else if (i == joystickplayer[1])
	 {
	    if(joystickmul[1]==JOYMUL1)s1 = "JOYSTICK B button";
	    else s1 = "JOYSTICK B deflection";
	 }
      else
#endif
      if (rotation[i])
	s1 = "ROTATION KEYBOARD";
      else
	s1 = "KEYBOARD";
      sprintf (s[0][i], "PLAYER %i:%s", i + 1, s1);
#ifdef NETSUPPORT
      if (control[i] == 0 && client)
	sprintf (s[1][i], " ");
      else
#endif
#ifdef JOYSTICK
      if (i == joystickplayer[0])
	sprintf (s[1][i], "CALIBRATE");
      else if (i == joystickplayer[1])
	sprintf (s[1][i], "CALIBRATE");
      else
#endif
#ifdef MOUSE
      if (i == mouseplayer)
	sprintf (s[1][i], " ");
      else
#endif
	sprintf (s[1][i], "CHANGE KEYS");
      menu[i * 2 + 1].text = s[0][i];
      menu[i * 2 + 2].text = s[1][i];
      menu[i * 2 + 1].func = control_change;
      menu[i * 2 + 2].func = player_change;
    }
  nmenu = nrockets * 2 + 1;
  if (selected >= nmenu)
    selected = 0;
  fit_selector ();
}
static void
deathmatch ()
{
  gameplan = DEATHMATCH;
  main_menu ();
}

static void
cooperative ()
{
  gameplan = COOPERATIVE;
  main_menu ();
}

static void
setsound ()
{
#ifdef SOUND
  if (sndinit)
    ssound = !ssound;
#endif
  main_menu ();
}

static void
veryhard ()
{
  difficulty = 0;
  main_menu ();
}

static void
hard ()
{
  difficulty = 1;
  main_menu ();
}

static void
medium ()
{
  difficulty = 2;
  main_menu ();
}

static void
easy ()
{
  difficulty = 3;
  main_menu ();
}

static void
veryeasy ()
{
  difficulty = 4;
  main_menu ();
}




static void
change_mode ()
{
  menuchanged = 1;
  nnumbers = 0;
  menu[0].text = "DEATH MATCH(DOOM)";
  menu[0].func = deathmatch;
  menu[1].text = "COOPERATIVE";
  menu[1].func = cooperative;
  nmenu = 2;
  selected = 1;
  fit_selector ();
}

static void
change_obtiznost ()
{
  menuchanged = 1;
  menu[0].text = "NIGHTMARE";
  menu[0].func = veryhard;
  menu[1].text = "HARD";
  menu[1].func = hard;
  menu[2].text = "MEDIUM";
  menu[2].func = medium;
  menu[3].text = "EASY";
  menu[3].func = easy;
  menu[4].text = "VERY EASY";
  menu[4].func = veryeasy;
  nnumbers = 0;
  nmenu = 5;
  selected = 2;
  fit_selector ();
}

static void
nmain_menu ()
{
  menuchanged = 1;
  nnumbers = 2;
  nmenu = 8;
  menu[0].text = "START GAME";
  menu[0].func = start;
  menu[1].text = playertext;
  menu[1].func = playerchange;
  minim[0].x = XPOSITION (1);
  minim[0].y = YPOSITION (1);
  minim[0].line = 1;
  minim[0].number = &nrockets;
  minim[0].max = 5;
  minim[0].min = 1;
  minim[0].func = playerchange;
  maxim[0].x = XPOSITION (1) + 8 * 2;
  maxim[0].y = YPOSITION (1);
  maxim[0].line = 1;
  maxim[0].number = &nrockets;
  maxim[0].max = 5;
  maxim[0].min = 1;
  maxim[0].func = playerchange;
  playerchange ();
  levelchange ();
  menu[2].text = leveltext;
  menu[2].func = playerchange;
  minim[1].x = XPOSITION (2) + 7 * 7;
  minim[1].y = YPOSITION (2);
  minim[1].line = 2;
  minim[1].number = &lastlevel;
  minim[1].max = maxlevel;
  minim[1].min = 0;
  minim[1].func = levelchange;
  maxim[1].x = XPOSITION (2) + 11 * 7;
  maxim[1].y = YPOSITION (2);
  maxim[1].line = 2;
  maxim[1].number = &lastlevel;
  maxim[1].max = maxlevel;
  maxim[1].min = 0;
  maxim[1].func = levelchange;
  nnumbers = 2;
  menu[3].text = "CONTROL";
  menu[3].func = change_menu;
  menu[4].text = "GAME MODE";
  menu[4].func = change_mode;
  menu[5].text = "DIFFICULTY";
  menu[5].func = change_obtiznost;
#ifdef SOUND
  menu[6].text = ssound ? "SOUND ON" : (sndinit ? "SOUND OFF" : "SOUND OFF-NOT INITIALIZED");
#else
  menu[6].text = "SOUND OFF(NOT AVAIABLE)";
#endif
  menu[6].func = setsound;
#ifdef NETSUPPORT
  menu[7].text = "NETWORK GAME";
  menu[7].func = net_menu;
  menu[8].text = "QUIT";
  menu[8].func = quit;
  nmenu = 9;
#else
  menu[7].text = "QUIT";
  menu[7].func = quit;
#endif
  selected = 0;
  fit_selector ();
}

/***************************************************************************/
#ifdef NETSUPPORT
/*
 * Network play. The NETWORK GAME menu hosts a game or joins one at an
 * address typed while its JOIN line is selected (no names: STinG's
 * resolver would hold the machine while it asked). Hosting keeps the
 * players set in the main menu as this machine's and opens a lobby
 * that lists everyone who joins; joining registers this machine's,
 * which then set up their controls and say READY while the host
 * decides when to start. Either end leaving brings it back here, with
 * why on the last line.
 */
static char     joinline[32];
static char     netmessage[48];
static int      netmenu;	/* which of the menus below is up */
#define NETMENU 1
#define LOBBY 2
#define JOINING 3
static int      lobbyseen;
static int      netrockets, netlevel, netplan;	/* the menu's, kept */
static char     lobbytext[MAXROCKETS + 1][40];
static void     lobby (void);
static void     host_go ();
#ifdef KOULES_NETTEST
static const char *
netaddr_of (void)
{
  extern char     netaddr[16];
  return netaddr;
}
#endif

static void
nothing ()
{
}

/* the menu after a network game, or the host's first */
static void
net_menu ()
{
  extern char     netaddr[16];
  menuchanged = 1;
  netmenu = NETMENU;
  nnumbers = 0;
  menu[0].text = "HOST A GAME";
  menu[0].func = net_host;
  sprintf (joinline, "JOIN %s", netaddr[0] ? netaddr : "(TYPE AN ADDRESS)");
  menu[1].text = joinline;
  menu[1].func = net_join;
  menu[2].text = "BACK TO MAIN MENU";
  menu[2].func = to_main_menu;
  menu[3].text = netmessage;
  menu[3].func = nothing;
  nmenu = netmessage[0] ? 4 : 3;
  ClearTyped ();
  selected = 0;
  fit_selector ();
}

/* the message a menu line can show: upper case, as the menus are */
static void
say (const char *why)
{
  int             i;
  for (i = 0; why[i] && i < (int) sizeof (netmessage) - 1; i++)
    netmessage[i] = why[i] >= 'a' && why[i] <= 'z' ? why[i] - 32 : why[i];
  netmessage[i] = 0;
}

/* the screen while something blocks: one line in the middle */
static void
net_wait (char *what)
{
  SetScreen (backscreen);
  ClearScreen ();
  DrawWhiteMaskedText (MAPWIDTH / 2 - 4 * (int) strlen (what),
		       MAPHEIGHT / 2 - 4, what);
  CopyToScreen (backscreen);
  tbreak = 1;
}

static void
net_host ()
{
  const char     *why;
  netrockets = nrockets, netlevel = lastlevel, netplan = gameplan;
  if ((why = host_open ()) != NULL)
    {
      say (why);
      net_menu ();
      return;
    }
  netmessage[0] = 0;
  lobby ();
}

static void
net_join ()
{
  extern char     netaddr[16];
  static char     line[40];
  const char     *why;
  if (!netaddr[0])
    return;
  netrockets = nrockets, netlevel = lastlevel, netplan = gameplan;
  save_rc ();			/* keeps the address */
  strcpy (servername, netaddr);
  sprintf (line, "JOINING %s - ESC GIVES UP", netaddr);
  net_wait (line);
  why = join_open ();
  if (why != NULL)
    {
      say (why);
      net_menu ();
      return;
    }
  netmessage[0] = 0;
  joinready = 0;
  menuchanged = 1;
  netmenu = JOINING;
  nnumbers = 0;
  sprintf (line, "JOINED %s", netaddr);
  menu[0].text = line;
  menu[0].func = nothing;
  menu[1].text = "LEAVE";
  menu[1].func = quit;
  nmenu = 2;
  selected = 0;
  fit_selector ();
}

/* the joiner's READY: upstream's START GAME */
static void
join_ready ()
{
  if (joinready)
    return;
  joinready = 1;
  start_game ();
  change_menu ();
}

/* the host's START GAME: everyone who has joined, into the first level */
static void
host_go ()
{
  netmenu = 0;
  host_start ();
  start ();
}

static void
lobby (void)
{
  int             i;
  menuchanged = 1;
  netmenu = LOBBY;
  lobbyseen = host_lobby;
  nnumbers = 0;
  menu[0].text = "START GAME";
  menu[0].func = host_go;
  sprintf (lobbytext[MAXROCKETS], "HOSTING ON %s",
	   host_address != NULL ? host_address : "THIS MACHINE");
  menu[1].text = lobbytext[MAXROCKETS];
  menu[1].func = nothing;
  for (i = 0; i < nrockets; i++)
    {
      const char     *who = host_player (i);
      sprintf (lobbytext[i], "PLAYER %i: %s", i + 1, who != NULL ? who : "HERE");
      menu[2 + i].text = lobbytext[i];
      menu[2 + i].func = nothing;
    }
  menu[2 + i].text = "END NETWORK GAME";
  menu[2 + i].func = quit;
  nmenu = 3 + i;
  if (selected >= nmenu)
    selected = 0;
  fit_selector ();
}

/*
 * A joiner's players are whichever rockets the host gives them, the
 * second and on when the host plays one: its first takes this
 * machine's first keys (the arrows, and the stick's), and so on, for
 * as long as the game lasts (the keys are not saved meanwhile).
 */
static int      ownkeys[5][4], ownrotation[MAXROCKETS], keystaken;
void
net_takekeys (void)
{
  int             i, n = 0;
  if (!keystaken)
    {
      memcpy (ownkeys, keys, sizeof (keys));
      memcpy (ownrotation, rotation, sizeof (rotation));
      keystaken = 1;
    }
  for (i = 0; i < MAXROCKETS; i++)
    if (control[i])
      {
	memcpy (keys[i], ownkeys[n], sizeof (keys[i]));
	rotation[i] = ownrotation[n];
	n++;
      }
}

/* the joiner's count of players, from the host */
void
setnplayers (int n)
{
  nrockets = n;
}
void
cmenu2 (unsigned char *message, int size)
{
  netmenu = 0;
  change_menu ();
  gamemode = MENU;
}
/* the host's lists changed: the menu showing them again */
void
net_menu_refresh (void)
{
  if (client && gamemode == MENU && netmenu == 0)
    change_menu ();
}
/* a network game is over, for why: this machine's own game back, and
   the network menu */
void
net_ended (const char *why)
{
  extern void     kfield_set (int h);
  if (keystaken)
    {
      memcpy (keys, ownkeys, sizeof (keys));
      memcpy (rotation, ownrotation, sizeof (rotation));
      keystaken = 0;
    }
  nrockets = netrockets;
  lastlevel = netlevel;
  gameplan = netplan;
  kfield_set (0);
  clearpoints ();
  say (why);
  gamemode = MENU;
  tbreak = 1;
  net_menu ();
}

#ifdef KOULES_NETTEST
/*
 * The two-machine test (tests/net/README.md) drives the menus from
 * KOULNET.CFG rather than from keys, which an emulator under load
 * drops or doubles: "host N" hosts and starts once N players have
 * said READY, "join" joins the address in KOULES.LEV and says READY.
 */
static void
net_test (void)
{
  static int      role = -1, want, tries;
  if (role < 0)
    {
      FILE           *f = fopen ("KOULNET.CFG", "r");
      char            w[8] = "";
      role = 0;
      if (f != NULL)
	{
	  if (fscanf (f, "%7s %d", w, &want) < 1)
	    w[0] = 0;
	  fclose (f);
	}
      role = !strcmp (w, "host") ? 1 : !strcmp (w, "join") ? 2 : 0;
    }
  if (role == 1 && !server && tries++ == 0)
    net_host ();
  else if (role == 1 && netmenu == LOBBY)
    {
      int             i, ready = 0;
      for (i = 0; i < nrockets; i++)
	if (host_player (i) != NULL && strstr (host_player (i), "READY"))
	  ready++;
      if (ready >= want)
	{
	  fprintf (stderr, "koulnet: starting with %d\n", ready);
	  host_go ();
	}
    }
  else if (role == 2 && !client && tries < 5 && netmenu != JOINING)
    {
      tries++;
      net_join ();
      fprintf (stderr, "koulnet: join %s: %s\n", netaddr_of (),
	       client ? "joined" : netmessage);
    }
  else if (role == 2 && client && netmenu == 0 && !joinready
	   && gamemode == MENU)
    {
      fprintf (stderr, "koulnet: ready\n");
      join_ready ();
    }
}
#endif

/* typing the address while the JOIN line is selected */
static void
net_typing (void)
{
  extern char     netaddr[16];
  int             k, n = (int) strlen (netaddr);
  while ((k = TypedKey ()) != 0)
    {
      char            c = 0;
      if (k >= STDLK_0 && k <= STDLK_9)
	c = '0' + (k - STDLK_0);
      else if (k >= STDLK_KP0 && k <= STDLK_KP9)
	c = '0' + (k - STDLK_KP0);
      else if (k == STDLK_PERIOD || k == STDLK_KP_PERIOD)
	c = '.';
      if (c && n < 15)
	netaddr[n++] = c, netaddr[n] = 0;
      else if ((k == STDLK_BACKSPACE || k == STDLK_DELETE) && n)
	netaddr[--n] = 0;
      else
	continue;
      sprintf (joinline, "JOIN %s", netaddr[0] ? netaddr : "(TYPE AN ADDRESS)");
      menuchanged = 1;
      fit_selector ();
    }
}
#endif
/***************************************************************************/

static void
main_menu ()
{
#ifdef NETSUPPORT
  netmenu = 0;
#endif
  nmain_menu ();
}



void
init_menu ()
{
  /* the frame zooms in from the whole map on the first menu.
     Upstream assigns my2 twice and never sets my1, so the box grew
     out of the top border rather than the inset it was meant to. */
  mx1 = FIXI (10);
  mx2 = FIXI (MAPWIDTH - 10);
  my1 = FIXI (10);
  my2 = FIXI (MAPHEIGHT - 10);
  ssound = sound;
  playertext[1] = nrockets + '0';
  main_menu ();
}

/*
 * The selection frame, drawn on the screen over the painted menu.
 * DrawSelector() erases the last one from the menu underneath, so
 * moving it is eight short spans and four strip blits rather than a
 * repaint - and a frame that has not moved costs nothing at all.
 */
void
draw_selector (void)
{
  DrawSelector (FIX2I (mx1), FIX2I (my1), FIX2I (mx2), FIX2I (my2),
		ball (2), ball (20));
}

void
draw_menu (CONST int draw)
{
  int             i;
  sound = 0;
  if (draw)
    {
      levelchange ();
      DrawBlackMaskedText (MAPWIDTH / 2 - 8 * 4 + 1, 1, "THE GAME");
      DrawBlackMaskedText (MAPWIDTH / 2 - 10 * 4 + 1, 11, "K O U L E S");
      DrawBlackMaskedText (MAPWIDTH / 2 - 2 * 4 + 1, 21, "BY");
      DrawBlackMaskedText (MAPWIDTH / 2 - 8 * 4 + 1, 31, "JAHUSOFT");
      DrawBlackMaskedText (MAPWIDTH / 2 - 30 * 4 + 1, 56, "PRESS P FOR PAUSE / H FOR HELP");
#ifdef __OS2__
      DrawBlackMaskedText (MAPWIDTH / 2 - 28 * 4, 41, "OS/2 Warp VERSION BY T.A.K.K");
#endif
#ifdef SDLSUPPORT
      DrawBlackMaskedText (MAPWIDTH / 2 - 20 * 4, 41, "SDL Version by Lubko");
#endif
      DrawWhiteMaskedText (MAPWIDTH / 2 - 8 * 4, 0, "THE GAME");
      DrawWhiteMaskedText (MAPWIDTH / 2 - 10 * 4, 10, "K O U L E S");
      DrawWhiteMaskedText (MAPWIDTH / 2 - 2 * 4, 20, "BY");
      DrawWhiteMaskedText (MAPWIDTH / 2 - 8 * 4, 30, "JAHUSOFT");
      DrawWhiteMaskedText (MAPWIDTH / 2 - 30 * 4, 55, "PRESS P FOR PAUSE / H FOR HELP");
#ifdef __OS2__
      DrawWhiteMaskedText (MAPWIDTH / 2 - 28 * 4, 40, "OS/2 Warp VERSION BY T.A.K.K");
#endif
#ifdef SDLSUPPORT
      DrawWhiteMaskedText (MAPWIDTH / 2 - 20 * 4, 40, "SDL Version by Lubko");
#endif
      for (i = 0; i < nnumbers; i++)
	{
	  Line (minim[i].x, minim[i].y + 3, minim[i].x + 6, minim[i].y + 3, ball (2));
	  Line (minim[i].x + 3, minim[i].y + 0, minim[i].x, minim[i].y + 3, ball (2));
	  Line (minim[i].x + 4, minim[i].y + 0, minim[i].x + 1, minim[i].y + 3, ball (2));
	  Line (minim[i].x + 3, minim[i].y + 6, minim[i].x, minim[i].y + 3, ball (2));
	  Line (minim[i].x + 4, minim[i].y + 6, minim[i].x + 1, minim[i].y + 3, ball (2));
	  Line (maxim[i].x + 2, maxim[i].y + 3, maxim[i].x + 8, maxim[i].y + 3, ball (2));
	  Line (maxim[i].x + 5, maxim[i].y + 0, maxim[i].x + 8, maxim[i].y + 3, ball (2));
	  Line (maxim[i].x + 4, maxim[i].y + 0, maxim[i].x + 7, maxim[i].y + 3, ball (2));
	  Line (maxim[i].x + 5, maxim[i].y + 6, maxim[i].x + 8, maxim[i].y + 3, ball (2));
	  Line (maxim[i].x + 4, maxim[i].y + 6, maxim[i].x + 7, maxim[i].y + 3, ball (2));
	}
      for (i = 0; i < nmenu; i++)
	{
	  DrawBlackMaskedText ((int) XPOSITION (i) + 1, (int) YPOSITION (i) + 1, menu[i].text);
	  DrawWhiteMaskedText ((int) XPOSITION (i), (int) YPOSITION (i), menu[i].text);
	}
      /*
       * Where the ST port came from, on the front page only - the
       * sub-menus rebuild menu[] and are identified by having no
       * number spinners, the same test menu_keys() uses for "this is
       * the top level".  Part of the painted image, not drawn per
       * frame: this is the overlay whose cost the cache exists to
       * avoid.
       */
      if (nnumbers == 2)
	{
	  /* midway between the last item and the status bar.  YPOSITION
	     does not parenthesise its argument, so the index has to be
	     a variable rather than nmenu-1 */
	  int             last = nmenu - 1;
	  int             y = YPOSITION (last) + 20;
	  if (y > MAPHEIGHT - 12)
	    y = MAPHEIGHT - 12;
	  DrawColorText (MAPWIDTH / 2 - 4 * (int) strlen (urltext), y,
			 urltext, ball (2));
	}
    }
  if (mtime)
    {
      if (--mtime)
	{
	  my1 += my1p;
	  mx1 += mx1p;
	  my2 += my2p;
	  mx2 += mx2p;
	}
      else
	{
	  /* land on the item, not near it */
	  mx1 = FIXI (tx1);
	  my1 = FIXI (ty1);
	  mx2 = FIXI (tx2);
	  my2 = FIXI (ty2);
	}
    }
}
static int      inctime, changed, waittime;
static void
increase (int i)
{
  changed = 1;
  if (waittime)
    {
      waittime--;
      return;
    }
  waittime = inctime;
  if (inctime > 1)
    inctime--;
  else
    (*maxim[i].number) += 2;
  (*maxim[i].number)++;
  if (*maxim[i].number > maxim[i].max)
    *maxim[i].number = maxim[i].max;
#ifdef SOUND
  if (ssound && inctime != 1)
    play_sound (S_CREATOR2);
#endif
  maxim[i].func ();
  save_rc ();
}
static void
decrease (int i)
{
  changed = 1;
  if (waittime)
    {
      waittime--;
      return;
    }
  waittime = inctime;
  if (inctime > 1)
    inctime--;
  else
    (*maxim[i].number) -= 2;
  (*minim[i].number)--;
  if (*minim[i].number < minim[i].min)
    *minim[i].number = minim[i].min;
#ifdef SOUND
  if (ssound && inctime != 1)
    play_sound (S_CREATOR2);
#endif
  minim[i].func ();
  save_rc ();
}

void
menu_keys ()
{
  static int      enter;
  int             ent = 0;
  static int	  esc;
#ifdef MOUSE
  static int      button;
  int             but = 0;
#endif
  if (nnumbers == 2 && maxim[1].max != maxlevel)
    main_menu ();
#ifdef NETSUPPORT
#ifdef KOULES_NETTEST
  net_test ();
#endif
  if (netmenu == LOBBY && lobbyseen != host_lobby)
    lobby ();
  if (netmenu == NETMENU && selected == 1)
    net_typing ();
  else if (netmenu == NETMENU)
    ClearTyped ();
#endif
  changed = 0;
  if (IsPressedLeft ())
    {
      int             i;
      for (i = 0; i < nnumbers; i++)
	if (maxim[i].line == selected)
	  decrease (i);
    }
  if (IsPressedRight ())
    {
      int             i;
      for (i = 0; i < nnumbers; i++)
	if (maxim[i].line == selected)
	  increase (i);
    }
#ifdef MOUSE
  but = nomouse ? 0 : MouseButtons ();
  if (but)
    {
      int             i;
      for (i = 0; i < nnumbers; i++)
	{
	  if (MouseX () > maxim[i].x &&
	      MouseX () < maxim[i].x + 8 &&
	      MouseY () > maxim[i].y &&
	      MouseY () < maxim[i].y + 8)
	    increase (i);
	  if (MouseX () > minim[i].x &&
	      MouseX () < minim[i].x + 8 &&
	      MouseY () > minim[i].y &&
	      MouseY () < minim[i].y + 8)
	    decrease (i);
	}
    }
  if (!but && button)
    {
      int             i;
      i = (MouseY () - MAPHEIGHT / 2 - 20 + 5 * nmenu) / 10;
      if (i >= 0 && i < nmenu)
	{
	  selected = i;
#ifdef SOUND
	  if (ssound)
	    play_sound (S_CREATOR2);
#endif
	  menu[selected].func ();
	  button = 0;
	  return;
	}
    }
  button = but;
#endif
  if (IsPressedEsc ())
    {
      if(!esc) {
#ifdef NETSUPPORT
      if (client || server)
	quit ();
      else
#endif
      if (nnumbers == 2)
	quit ();
      else
	to_main_menu ();
      }
      esc=1;
    } else esc=0;
  if (IsPressedUp () && !mtime && selected > 0)
    selected--, fit_selector ();
  if (IsPressedDown () && !mtime && selected < nmenu - 1)
    selected++, fit_selector ();
  if (IsPressedEnter () && !mtime)
    ent = 1;
  if (!ent && enter)
    {
#ifdef SOUND
      if (ssound)
	play_sound (S_CREATOR2);
#endif
      menu[selected].func ();
    }
  enter = ent;
  if (!changed)
    inctime = 7, waittime = 0;

}

void
keys_keys ()
{
  static int      lscan_code;
  int             scan_code;
  scan_code = GetKey ();
  if (!scan_code && lscan_code)
    {
      keys[player][keynum] = lscan_code;
      keynum++;
      menuchanged = 1;
#ifdef SOUND
      if (ssound)
	play_sound (S_CREATOR2);
#endif
      if (keynum > (rotation[player] ? 2 : 3))
	{
	  player++;
	  keynum = 0;
	  if (player > lastplayer)
	    {
	      change_menu ();
	      gamemode = MENU;
	    }
	}
    }
  lscan_code = scan_code;
}


void
draw_keys (int draw)
{
  char            s[20];
  static char    *key[4] =
  {"UP", "DOWN", "LEFT", "RIGHT"};
  static char    *rkey[3] =
  {"ACCELERATION", "ROTATE LEFT", "ROTATE RIGHT"};
  if (!draw)
    return;
  nmenu = 2;
  sprintf (s, "PLAYER:%i", player + 1);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * strlen (s)), (int) YPOSITION (0), s);
  if (rotation[player])
    sprintf (s, "KEY:%s", rkey[keynum]);
  else
    sprintf (s, "KEY:%s", key[keynum]);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * strlen (s)), (int) YPOSITION (1), s);

}

#ifdef JOYSTICK
void
joy_keys ()
{
  int             status, tmp;
  static int      lastbutton, button;
  if (read (joystickdevice[joystick], &js_data, JS_RETURN) <= 0)
    {
      perror ("Joystick");
      joystickplayer[joystick] = -2;
      gamemode = MENU;
      change_menu ();
      return;
    }
  button = lastbutton;
  lastbutton = js_data.buttons + IsPressedEnter ();
  if (joypos == 0)
    {
      if ((button == 0x00 || lastbutton != 0x00))
	return;
      joypos++;

      for (tmp = 0; js_data.x > 0xff; tmp++, js_data.x = js_data.x >> 1);
      js_data.x = tmp;
      for (tmp = 0; js_data.y > 0xff; tmp++, js_data.y = js_data.y >> 1);
      js_data.y = tmp;

       
      status = ioctl (joystickdevice[joystick], JS_SET_CAL, &js_data);
      if (status == -1)
	{
	  perror ("Joystick");
	}
      return;
    }
  if ((button == 0x00 || lastbutton != 0x00))
    return;

  calibrated[joystick] = 1;
  center[joystick][0] = js_data.x;
  center[joystick][1] = js_data.y;
  gamemode = MENU;
  change_menu ();
}


void
draw_joy (CONST int draw)
{
  char            s[20];
  static char    *mess[2] =
  {"Move joystick to lower right corner", "Center joystick"};
  if (!draw)
    return;
  nmenu = 4;
  sprintf (s, "JOYSTICK:%i", joystick + 1);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * strlen (s)), (int) YPOSITION (0), s);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * strlen (mess[joypos])), (int) YPOSITION (1), mess[joypos]);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * 33), (int) YPOSITION (2), "and press either button or enter");
  sprintf (s, "x:%i y:%i", js_data.x, js_data.y);
  DrawWhiteMaskedText ((int) (MAPWIDTH / 2 - 4 * strlen (s)), (int) YPOSITION (3), s);

}

#endif
