/* Replacement for the lost 2004/5 EasyNet library (only a July 2003 copy
   survives, in ../../Others/EasyNet). The interface and status codes were
   recovered from CocoGnut 1.22's !RunImage. Only the calls CocoGnut uses are
   here. All sockets are non-blocking; IP addresses are in network byte order. */
#ifndef __INCLUDE_EASYNET_H_
#define __INCLUDE_EASYNET_H_

#define ENET_LOOKINGUP           1
#define ENET_CONNECTING          2
#define ENET_CONNECTED           4
#define ENET_NOSUCHHOST         -1
#define ENET_TOOMANYSOCKETS     -4
#define ENET_HOSTUNREACHABLE    -5
#define ENET_CONNECTIONREFUSED  -6
#define ENET_ADDRESSINUSE       -7
#define ENET_NOCONNECTION       -8
#define ENET_TLSFAILED          -9
#define ENET_NOTCONNECTED     -253
#define ENET_BADHANDLE        -254
#define ENET_NOMEMORY         -255

#define ENET_EOL_LF 1

/* Both return a handle or < 0. Poll netCheckConnectionState afterwards: name
   lookup and connection failures are reported there. */
extern int netConnectToAddr(int ip, int port);
extern int netConnectToHost(const char *host, int port);
extern int netCheckConnectionState(int sock);
extern void netCloseSocket(int sock);

/* Peer encryption, NOT identity verification. Start on an outgoing or
   accepted stream, or exactly at a plaintext upgrade boundary. Poll
   netCheckConnectionState until connected; close on any failure. */
extern int netStartTLS(int sock, int server);
extern int netEncrypted(int sock);
/* Peek before starting TLS: 1 handshake, 0 plaintext, 2 wait, < 0 error. */
extern int netDetectTLS(int sock);

/* address may be NULL for all interfaces */
extern int netListen(const char *address, int port);
/* Returns ENET_NOCONNECTION if nobody is waiting */
extern int netAccept(int sock);

/* Bytes transferred, 0 if it would block, < 0 on error. Keep retrying
   unsent data in order, even when reads stall. TLS can commit the original
   record on a shorter retry; each call credits at most length bytes.
   The address and length may change, but not the unsent stream contents. */
extern int netSendData(int sock, const void *buffer, int length);
extern int netReadData(int sock, void *buffer, int length);

/* Read a line, without its LF, and terminate it with a NUL. eol must be
   ENET_EOL_LF. Returns < 0 on error, otherwise 0 and one of:
     *status 1              a line of *length - 1 characters is in buffer
     *status 0, *length 0   no complete line yet
     *status 0, *length n   the line needs a buffer of n bytes; call again */
extern int netReadLine(int sock, char *buffer, int size, int eol,
                       int *status, int *length);

/* Non-zero if the other end has closed the connection */
extern int netSocketClosed(int sock);

/* UDP, for CocoGnut's host caches: not in the original library. Data that
   cannot be sent now is lost, as it might be anyway. netReceiveFrom returns
   0 if nothing has arrived, or the sender did not send anything. */
extern int netOpenUDP(void);
extern int netSendTo(int sock, int ip, int port, const void *buffer, int length);
extern int netReceiveFrom(int sock, void *buffer, int length, int *ip, int *port);

/* Returns 0 and the address, ENET_LOOKINGUP (ask again later) or < 0 */
extern int netResolve(const char *name, int *ip);

extern int netGetLocalAddressInt(int sock, int *ip, int *port);
extern int netGetRemoteAddressInt(int sock, int *ip, int *port);

extern char *netDecodeState(int state);
extern char *netGetError(void);
extern void netDumpSocketList(int count);

#endif
