#include "hal_data.h"
#include "custom_func.h"

/* Keep the FSP-generated main/startup and hal_warmstart.c. Its POST_C hook
 * opens IOPORT before this foreground entry. No debugger connection is needed.
 */
void hal_entry(void)
{
    hardware_init();
    for (;;)
    {
        loop();
        __WFI();
    }
}
