#ifndef RA6M3_ISP_H
#define RA6M3_ISP_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "isp_protocol.h"
#if !defined(ISP_DEVICE_BOOT)
#include "isp_console.h"
#endif

/*_____ D E C L A R A T I O N S ____________________________________________*/
void IspProjectInit(void);
unsigned char IspProjectReady(void);
void IspProjectPoll(void);
#if !defined(ISP_DEVICE_BOOT)
unsigned char IspProjectConsoleIdle(void);
unsigned char Ra6m3BusIdle(void);
#endif
unsigned char Ra6m3BusInit(void);
void Ra6m3BusStop(void);
unsigned char Ra6m3BusGet(unsigned char *byte);
unsigned char Ra6m3BusSend(const unsigned char *bytes, unsigned short size);
unsigned char Ra6m3BusReplyComplete(void);
unsigned char Ra6m3BusReplyAbandoned(void);
void Ra6m3BusPoll(void);
void Ra6m3BusDiagnostics(unsigned char *bytes);
unsigned char Ra6m3Installed(unsigned long *version, unsigned long *build,
                            unsigned long *size, unsigned char *control);
unsigned char Ra6m3FlashRead(unsigned long address, unsigned char *bytes, unsigned short size);
unsigned char Ra6m3ImageVerify(unsigned long size, unsigned long crc);
unsigned char Ra6m3MetadataCheck(const unsigned long *words);
void Ra6m3RequestReset(unsigned long reason);
unsigned char Ra6m3TakeBootRequest(void);
unsigned char Ra6m3AppEntryValid(void);
void Ra6m3LaunchApp(void);

#if defined(ISP_DEVICE_BOOT)
unsigned char Ra6m3FlashInit(void);
unsigned char Ra6m3FlashErase(unsigned long address);
unsigned char Ra6m3FlashWrite(unsigned long address, const unsigned char *bytes);
unsigned char Ra6m3FlashFlush(void);
void Ra6m3FlashCancel(void);
#endif

/*_____ D E F I N I T I O N S ______________________________________________*/
#define RA6M3_RESET_ENTER (0x454E5452UL)
#define RA6M3_RESET_UPDATE (0x55504454UL)

#endif
