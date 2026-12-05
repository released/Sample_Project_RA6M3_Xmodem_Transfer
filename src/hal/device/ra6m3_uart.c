/*_____ I N C L U D E S ____________________________________________________*/
#include <string.h>
#include "hal_data.h"
#include "custom_func.h"
#include "isp_project_config.h"
#include "ra6m3_isp.h"
#include "ra6m3_board.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static unsigned char g_rx[1024];
static volatile unsigned short g_head;
static volatile unsigned short g_tail;
static volatile unsigned short g_peak;
static volatile unsigned long g_errors;
static volatile unsigned long g_drops;
static volatile unsigned long g_tx_timeouts;
static volatile unsigned char g_tx_pending;
static unsigned char g_tx[ISP_FRAME_MAX];
static unsigned char g_ready;
static unsigned char g_fault;

void ra6m3_uart_data_callback(uart_callback_args_t *args);

/*_____ D E F I N I T I O N S ______________________________________________*/
#define RA6M3_RX_MASK (1023U)
#define RA6M3_TX_POLL_LIMIT (4000000UL)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
static unsigned char BaudValid(void)
{
    const sci_uart_extended_cfg_t *extended;
    const baud_setting_t *setting;
    uint64_t denominator;
    uint64_t actual;
    uint64_t expected;
    uint64_t difference;

    extended = (const sci_uart_extended_cfg_t *)g_uart_data_cfg.p_extend;
    if (ISP_BUS_RATE < 300UL || ISP_BUS_RATE > 2000000UL || extended == 0 ||
        extended->clock != SCI_UART_CLOCK_INT || extended->p_baud_setting == 0)
    {
        return 0U;
    }
    setting = extended->p_baud_setting;
    if (setting->semr_baudrate_bits_b.brme && setting->mddr < 128U)
    {
        return 0U;
    }
    if (setting->semr_baudrate_bits_b.abcse &&
        (setting->semr_baudrate_bits_b.abcs || setting->semr_baudrate_bits_b.bgdm))
    {
        return 0U;
    }
    /* FSP6.7 r_sci_uart g_div_coefficient: ABCSE selects6, otherwise32 is
     * halved by ABCS/BGDM. CKS scales by4. MDDR/256 applies only with BRME.
     */
    denominator = setting->semr_baudrate_bits_b.abcse ? 6UL :
        (32UL >> (setting->semr_baudrate_bits_b.abcs + setting->semr_baudrate_bits_b.bgdm));
    denominator *= (uint64_t)(1UL << (2U * setting->cks)) * ((uint64_t)setting->brr + 1U);
    denominator *= 256U;
    actual = (uint64_t)R_FSP_SystemClockHzGet(BSP_FEATURE_SCI_CLOCK) *
        (setting->semr_baudrate_bits_b.brme ? setting->mddr : 256U);
    expected = denominator * ISP_BUS_RATE;
    difference = actual > expected ? actual - expected : expected - actual;
    return (unsigned char)(actual && difference * 100U <= expected * 2U);
}

void ra6m3_uart_data_callback(uart_callback_args_t *args)
{
    unsigned short next;
    unsigned short depth;

    if (args == 0)
    {
        return;
    }
    if (args->event == UART_EVENT_RX_CHAR)
    {
        next = (unsigned short)((g_head + 1U) & RA6M3_RX_MASK);
        if (next == g_tail)
        {
            if (g_drops != 0xFFFFFFFFUL)
            {
                ++g_drops;
            }
            return;
        }
        g_rx[g_head] = (unsigned char)args->data;
        __DMB();
        g_head = next;
        depth = (unsigned short)((next - g_tail) & RA6M3_RX_MASK);
        if (depth > g_peak)
        {
            g_peak = depth;
        }
    }
    else if (args->event == UART_EVENT_TX_COMPLETE)
    {
        g_tx_pending = 0U;
    }
    else if (args->event == UART_EVENT_ERR_PARITY || args->event == UART_EVENT_ERR_FRAMING ||
             args->event == UART_EVENT_ERR_OVERFLOW || args->event == UART_EVENT_BREAK_DETECT)
    {
        if (g_errors != 0xFFFFFFFFUL)
        {
            ++g_errors;
        }
    }
}

unsigned char Ra6m3BusInit(void)
{
    if (g_ready || g_uart_data_cfg.channel != 8U ||
        g_uart_data_cfg.data_bits != UART_DATA_BITS_8 ||
        g_uart_data_cfg.parity != UART_PARITY_OFF ||
        g_uart_data_cfg.stop_bits != UART_STOP_BITS_1 ||
        g_uart_data_cfg.p_callback != ra6m3_uart_data_callback ||
        g_uart_data_cfg.rxi_irq < 0 || g_uart_data_cfg.tei_irq < 0 || !BaudValid())
    {
        return 0U;
    }
    g_head = 0U;
    g_tail = 0U;
    g_tx_pending = 0U;
    g_fault = 0U;
    if (R_SCI_UART_Open(&g_uart_data_ctrl, &g_uart_data_cfg) != FSP_SUCCESS)
    {
        return 0U;
    }
    g_ready = 1U;
    return 1U;
}

void Ra6m3BusStop(void)
{
    if (g_ready)
    {
        (void)R_SCI_UART_Close(&g_uart_data_ctrl);
        g_ready = 0U;
    }
}

unsigned char Ra6m3BusGet(unsigned char *byte)
{
    unsigned long irq;

    if (!g_ready || byte == 0)
    {
        return 0U;
    }
    irq = Ra6m3BoardIrqSave();
    if (g_tail == g_head)
    {
        Ra6m3BoardIrqRestore(irq);
        return 0U;
    }
    *byte = g_rx[g_tail];
    g_tail = (unsigned short)((g_tail + 1U) & RA6M3_RX_MASK);
    Ra6m3BoardIrqRestore(irq);
    return 1U;
}

unsigned char Ra6m3BusSend(const unsigned char *bytes, unsigned short size)
{
    unsigned long started;
    unsigned long guard;
    unsigned long limit;

    if (!g_ready || g_fault || g_tx_pending || bytes == 0 || !size || size > sizeof(g_tx) ||
        __get_IPSR() != 0U || __get_PRIMASK() != 0U)
    {
        return 0U;
    }
    memcpy(g_tx, bytes, size);
    g_tx_pending = 1U;
    if (R_SCI_UART_Write(&g_uart_data_ctrl, g_tx, size) != FSP_SUCCESS)
    {
        g_tx_pending = 0U;
        g_fault = 1U;
        return 0U;
    }
    started = get_tick();
    limit = ((unsigned long)size * 10000UL + ISP_BUS_RATE - 1UL) / ISP_BUS_RATE + 250UL;
    if (limit > 30000UL)
    {
        limit = 30000UL;
    }
    guard = RA6M3_TX_POLL_LIMIT * ((limit + 99UL) / 100UL);
    while (g_tx_pending && guard && (unsigned long)(get_tick() - started) < limit)
    {
        --guard;
        __NOP();
    }
    if (g_tx_pending)
    {
        g_fault = 1U;
        if (g_tx_timeouts != 0xFFFFFFFFUL)
        {
            ++g_tx_timeouts;
        }
        (void)R_SCI_UART_Abort(&g_uart_data_ctrl, UART_DIR_TX);
        return 0U;
    }
    return 1U;
}

unsigned char Ra6m3BusReplyComplete(void)
{
    return (unsigned char)(g_ready && !g_tx_pending && !g_fault);
}

unsigned char Ra6m3BusReplyAbandoned(void)
{
    return g_fault;
}

#if !defined(ISP_DEVICE_BOOT)
unsigned char Ra6m3BusIdle(void)
{
    unsigned long irq;
    unsigned char idle;

    irq = Ra6m3BoardIrqSave();
    idle = (unsigned char)(g_ready && !g_fault && !g_tx_pending && g_head == g_tail);
    Ra6m3BoardIrqRestore(irq);
    return idle;
}
#endif

void Ra6m3BusPoll(void)
{
}

void Ra6m3BusDiagnostics(unsigned char *bytes)
{
    unsigned long irq;

    memset(bytes, 0, ISP_DIAGNOSTIC_BYTES);
    irq = Ra6m3BoardIrqSave();
    bytes[0] = 1U;
    bytes[1] = 1U;
    bytes[2] = 0x0FU;
    IspWrite32(bytes + 4U, g_errors);
    IspWrite32(bytes + 8U, g_drops);
    IspWrite32(bytes + 12U, g_tx_timeouts);
    IspWrite32(bytes + 16U, g_peak);
    IspWrite32(bytes + 20U, (unsigned short)((g_head - g_tail) & RA6M3_RX_MASK));
    Ra6m3BoardIrqRestore(irq);
}
