/***********************************************************************************************************************
 * INCLUDES
 **********************************************************************************************************************/
#include "hal_data.h"
#include "fsp_version.h"
#include "custom_func.h"
#include "ra6m3_board.h"

/***********************************************************************************************************************
 * DECLARATIONS
 **********************************************************************************************************************/
static volatile unsigned char g_log_tx_pending;
static unsigned char g_log_byte;
static unsigned char g_board_ready;
static unsigned char g_log_fault;
#if !defined(ISP_DEVICE_BOOT)
static unsigned char g_log_rx[32];
static volatile unsigned char g_log_rx_head;
static volatile unsigned char g_log_rx_tail;
static volatile unsigned char g_log_rx_invalid;
#endif

void ra6m3_uart_log_callback(uart_callback_args_t *args);
void ra6m3_timer_tick_callback(timer_callback_args_t *args);

/***********************************************************************************************************************
 * DEFINITIONS
 **********************************************************************************************************************/
#if FSP_VERSION_MAJOR != 6U || FSP_VERSION_MINOR != 7U || FSP_VERSION_PATCH != 0U
#error This project requires its selected official FSP 6.7.0 package.
#endif

#define RA6M3_LOG_CHANNEL       (7U)
#define RA6M3_TICK_CHANNEL      (0U)
#define RA6M3_LOG_TIMEOUT_MS    (100UL)
#define RA6M3_LOG_POLL_LIMIT    (4000000UL)
#define RA6M3_LOG_MAX_BYTES     (192U)
#define RA6M3_LED_PIN           BSP_IO_PORT_04_PIN_03

/***********************************************************************************************************************
 * FUNCTIONS
 **********************************************************************************************************************/
void ra6m3_timer_tick_callback(timer_callback_args_t *args)
{
    if (args != 0 && args->event == TIMER_EVENT_CYCLE_END)
    {
        tmr_1ms_IRQ();
    }
}

void ra6m3_uart_log_callback(uart_callback_args_t *args)
{
#if !defined(ISP_DEVICE_BOOT)
    unsigned char next;
#endif

    if (args == 0)
    {
        return;
    }
    if (args->event == UART_EVENT_TX_COMPLETE)
    {
        /* TX_DATA_EMPTY does not establish completion of the final stop bit. */
        g_log_tx_pending = 0U;
    }
#if !defined(ISP_DEVICE_BOOT)
    else if (args->event == UART_EVENT_RX_CHAR)
    {
        next = (unsigned char)((g_log_rx_head + 1U) & 31U);
        if (next == g_log_rx_tail)
        {
            g_log_rx_invalid = 1U;
            return;
        }
        g_log_rx[g_log_rx_head] = (unsigned char)args->data;
        __DMB();
        g_log_rx_head = next;
    }
    else if (args->event == UART_EVENT_ERR_PARITY || args->event == UART_EVENT_ERR_FRAMING ||
             args->event == UART_EVENT_ERR_OVERFLOW || args->event == UART_EVENT_BREAK_DETECT)
    {
        g_log_rx_invalid = 1U;
    }
#endif
}

unsigned long Ra6m3BoardMillis(void)
{
    return get_tick();
}

unsigned long Ra6m3BoardIrqSave(void)
{
    unsigned long irq_state;

    irq_state = __get_PRIMASK();
    __disable_irq();
    __DMB();
    return irq_state;
}

void Ra6m3BoardIrqRestore(unsigned long irq_state)
{
    __DMB();
    __set_PRIMASK((uint32_t)irq_state);
    __ISB();
}

unsigned char Ra6m3BoardInit(void)
{
    fsp_err_t result;
    timer_info_t timer;

    if (g_board_ready || __get_IPSR() != 0U ||
        g_uart_log_cfg.channel != RA6M3_LOG_CHANNEL ||
        g_uart_log_cfg.data_bits != UART_DATA_BITS_8 ||
        g_uart_log_cfg.parity != UART_PARITY_OFF ||
        g_uart_log_cfg.stop_bits != UART_STOP_BITS_1 ||
        g_uart_log_cfg.p_callback != ra6m3_uart_log_callback ||
        g_uart_log_cfg.txi_irq < 0 || g_uart_log_cfg.tei_irq < 0 ||
        g_timer_tick_cfg.channel != RA6M3_TICK_CHANNEL ||
        g_timer_tick_cfg.mode != TIMER_MODE_PERIODIC ||
        g_timer_tick_cfg.p_callback != ra6m3_timer_tick_callback ||
        g_timer_tick_cfg.cycle_end_irq < 0)
    {
        return 0U;
    }
    /* Generated hal_warmstart.c owns IOPORT Open at POST_C. The schematic's
     * LED1 anode is driven by P403 through E27/R32; HIGH is active.
     */
    if (R_IOPORT_PinWrite(&g_ioport_ctrl, RA6M3_LED_PIN, BSP_IO_LEVEL_LOW) != FSP_SUCCESS)
    {
        return 0U;
    }
    g_log_tx_pending = 0U;
    g_log_fault = 0U;
#if !defined(ISP_DEVICE_BOOT)
    if (g_uart_log_cfg.rxi_irq < 0)
    {
        return 0U;
    }
    g_log_rx_head = 0U;
    g_log_rx_tail = 0U;
    g_log_rx_invalid = 0U;
#endif
    result = R_SCI_UART_Open(&g_uart_log_ctrl, &g_uart_log_cfg);
    if (result != FSP_SUCCESS)
    {
        return 0U;
    }
    result = R_GPT_Open(&g_timer_tick_ctrl, &g_timer_tick_cfg);
    if (result != FSP_SUCCESS)
    {
        (void)R_SCI_UART_Close(&g_uart_log_ctrl);
        return 0U;
    }
    result = R_GPT_InfoGet(&g_timer_tick_ctrl, &timer);
    if (result != FSP_SUCCESS || timer.clock_frequency < 1000UL ||
        timer.clock_frequency % 1000UL || timer.period_counts != timer.clock_frequency / 1000UL)
    {
        (void)R_GPT_Close(&g_timer_tick_ctrl);
        (void)R_SCI_UART_Close(&g_uart_log_ctrl);
        return 0U;
    }
    result = R_GPT_Start(&g_timer_tick_ctrl);
    if (result != FSP_SUCCESS)
    {
        (void)R_GPT_Close(&g_timer_tick_ctrl);
        (void)R_SCI_UART_Close(&g_uart_log_ctrl);
        return 0U;
    }
    g_board_ready = 1U;
    return 1U;
}

unsigned char Ra6m3BoardLedWrite(unsigned char enabled)
{
    if (!g_board_ready)
    {
        return 0U;
    }
    return (unsigned char)(R_IOPORT_PinWrite(&g_ioport_ctrl, RA6M3_LED_PIN,
                                            enabled ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW) == FSP_SUCCESS);
}

unsigned char Ra6m3BoardLogWrite(const unsigned char *bytes, unsigned short size)
{
    unsigned long started;
    unsigned long guard;

    if (!g_board_ready || g_log_fault || g_log_tx_pending || bytes == 0 ||
        !size || size > RA6M3_LOG_MAX_BYTES || __get_IPSR() != 0U || __get_PRIMASK() != 0U)
    {
        return 0U;
    }
    started = get_tick();
    guard = RA6M3_LOG_POLL_LIMIT;
    g_log_tx_pending = 1U;
    if (R_SCI_UART_Write(&g_uart_log_ctrl, bytes, size) != FSP_SUCCESS)
    {
        g_log_tx_pending = 0U;
        g_log_fault = 1U;
        return 0U;
    }
    while (g_log_tx_pending && guard &&
           (unsigned long)(get_tick() - started) < RA6M3_LOG_TIMEOUT_MS)
    {
        --guard;
        __NOP();
    }
    if (g_log_tx_pending)
    {
        g_log_fault = 1U;
        (void)R_SCI_UART_Abort(&g_uart_log_ctrl, UART_DIR_TX);
        /* The caller's storage remains alive after failure. No automatic
         * retry or buffer reuse occurs even if a late IRQ completes this TX.
         */
        return 0U;
    }
    return 1U;
}

int Ra6m3BoardLogPutChar(unsigned char ch)
{
    if (!g_board_ready || g_log_fault || g_log_tx_pending ||
        __get_IPSR() != 0U || __get_PRIMASK() != 0U)
    {
        return -1;
    }
    /* Static storage survives failed TX. Check ownership before changing it. */
    g_log_byte = ch;
    if (!Ra6m3BoardLogWrite(&g_log_byte, 1U))
    {
        return -1;
    }
    return (int)ch;
}

#if !defined(ISP_DEVICE_BOOT)
unsigned char Ra6m3BoardLogGet(unsigned char *byte)
{
    unsigned long irq_state;

    if (!g_board_ready || byte == 0 || __get_IPSR() != 0U || __get_PRIMASK() != 0U)
    {
        return 0U;
    }
    irq_state = Ra6m3BoardIrqSave();
    if (g_log_rx_invalid)
    {
        /* Discard an ambiguous input batch; a fresh key may be entered later. */
        g_log_rx_tail = g_log_rx_head;
        g_log_rx_invalid = 0U;
        Ra6m3BoardIrqRestore(irq_state);
        return 0U;
    }
    if (g_log_rx_tail == g_log_rx_head)
    {
        Ra6m3BoardIrqRestore(irq_state);
        return 0U;
    }
    *byte = g_log_rx[g_log_rx_tail];
    g_log_rx_tail = (unsigned char)((g_log_rx_tail + 1U) & 31U);
    Ra6m3BoardIrqRestore(irq_state);
    return 1U;
}

unsigned char Ra6m3BoardLogIdle(void)
{
    return (unsigned char)(Ra6m3BoardLogTxIdle() &&
                           __get_IPSR() == 0U && __get_PRIMASK() == 0U);
}

unsigned char Ra6m3BoardLogTxIdle(void)
{
    /* Read-only ownership query also supports the final masked reset check. */
    return (unsigned char)(g_board_ready && !g_log_fault && !g_log_tx_pending);
}

void Ra6m3BoardSoftwareReset(void)
{
    if (!g_board_ready || g_log_fault || g_log_tx_pending || __get_IPSR() != 0U)
    {
        return;
    }
    __disable_irq();
    __DSB();
    NVIC_SystemReset();
}
#endif
