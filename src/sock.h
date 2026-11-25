/***********************************************************
*  sock.h - upstream's datagram calls, which the Atari     *
*           provides over STinG (stdl/sock.c)              *
***********************************************************/
/* Changes for Atari ST/STE with STDL                      *
 *  Copyright(c)2026 by Neil Rackett                       *
 ************************NR*********************************/
#ifndef _SOCK_INCLUDED
#define _SOCK_INCLUDED
#include <errno.h>
/* what libcmini's errno.h has not got, at mintlib's values */
#ifndef EAGAIN
#define EAGAIN 11
#endif
#ifndef EWOULDBLOCK
#define EWOULDBLOCK EAGAIN
#endif
#ifndef EINTR
#define EINTR 4
#endif
#ifndef EMFILE
#define EMFILE 24
#endif
#ifndef EINVAL
#define EINVAL 22
#endif
#ifndef ENOMEM
#define ENOMEM 12
#endif
#ifndef ENOSYS
#define ENOSYS 38
#endif
extern void     SetTimeout (int, int);
extern int      GetPortNum (int);
extern char    *GetSockAddr (int);
extern int      SetSocketReceiveBufferSize (int, int);
extern int      SetSocketSendBufferSize (int, int);
extern int      SetSocketNonBlocking (int, int);
extern int      GetSocketError (int);
extern int      SocketReadable (int);
extern int      DgramConnect (int, char *, int);
extern int      DgramSend (int, char *, int, char *, int);
extern int      DgramReceiveAny (int, char *, int);
extern int      DgramReceiveConnected (int, char *, int);
extern int      CreateDgramSocket (int);
extern int      SocketClose (int);
extern char    *DgramLastaddr (void);
extern int      DgramLastport (void);
/* STinG found, or why not: NULL, or a message for the player */
extern const char *NetInit (void);
/* this machine's address on the network, or NULL */
extern const char *NetLocalAddr (void);
#endif
