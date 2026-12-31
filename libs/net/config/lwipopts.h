#ifndef CONSULATE_LWIPOPTS_H
#define CONSULATE_LWIPOPTS_H

// lwIP's configuration: IPv4, one interface, everything from the main loop. See lwip/opt.h for the options.

#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_NETCONN 0
#define LWIP_SOCKET 0

// All memory is in static pools of lwIP's own; nothing uses malloc().
#define MEM_LIBC_MALLOC 0
#define MEMP_MEM_MALLOC 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE (8 * 1024)  // what is sent
#define PBUF_POOL_SIZE 12    // received frames, of 1.5 KB each
#define MEMP_NUM_TCP_SEG 32
#define MEMP_NUM_TCP_PCB 8
#define MEMP_NUM_TCP_PCB_LISTEN 2
#define MEMP_NUM_UDP_PCB 6  // DHCP and DNS take two

#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define LWIP_ICMP 1
#define LWIP_UDP 1
#define LWIP_TCP 1
#define LWIP_DNS 1
#define LWIP_DHCP 1
// Trust the server: checking that nobody else has the address first takes several seconds.
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_SINGLE_NETIF 1

#define SO_REUSE 1  // so that a listener can start again while its old connections end

#define TCP_MSS 1460
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define TCP_SND_QUEUELEN 16
// How often a packet is sent again before the connection counts as lost: a few minutes, instead of about ten.
#define TCP_MAXRTX 6

#define LWIP_CHKSUM_ALGORITHM 3
#define LWIP_STATS 0

#endif
