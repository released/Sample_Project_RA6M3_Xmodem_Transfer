/* Fixed byte layout shared by RA6M3 Boot, App, image packaging and the PC parser. */
#ifndef RA6M3_IMAGE_LAYOUT_H
#define RA6M3_IMAGE_LAYOUT_H

#include <limits.h>
typedef char Ra6m3ImageByteWidth[(CHAR_BIT == 8) ? 1 : -1];
typedef char Ra6m3ImageWordWidth[(sizeof(unsigned long) == 4U) ? 1 : -1];

/* R7FA6M3AH3CFC: 2 MiB Code Flash, 640 KiB SRAM and 96 ICU vector slots.
 * Boot occupies the eight 8-KiB blocks. ISP preserves the final 32-KiB block.
 * All addresses below belong to this image ABI, not to arbitrary RA devices.
 */
#define RA6M3_IMAGE_TARGET_ID              (0xA603U)
#define RA6M3_IMAGE_IRQ_ABI                (0x31563341UL) /* A3V1 */
#define RA6M3_IMAGE_APP_START              (0x00010000UL)
#define RA6M3_IMAGE_FLASH_SIZE             (0x00200000UL)
#define RA6M3_IMAGE_BOOT_SIZE              (0x00010000UL)
#define RA6M3_IMAGE_ERASE_SIZE             (0x00008000UL)
#define RA6M3_IMAGE_WRITE_SIZE             (128U)
#define RA6M3_IMAGE_RESERVED_START         (0x001F8000UL)
#define RA6M3_IMAGE_APP_CAPACITY           (RA6M3_IMAGE_RESERVED_START - RA6M3_IMAGE_APP_START)
#define RA6M3_IMAGE_METADATA_OFFSET        (0x100U)
#define RA6M3_IMAGE_METADATA_SIZE          (256U)
#define RA6M3_IMAGE_DESCRIPTOR_OFFSET      (0x200U)
#define RA6M3_IMAGE_DESCRIPTOR_WORDS       (8U)
#define RA6M3_IMAGE_VECTOR_OFFSET          (0x400U)
#define RA6M3_IMAGE_VECTOR_COUNT           (112U)
#define RA6M3_IMAGE_CODE_OFFSET            (0x600U)
#define RA6M3_IMAGE_MINIMUM_SIZE           (RA6M3_IMAGE_CODE_OFFSET + 8UL)
#define RA6M3_IMAGE_RAM_START              (0x1FFE0000UL)
#define RA6M3_IMAGE_RAM_END                (0x20080000UL)
#define RA6M3_IMAGE_HANDOFF_SIZE           (32U)
#define RA6M3_IMAGE_HANDOFF_ADDRESS        (RA6M3_IMAGE_RAM_END - RA6M3_IMAGE_HANDOFF_SIZE)
#define RA6M3_IMAGE_STACK_END              RA6M3_IMAGE_HANDOFF_ADDRESS

#endif
