/***********************************************************
*                      K O U L E S                         *
*----------------------------------------------------------*
*  net.h  the network protocol: upstream's, as its own     *
*         clients and servers speak it                     *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
#ifdef NETSUPPORT
#ifndef NET_H
#define NET_H
/*
 * Every number on the wire is written a byte at a time, low byte
 * first, so the protocol is upstream's on a big-endian 68000 as on a
 * PC. Upstream's GETLONG read the third byte twice and never the
 * fourth; nothing it sends is 2^24 or more, so reading the fourth
 * changes no value it ever carried.
 */
#define PUTCHAR(d,v) *(unsigned char *)(d)=(unsigned char)(v);
#define GETCHAR(d,v) (v)=*(unsigned char *)(d);
#define PUTSHORT(d,v) *(unsigned char *)(d)=(unsigned short)(v)&0xff,*((unsigned char *)(d)+1)=((v)>>8)&0xff;
#define GETSHORT(d,v) v=*(unsigned char *)(d),v+=*((unsigned char *)(d)+1)<<8;
#define PUTLONG(d,v) *(unsigned char *)(d)=(unsigned short)(v)&0xff,*((unsigned char *)(d)+1)=((v)>>8)&0xff\
                                                              ,*((unsigned char *)(d)+2)=((v)>>16)&0xff\
                                                              ,*((unsigned char *)(d)+3)=((v)>>24)&0xff;
#define GETLONG(d,v) v=*(unsigned char *)(d),v+=*((unsigned char *)(d)+1)<<8;\
                     v+=(unsigned long)*((unsigned char *)(d)+2)<<16;\
                     v+=(unsigned long)*((unsigned char *)(d)+3)<<24;
#define HEADSIZE 1
/* Client messages */
#define CPRINT 0
#define CQUITS 1
#define CPOS 2
#define CEXPLOSSION 3
#define CCREATOR 4
#define CSOUND 5
#define CPLAYERS 6
#define CREG 7
#define CMENU2 8
#define CLEVEL 9
#define CGAME 10
#define CRELIABLE 11
#define COUTRO 12
#define NCMESSAGES 13
/* Server messages */
#define SPRINT 0
#define SQUIT 1
#define SPOS 2
#define SREGISTER 3
#define SSTART 4
#define SREADY 5
#define SJOYSTICK 6
#define SMOUSE 7
#define SROT 8
#define SKEY 9
#define SRELIABLE 10
#define SINIT 11
#define NSMESSAGES 12
#define PUTHEAD(long) PUTCHAR(buffer,long);
#define INITPACKETSIZE 16
#define REPLYSIZE 8
#define DEFAULTINITPORT 12345
/*
 * Upstream kept 64K for each of its buffers, eight of them a client
 * on the server. A frame's positions are 50 bytes in a busy level and
 * about 1.3K with all 255 objects alive, so a datagram is never near
 * 4K; reliable messages wait until they are acknowledged, and a
 * connection silent long enough to fill 4K of them has gone.
 */
#define NETBUFFERSIZE 4096
/* frames (1/25s) a peer may be silent before it is taken for gone */
#define NETSILENCE (25 * 10)
extern int      initport;

/* the game's side of a network game: menu.c's and objectsio.c's */
void            net_ended (const char *why);
void            net_takekeys (void);
void            net_menu_refresh (void);
void            cmenu2 (unsigned char *message, int size);
void            trim_objects (void);
int             write_objects (unsigned char *buffer);
int             read_objects (unsigned char *buffer, int size, int nodata);
int             colour_out (int c);
int             colour_in (int c);
#endif
#endif
