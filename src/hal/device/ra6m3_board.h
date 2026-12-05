#ifndef RA6M3_BOARD_H
#define RA6M3_BOARD_H

/***********************************************************************************************************************
 * FUNCTIONS
 **********************************************************************************************************************/
#ifdef __cplusplus
extern "C"
{
#endif

/* The project-local FSP adapter owns initialization, SCI7 and GPT0. All callers
 * are foreground-only. ISR callbacks update bounded state without logging.
 */
unsigned char Ra6m3BoardInit(void);
unsigned long Ra6m3BoardMillis(void);
unsigned long Ra6m3BoardIrqSave(void);
void Ra6m3BoardIrqRestore(unsigned long irq_state);
unsigned char Ra6m3BoardLedWrite(unsigned char enabled);
/* Return1 only after complete TX. Failed/unknown TX must not retain automatic
 * permission to reuse the buffer. The caller must preserve failed TX storage.
 */
unsigned char Ra6m3BoardLogWrite(const unsigned char *bytes, unsigned short size);
int Ra6m3BoardLogPutChar(unsigned char ch);
#if !defined(ISP_DEVICE_BOOT)
unsigned char Ra6m3BoardLogGet(unsigned char *byte);
unsigned char Ra6m3BoardLogIdle(void);
unsigned char Ra6m3BoardLogTxIdle(void);
void Ra6m3BoardSoftwareReset(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
