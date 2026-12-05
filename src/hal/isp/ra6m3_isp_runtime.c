/*_____ I N C L U D E S ____________________________________________________*/
#include <string.h>
#include "custom_func.h"
#include "isp_project_config.h"
#include "ra6m3_isp.h"
#include "isp_device.h"
#if defined(ISP_XMODEM)
#include "isp_xmodem.h"
#endif
#include "ra6m3_image_layout.h"
#include "image_metadata_config.h"
#if !defined(ISP_DEVICE_BOOT)
#include "retarget.h"
#include "hal/device/ra6m3_board.h"
#define ISP_CONSOLE_PRINTF
#include "isp_console.inc"
#endif

/*_____ D E C L A R A T I O N S ____________________________________________*/
static IspDevice g_device;
static IspStream g_stream;
static IspPacket g_request;
static IspPacket g_reply;
static unsigned char g_wire[ISP_FRAME_MAX];
static unsigned char g_initialized;
static unsigned char g_pending;
static unsigned short g_last_rx;
static unsigned short g_reply_started;
#if defined(ISP_DEVICE_BOOT)
static unsigned long g_last_activity;
#endif
#if defined(ISP_XMODEM)
static IspXmodem g_x;
static unsigned char g_streaming;
#if !defined(ISP_DEVICE_BOOT)
static unsigned long g_sink_crc;
#endif
#endif

static const IspDeviceConfig g_config = {
    ISP_CONTRACT_ID, 0U, ISP_UPDATE_TRANSPORT, 64U, RA6M3_IMAGE_TARGET_ID, 0U, 0U,
    RA6M3_IMAGE_APP_START, RA6M3_IMAGE_APP_CAPACITY, RA6M3_IMAGE_FLASH_SIZE,
    RA6M3_IMAGE_BOOT_SIZE, RA6M3_IMAGE_ERASE_SIZE, IMAGE_BOOT_VERSION, IMAGE_BOOT_BUILD,
    ISP_BUS_RATE, 0UL, 0UL, 0UL, 0U, 0U, {0U, 0U},
    {'R', '7', 'F', 'A', '6', 'M', '3', 'A', 'H', '3', 'C', 'F', 'C', 0, 0, 0},
    {'R', 'A', '6', 'M', '3', 0, 0, 0, 0, 0, 0, 0}, RA6M3_IMAGE_IRQ_ABI};

#if defined(ISP_DEVICE_BOOT)
static const IspDeviceOps g_ops = {Ra6m3MetadataCheck, Ra6m3FlashErase,
    Ra6m3FlashWrite, Ra6m3FlashRead, Ra6m3ImageVerify};
#elif defined(ISP_DEVICE_APP)
static const IspDeviceOps g_ops = {0, 0, 0, Ra6m3FlashRead, Ra6m3ImageVerify};
#endif

/*_____ D E F I N I T I O N S ______________________________________________*/
#define RA6M3_FRAME_IDLE_MS (200U)
#define RA6M3_REPLY_IDLE_MS (2000U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
static unsigned short IspTick(void)
{
    return (unsigned short)get_tick();
}

#if !defined(ISP_DEVICE_BOOT)
unsigned char IspConsoleReceive(unsigned char *value)
{
    /* Project UARTx_Process owns SCI7 Z/z/X/x; do not consume its RX queue. */
    (void)value;
    return 0U;
}

unsigned char IspConsoleTxIdle(void)
{
    return Ra6m3BoardLogTxIdle();
}

unsigned char IspConsoleTransmit(unsigned char value)
{
    if (!Ra6m3BoardLogIdle())
    {
        return 0U;
    }
    return (unsigned char)(SendChar(value) >= 0);
}

unsigned char IspConsoleBusIdle(void)
{
    return Ra6m3BusIdle();
}

unsigned char IspConsoleReplyComplete(void)
{
    return Ra6m3BusReplyComplete();
}

unsigned char IspConsoleReplyAbandoned(void)
{
    return Ra6m3BusReplyAbandoned();
}

unsigned short IspConsoleTick(void)
{
    return IspTick();
}

void IspConsoleReset(void)
{
    RA6M3_software_reset();
}
#endif

static void PerformAction(void)
{
    unsigned char action;

    action = g_pending;
    g_pending = ISP_ACTION_NONE;
#if !defined(ISP_DEVICE_TRANSFER)
    if (action == ISP_ACTION_ENTER)
    {
        Ra6m3RequestReset(RA6M3_RESET_ENTER);
    }
    if (action == ISP_ACTION_RESET)
    {
        Ra6m3RequestReset(RA6M3_RESET_UPDATE);
    }
#else
    (void)action;
#endif
}

#if defined(ISP_XMODEM)
static unsigned char StreamWrite(unsigned long offset, const unsigned char *bytes,
                                  unsigned short size)
{
#if defined(ISP_DEVICE_BOOT)
    return (unsigned char)(IspDeviceWrite(&g_device, offset, bytes, size) == ISP_OK);
#else
    unsigned short at;
    unsigned char bit;

    (void)offset;
    for (at = 0U; at < size; ++at)
    {
        g_sink_crc ^= bytes[at];
        for (bit = 0U; bit < 8U; ++bit)
        {
            g_sink_crc = (g_sink_crc >> 1) ^ ((g_sink_crc & 1UL) ? 0xEDB88320UL : 0UL);
        }
    }
    g_device.written += size;
    return 1U;
#endif
}

static unsigned char StreamFinish(void)
{
#if defined(ISP_DEVICE_BOOT)
    if (IspDeviceFinish(&g_device) != ISP_OK)
    {
        return 0U;
    }
    g_pending = g_device.action;
    g_reply_started = IspTick();
    return 1U;
#else
    g_device.active = 0U;
    return (unsigned char)((g_sink_crc ^ 0xFFFFFFFFUL) == g_device.image_crc);
#endif
}

static void StreamAbort(void)
{
    g_device.active = 0U;
    g_device.staged = 0U;
    g_pending = ISP_ACTION_NONE;
#if defined(ISP_DEVICE_BOOT)
    Ra6m3FlashCancel();
#endif
}

static void StreamSend(unsigned char byte)
{
    if (!Ra6m3BusSend(&byte, 1U))
    {
        StreamAbort();
        g_x.active = 0U;
    }
}

static const IspXmodemOps g_x_ops = {StreamWrite, StreamFinish, StreamAbort, StreamSend};
#endif

void IspProjectInit(void)
{
#if !defined(ISP_DEVICE_TRANSFER)
    unsigned long version;
    unsigned long build;
    unsigned long size;
    unsigned char control;
    unsigned char valid;
#if defined(ISP_DEVICE_BOOT)
    unsigned char enter;
#endif
#endif
    g_initialized = 0U;
#if !defined(ISP_DEVICE_TRANSFER)
#if defined(ISP_DEVICE_BOOT)
    enter = Ra6m3TakeBootRequest();
#endif
    valid = Ra6m3Installed(&version, &build, &size, &control);
#if defined(ISP_DEVICE_BOOT)
    if (valid && !enter)
    {
        Ra6m3LaunchApp();
        return;
    }
    if (!Ra6m3FlashInit())
    {
        return;
    }
    IspDeviceInit(&g_device, &g_config, &g_ops, ISP_MODE_BOOT);
#else
    if (!valid)
    {
        Ra6m3RequestReset(RA6M3_RESET_ENTER);
        return;
    }
    IspDeviceInit(&g_device, &g_config, &g_ops, ISP_MODE_APP);
#endif
    if (valid)
    {
        IspDeviceInstalled(&g_device, version, build, size, control);
    }
#else
    /* The standalone role has no Flash callbacks, including read/verify. */
    IspDeviceInit(&g_device, &g_config, 0, ISP_MODE_TRANSFER);
#endif
    if (!Ra6m3BusInit())
    {
        return;
    }
#if !defined(ISP_DEVICE_BOOT) && !defined(ISP_I2C)
    IspDeviceSetDiagnostics(&g_device, Ra6m3BusDiagnostics);
#endif
    IspStreamInit(&g_stream);
#if !defined(ISP_DEVICE_BOOT)
    IspConsoleInit();
#endif
    g_pending = ISP_ACTION_NONE;
    g_last_rx = IspTick();
#if defined(ISP_DEVICE_BOOT)
    g_last_activity = get_tick();
#endif
    g_initialized = 1U;
}

void IspProjectPoll(void)
{
    unsigned char byte;
    unsigned short length;
    unsigned short budget;

    if (!g_initialized)
    {
        return;
    }
#if !defined(ISP_DEVICE_BOOT)
    if (RA6M3_LOG_ENABLE)
    {
        IspConsolePoll(0U);
    }
#endif
    Ra6m3BusPoll();
#if defined(ISP_DEVICE_BOOT)
    if (g_device.valid && !g_device.dirty && !g_device.active && !g_pending &&
        (unsigned long)(get_tick() - g_last_activity) >= 30000UL)
    {
        Ra6m3LaunchApp();
        return;
    }
#endif
    if (g_pending)
    {
        if (Ra6m3BusReplyAbandoned() ||
            (unsigned short)(IspTick() - g_reply_started) >= RA6M3_REPLY_IDLE_MS)
        {
            g_pending = ISP_ACTION_NONE;
            g_device.action = ISP_ACTION_NONE;
        }
        else if (Ra6m3BusReplyComplete())
        {
            PerformAction();
        }
    }
#if defined(ISP_XMODEM)
    if (g_streaming)
    {
        IspXmodemPoll(&g_x, IspTick(), &g_x_ops);
        budget = 256U;
        while (g_x.active && budget && Ra6m3BusGet(&byte))
        {
            --budget;
#if defined(ISP_DEVICE_BOOT)
            g_last_activity = get_tick();
#endif
            IspXmodemFeed(&g_x, byte, IspTick(), &g_x_ops);
        }
        if (!g_x.active)
        {
            g_streaming = 0U;
            IspStreamInit(&g_stream);
            if (g_pending && Ra6m3BusReplyComplete())
            {
                PerformAction();
            }
        }
        return;
    }
#endif
    if (g_stream.count && (unsigned short)(IspTick() - g_last_rx) >= RA6M3_FRAME_IDLE_MS)
    {
        IspStreamInit(&g_stream);
    }
    budget = ISP_FRAME_MAX;
#if defined(ISP_I2C)
    while (budget && Ra6m3BusGet(&byte))
    {
        --budget;
        g_stream.bytes[g_stream.count++] = byte;
    }
    length = g_stream.count;
    g_stream.count = 0U;
    if (!length || !IspDecode(g_stream.bytes, length, &g_request))
    {
        return;
    }
    /* STOP owns the whole candidate. Trailing bytes invalidate the request. */
    {
#else
    while (budget && Ra6m3BusGet(&byte))
    {
        --budget;
        g_last_rx = IspTick();
        if (!IspStreamFeed(&g_stream, byte, &g_request))
        {
            continue;
        }
#endif
#if defined(ISP_DEVICE_BOOT)
        g_last_activity = get_tick();
#endif
        g_pending = ISP_ACTION_NONE;
#if defined(ISP_DEVICE_APP)
        g_device.ready = (unsigned char)(get_tick() != 0UL);
#endif
#if !defined(ISP_DEVICE_BOOT)
        if (RA6M3_LOG_ENABLE)
        {
            IspConsoleTrace(&g_request);
        }
#endif
        IspDeviceProcess(&g_device, &g_request, &g_reply);
        length = IspEncode(&g_reply, g_wire);
        if (!Ra6m3BusSend(g_wire, length))
        {
            g_device.action = ISP_ACTION_NONE;
            return;
        }
#if !defined(ISP_DEVICE_BOOT)
        if (RA6M3_LOG_ENABLE)
        {
            IspConsoleTrace(&g_reply);
        }
#endif
        if (!g_reply.status)
        {
#if defined(ISP_XMODEM)
            if (g_device.active && (g_request.command == ISP_CMD_START ||
                g_request.command == ISP_CMD_FORCE_START ||
                g_device.action == ISP_ACTION_STREAM_TEST))
            {
                IspXmodemInit(&g_x, g_device.image_size, IspTick());
                g_streaming = 1U;
#if !defined(ISP_DEVICE_BOOT)
                g_sink_crc = 0xFFFFFFFFUL;
#endif
                return;
            }
#endif
            g_pending = g_device.action;
            g_reply_started = IspTick();
            if (g_pending && Ra6m3BusReplyComplete())
            {
                PerformAction();
            }
        }
        /* One framed request per foreground turn bounds processing/Log latency. */
        return;
    }
}

unsigned char IspProjectReady(void)
{
    return g_initialized;
}

#if !defined(ISP_DEVICE_BOOT)
unsigned char IspProjectConsoleIdle(void)
{
    if (!g_initialized || g_device.active || g_pending || g_stream.count)
    {
        return 0U;
    }
#if defined(ISP_XMODEM)
    if (g_streaming)
    {
        return 0U;
    }
#endif
    return (unsigned char)(IspConsoleIdle() && Ra6m3BusIdle());
}
#endif
