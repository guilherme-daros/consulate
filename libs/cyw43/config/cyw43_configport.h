#ifndef CONSULATE_CYW43_CONFIGPORT_H
#define CONSULATE_CYW43_CONFIGPORT_H

// cyw43-driver includes this file to learn about its host. C, because the driver is. Cyw43.cpp has the
// functions that need nothing of the processor; the processor's library has the rest.

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CYW43_USE_SPI 1
#define CYW43_LWIP 0
#define CYW43_GPIO 1
#define CYW43_NUM_GPIOS 3
#define CYW43_USE_OTP_MAC 1
#define CYW43_HAL_MAC_WLAN0 0
#define CYW43_IOCTL_TIMEOUT_US 1000000

// There is no printf. What went wrong shows in the error that Cyw43::start() returns.
#define CYW43_PRINTF(...) ((void)0)

// The driver expects its host to have this one.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#define CYW43_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

// The driver returns these negated.
#define CYW43_EPERM 1
#define CYW43_EIO 5
#define CYW43_EINVAL 22
#define CYW43_ETIMEDOUT 110

// Everything runs in the caller's context: no interrupts, no threads, nothing to lock.
#define CYW43_THREAD_ENTER
#define CYW43_THREAD_EXIT
#define CYW43_THREAD_LOCK_CHECK

#define CYW43_SDPCM_SEND_COMMON_WAIT cyw43_delay_us(10);
#define CYW43_DO_IOCTL_WAIT cyw43_delay_us(10);

// Names for the pins that the driver touches by itself, not their numbers: the processor's library knows which they
// are.
#define CYW43_PIN_WL_REG_ON 0
#define CYW43_PIN_WL_HOST_WAKE 1

typedef unsigned cyw43_hal_pin_obj_t;
#define CYW43_HAL_PIN_MODE_INPUT 0
#define CYW43_HAL_PIN_MODE_OUTPUT 1
#define CYW43_HAL_PIN_PULL_NONE 0

void cyw43_hal_pin_config(cyw43_hal_pin_obj_t pin, uint32_t mode, uint32_t pull, uint32_t alt);
int cyw43_hal_pin_read(cyw43_hal_pin_obj_t pin);
void cyw43_hal_pin_low(cyw43_hal_pin_obj_t pin);
void cyw43_hal_pin_high(cyw43_hal_pin_obj_t pin);

// For Cyw43::wait(): sleeps until the chip raises CYW43_PIN_WL_HOST_WAKE, any interrupt comes, or this time is over.
void cyw43_hal_wait_host_wake(uint32_t max_us);

uint32_t cyw43_hal_ticks_us(void);
uint32_t cyw43_hal_ticks_ms(void);
void cyw43_delay_us(uint32_t us);
void cyw43_delay_ms(uint32_t ms);

void cyw43_hal_get_mac(int idx, uint8_t buf[6]);
void cyw43_hal_generate_laa_mac(int idx, uint8_t buf[6]);

void cyw43_schedule_internal_poll_dispatch(void (*func)(void));

#ifdef __cplusplus
}
#endif

#endif
