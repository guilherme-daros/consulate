# `consulate::net`

IPv4 on any network interface, by the upstream lwIP without an operating system. Names no chip and no radio.

- `net/Link.hpp` — `Link`: what a network interface has to offer, as a table of functions for Ethernet frames. Frames are handed over in the main loop only.
- `net/Net.hpp` — `Net`: DHCP, answers to pings, and name lookups on a `Link`, or `serve()` for a network of the board's own.
- `net/DhcpServer.hpp` — `DhcpServer`: gives addresses to up to eight devices on such a network.
- `net/HttpGet.hpp` — `HttpGet`: a part of a file from a web server, without encryption.
- `net/Sockets.hpp` — `TcpSocket`, `TcpListener` for servers, and `UdpSocket`. They never block. For more, a program may use lwIP's raw API from its main loop.

`Net.cpp` and `Sockets.cpp` are compiled together with lwIP by `consulate_add_lwip()` in `cmake/lwip.cmake`, configured by `config/`. The caller gives it a source file with the two things that lwIP wants from the chip: a clock (`sys_now()`) and random numbers. The memory is in static pools, about 32 KB. lwIP is under a BSD licence, whose text has to go along with a program that contains it.
