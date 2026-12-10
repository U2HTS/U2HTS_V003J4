#include "u2hts_v003j4.h"
int main() {
  SystemInit();
  Delay_Ms(1);  // Ensures USB re-enumeration after bootloader or reset; Spec
                // demand >2.5µs ( TDDIS )

  u2hts_pins_init();
  const u2hts_config cfg = {
      .controller = "auto",
      .polling_mode = true,
  };
  U2HTS_ERROR_CODES ret = u2hts_init(&cfg);
  if (ret) {
    u2hts_v003j4_usb_init_hid_reboot_dl_interface(ret);
    while (1);
  }
  while (1) u2hts_task();
}
