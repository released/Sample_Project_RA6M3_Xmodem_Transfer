/* Shared RA6M3 App image contract. No FSP, register or Flash-write dependency. */
#ifndef RA6M3_IMAGE_CONTRACT_H
#define RA6M3_IMAGE_CONTRACT_H

/***********************************************************************************************************************
 * INCLUDES
 **********************************************************************************************************************/
#include "ra6m3_image_layout.h"

/***********************************************************************************************************************
 * DECLARATIONS
 **********************************************************************************************************************/
typedef enum
{
    RA6M3_VECTORS_OK = 0,
    RA6M3_VECTORS_BAD_SIZE,
    RA6M3_VECTORS_BAD_DESCRIPTOR,
    RA6M3_VECTORS_BAD_PADDING,
    RA6M3_VECTORS_BAD_STACK,
    RA6M3_VECTORS_BAD_ENTRY,
    RA6M3_VECTORS_BAD_CORE,
    RA6M3_VECTORS_BAD_IRQ,
    RA6M3_VECTORS_BAD_PREFIX
} Ra6m3VectorResult;

/***********************************************************************************************************************
 * FUNCTIONS
 **********************************************************************************************************************/
static unsigned long Ra6m3ImageRead32(const unsigned char *bytes)
{
    return (unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) |
           ((unsigned long)bytes[2] << 16) | ((unsigned long)bytes[3] << 24);
}

static unsigned char Ra6m3ImagePaddingValid(const unsigned char *image,
                                           unsigned short first, unsigned short end)
{
    unsigned short at;
    for (at = first; at < end; ++at)
    {
        if (image[at] != 0xFFU)
        {
            return 0U;
        }
    }
    return 1U;
}

static unsigned char Ra6m3ImageHandlerValid(const unsigned char *image,
                                           unsigned long size, unsigned long handler)
{
    unsigned long address;
    unsigned long offset;
    address = handler & ~1UL;
    if (!(handler & 1UL) || address < RA6M3_IMAGE_APP_START + RA6M3_IMAGE_CODE_OFFSET)
    {
        return 0U;
    }
    offset = address - RA6M3_IMAGE_APP_START;
    if (offset > size - 6UL)
    {
        return 0U;
    }
    /* A vector into erased padding is not an executable Thumb entry. */
    return (unsigned char)(image[offset] != 0xFFU || image[offset + 1UL] != 0xFFU);
}

/* Validate a complete, bounded BIN or the same byte range in readable Code Flash.
 * Metadata, the full-image CRC, Flash access mode and the caller's actual buffer
 * extent remain separate gates. This function never changes device state.
 */
static Ra6m3VectorResult Ra6m3VectorsValidate(const unsigned char *image, unsigned long size)
{
    const unsigned char *descriptor;
    const unsigned char *vectors;
    unsigned long stack;
    unsigned long handler;
    unsigned short index;

    if (image == 0 || size < RA6M3_IMAGE_MINIMUM_SIZE ||
        size > RA6M3_IMAGE_APP_CAPACITY || (size & 3UL))
    {
        return RA6M3_VECTORS_BAD_SIZE;
    }
    descriptor = image + RA6M3_IMAGE_DESCRIPTOR_OFFSET;
    if (Ra6m3ImageRead32(descriptor) != RA6M3_IMAGE_IRQ_ABI ||
        Ra6m3ImageRead32(descriptor + 4U) != RA6M3_IMAGE_VECTOR_OFFSET ||
        Ra6m3ImageRead32(descriptor + 8U) != RA6M3_IMAGE_VECTOR_COUNT ||
        Ra6m3ImageRead32(descriptor + 12U) != RA6M3_IMAGE_CODE_OFFSET ||
        Ra6m3ImageRead32(descriptor + 16U) != RA6M3_IMAGE_RAM_START ||
        Ra6m3ImageRead32(descriptor + 20U) != RA6M3_IMAGE_STACK_END ||
        Ra6m3ImageRead32(descriptor + 24U) != 0UL ||
        Ra6m3ImageRead32(descriptor + 28U) != 0UL)
    {
        return RA6M3_VECTORS_BAD_DESCRIPTOR;
    }
    if (!Ra6m3ImagePaddingValid(image, 8U, RA6M3_IMAGE_METADATA_OFFSET) ||
        !Ra6m3ImagePaddingValid(image,
                               RA6M3_IMAGE_DESCRIPTOR_OFFSET + 4U * RA6M3_IMAGE_DESCRIPTOR_WORDS,
                               RA6M3_IMAGE_VECTOR_OFFSET) ||
        !Ra6m3ImagePaddingValid(image,
                               RA6M3_IMAGE_VECTOR_OFFSET + 4U * RA6M3_IMAGE_VECTOR_COUNT,
                               RA6M3_IMAGE_CODE_OFFSET))
    {
        return RA6M3_VECTORS_BAD_PADDING;
    }
    vectors = image + RA6M3_IMAGE_VECTOR_OFFSET;
    stack = Ra6m3ImageRead32(vectors);
    if ((stack & 7UL) || stack <= RA6M3_IMAGE_RAM_START || stack > RA6M3_IMAGE_STACK_END)
    {
        return RA6M3_VECTORS_BAD_STACK;
    }
    handler = Ra6m3ImageRead32(vectors + 4U);
    if (!Ra6m3ImageHandlerValid(image, size, handler))
    {
        return RA6M3_VECTORS_BAD_ENTRY;
    }
    if (Ra6m3ImageRead32(image) != stack || Ra6m3ImageRead32(image + 4U) != handler)
    {
        return RA6M3_VECTORS_BAD_PREFIX;
    }
    for (index = 2U; index < RA6M3_IMAGE_VECTOR_COUNT; ++index)
    {
        handler = Ra6m3ImageRead32(vectors + 4U * index);
        if (index == 8U || index == 9U || index == 10U || index == 13U)
        {
            if (handler != 0UL)
            {
                return RA6M3_VECTORS_BAD_CORE;
            }
        }
        else if (!handler)
        {
            /* Cortex-M4 slot 7 and unused ICU slots may be zero. FSP can also
             * populate slot 7 with its weak SecureFault handler on this core.
             */
            if (index < 16U && index != 7U)
            {
                return RA6M3_VECTORS_BAD_CORE;
            }
        }
        else if (!Ra6m3ImageHandlerValid(image, size, handler))
        {
            return (index < 16U) ? RA6M3_VECTORS_BAD_CORE : RA6M3_VECTORS_BAD_IRQ;
        }
    }
    return RA6M3_VECTORS_OK;
}

#endif
