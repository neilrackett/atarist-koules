/***********************************************************
*  client.h - joining a network game (client.c)            *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
#ifdef NETSUPPORT
#ifndef CLIENT_H
#define CLIENT_H
extern char     servername[16];
/* join the game hosted at servername: NULL, or why not */
const char     *join_open (void);
/* the start of a frame: what the host sent */
void            join_poll (void);
/* the end of a frame: this machine's players' controls, sent */
void            join_frame (int displayed);
/* leave, telling the host why */
void            join_close (const char *why);
/* whether this frame brought new positions to draw */
extern int      join_newframe;
void            start_game (void);
#endif
#endif
