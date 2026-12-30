#ifndef CONSULATE_LWIP_ARCH_CC_H
#define CONSULATE_LWIP_ARCH_CC_H

// lwIP includes this file to learn about its host. C, because lwIP is.

#ifdef __cplusplus
extern "C" {
#endif
unsigned int consulate_lwip_rand(void);
#ifdef __cplusplus
}
#endif

#define LWIP_RAND() consulate_lwip_rand()
#define LWIP_NO_CTYPE_H 1

// There is no printf. A failed check is a bug in the program or in lwIP: stop there (rp2040/boot/FaultReport.hpp).
#define LWIP_PLATFORM_DIAG(x) ((void)0)
#define LWIP_PLATFORM_ASSERT(x) __builtin_trap()

#endif
