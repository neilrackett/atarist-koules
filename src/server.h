/***********************************************************
*  server.h - hosting a network game (server.c)            *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
#ifdef NETSUPPORT
#ifndef SERVER_H
#define SERVER_H
/* listen for players: NULL, or why not for the player */
const char     *host_open (void);
/* the start of a frame: new players, and every player's messages */
void            host_poll (void);
/* the end of a frame: the positions, and everything queued, sent */
void            host_frame (void);
/* the game begins for everyone who has joined */
void            host_start (void);
/* the game ends for everyone, with why */
void            host_close (const char *why);
/* the lobby: how many have joined, and player n's machine or NULL */
int             host_joined (void);
const char     *host_player (int n);
extern const char *host_address;   /* this machine's, or NULL */
extern int      host_lobby;         /* bumped when the lobby changes */

void            SEffect (int n, int nos);
void            Outro (void);
void            Explosion (int x, int y, int type, int letter, int n);
void            CreatorsPoints (int radius, int x, int y, int color);
int             PlaySound (int s);
extern char     acceled[5];
#endif
#endif
