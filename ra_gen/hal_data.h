/* generated HAL header file - do not edit */
#ifndef HAL_DATA_H_
#define HAL_DATA_H_
#include <stdint.h>
#include "bsp_api.h"
#include "common_data.h"
#include "r_sci_uart.h"
#include "r_uart_api.h"
#include "r_gpt.h"
#include "r_timer_api.h"
FSP_HEADER
/** UART on SCI Instance. */
extern const uart_instance_t g_uart_data;

/** Access the UART instance using these structures when calling API functions directly (::p_api is not used). */
extern sci_uart_instance_ctrl_t g_uart_data_ctrl;
extern const uart_cfg_t g_uart_data_cfg;
extern const sci_uart_extended_cfg_t g_uart_data_cfg_extend;

#ifndef ra6m3_uart_data_callback
void ra6m3_uart_data_callback(uart_callback_args_t *p_args);
#endif
/** Timer on GPT Instance. */
extern const timer_instance_t g_timer_tick;

/** Access the GPT instance using these structures when calling API functions directly (::p_api is not used). */
extern gpt_instance_ctrl_t g_timer_tick_ctrl;
extern const timer_cfg_t g_timer_tick_cfg;

#ifndef ra6m3_timer_tick_callback
void ra6m3_timer_tick_callback(timer_callback_args_t *p_args);
#endif
/** UART on SCI Instance. */
extern const uart_instance_t g_uart_log;

/** Access the UART instance using these structures when calling API functions directly (::p_api is not used). */
extern sci_uart_instance_ctrl_t g_uart_log_ctrl;
extern const uart_cfg_t g_uart_log_cfg;
extern const sci_uart_extended_cfg_t g_uart_log_cfg_extend;

#ifndef ra6m3_uart_log_callback
void ra6m3_uart_log_callback(uart_callback_args_t *p_args);
#endif
void hal_entry(void);
void g_hal_init(void);
FSP_FOOTER
#endif /* HAL_DATA_H_ */
