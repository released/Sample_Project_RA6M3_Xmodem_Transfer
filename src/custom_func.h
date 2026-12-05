#ifndef CUSTOM_FUNC_H
#define CUSTOM_FUNC_H

/*_____ I N C L U D E S ____________________________________________________*/
#include <stdint.h>

/*_____ D E C L A R A T I O N S ____________________________________________*/

typedef struct _app_status_t
{
    unsigned char initialized;
    unsigned char init_error;
    unsigned char led_error;
    unsigned char log_error;
} APP_STATUS_T;

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#ifdef __cplusplus
extern "C"
{
#endif

unsigned long get_tick(void);
void set_tick(unsigned long t);
void tick_counter(void);
void tmr_1ms_IRQ(void);

void LED_Toggle(void);
void loop(void);
void hardware_init(void);

#if !defined(ISP_DEVICE_BOOT)
extern uint32_t g_u32_counter;
void UARTx_Process(unsigned char rxbuf);
void RA6M3_software_reset(void);
#endif

const APP_STATUS_T *AppStatusGet(void);

#ifdef __cplusplus
}
#endif

#endif
