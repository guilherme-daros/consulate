# `consulate::net`

IPv4 on any network interface, by the upstream lwIP without an operating system. Names no chip and no radio.

- `net/Link.hpp` — `Link`: what a network interface has to offer, as a table of functions for Ethernet frames. Frames are handed over in the main loop only.
- `net/Net.hpp` — `Net`: DHCP, answers to pings, and name lookups on a `Link`, or `serve()` for a network of the board's own.
- `net/DhcpServer.hpp` — `DhcpServer`: gives addresses to up to eight devices on such a network.
- `net/HttpGet.hpp` — `HttpGet`: a part of a file from a web server, without encryption.
- `net/Sockets.hpp` — `TcpSocket`, `TcpListener` for servers, and `UdpSocket`. They never block. For more, a program may use lwIP's raw API from its main loop.
- `net/Tls.hpp` — `TlsSocket`: an encrypted connection (TLS 1.2) to a server whose certificate and name are checked, on a `TcpSocket`.

`Net.cpp` and `Sockets.cpp` are compiled together with lwIP by `consulate_add_lwip()` in `cmake/lwip.cmake`, configured by `config/`. The caller gives it a source file with the two things that lwIP wants from the chip: a clock (`sys_now()`) and random numbers. The memory is in static pools, about 32 KB. lwIP is under a BSD licence, whose text has to go along with a program that contains it.

## Encrypted connections

`Tls.cpp` is compiled with the upstream mbedTLS (`4.1.2`, a branch that gets fixes until March 2029) by `consulate_add_tls()` in `cmake/mbedtls.cmake`. `NETWORK TLS` in `demo/CMakeLists.txt` adds it to a program. `demo/wifi_station`, built as `WifiTlsStation`, fetches a page with it.

- **Whom it trusts.** Only the root certificates that the program gives, and only for the name it asked for. There is no built-in list, and no way to turn the check off.
- **The time.** A certificate that has run out is accepted unless the program says what time it is (`TlsPeer::time`). The board has no clock of its own, and the time from an NTP server can be forged by whoever is in between. A certificate that was withdrawn is never noticed.
- **What it speaks.** TLS 1.2 with ECDHE and AES-128-GCM, AES-256-GCM or ChaCha20-Poly1305; certificates with P-256, P-384 or RSA keys, but no RSA-PSS signatures. No TLS 1.3, no client certificates, and no server side. Each connection starts anew: sessions are not resumed.
- **Cost.** About 95 KB of flash on a 32-bit chip, and 51 KB of RAM that are there all the time: a server may send records of 16 KB, and the certificates have to fit too. So one connection can be open at a time.
- **How long it takes.** With elliptic-curve certificates `update()` checks the signatures in slices, so that the rest of the main loop gets its turn. Only the key exchange is done in one go. Each signature with RSA, also one on another certificate of the chain, is checked in one go, which may be long. See the chip's library for what was measured.
- **Random numbers.** The keys are only as good as `mbedtls_platform_get_entropy()`, which the caller of `consulate_add_tls()` provides.
- **What the time gives away.** AES and GCM take a time that depends on the key. mbedTLS warns that somebody who measures it, possibly over the network, may find out the key. Each connection has new keys, which limits that. ChaCha20-Poly1305 does not have this weakness, and is what `TlsSocket` asks for first, but the server decides.
- **A server without a name.** `host` may be an address, if the certificate has it. mbedTLS then also sends it as the server's name, which the standard forbids, so some servers may refuse.
- mbedTLS is under the Apache 2.0 licence or the GPL 2.0 or later, as you choose. The text of the one you choose has to go along with a program that contains it.
