#include "lib_i2c.h"
#include "rv003usb.h"
#include "u2hts_core.h"
#include "u2hts_v003j4.h"

#include "u2hts_hid_report_descriptor.h"

static const u2hts_hid_report* usb_tx_report = NULL;
static uint8_t usb_ctrl_buf[8] = {0};
static volatile bool transfer_done = false;
static volatile uint8_t tx_offset = 0;
static volatile uint8_t u2hts_error_code = 0;
static volatile uint8_t reboot_armed = 0;

i2c_device_t dev = {
    .clkr = 0,
    .type = I2C_ADDR_7BIT,
    .addr = 0x00,
    .regb = 1,
    .tout = 2000,
};

void u2hts_i2c_init(uint32_t speed_hz) {
  dev.clkr = speed_hz;
  i2c_init(&dev);
}

void u2hts_i2c_set_speed(uint32_t speed_hz) {
  dev.clkr = speed_hz;
  i2c_init(&dev);
}

bool u2hts_i2c_write(uint8_t slave_addr, void* buf, size_t len, bool stop) {
  dev.addr = slave_addr;
  return !i2c_write_raw(&dev, buf, len);
}

bool u2hts_i2c_read(uint8_t slave_addr, void* buf, size_t len) {
  dev.addr = slave_addr;
  return !i2c_read_raw(&dev, buf, len);
}

bool u2hts_i2c_detect_slave(uint8_t addr) { return !i2c_ping(addr); }

void u2hts_spi_init(u2hts_spi_config* config) {}
bool u2hts_spi_transfer(void* buf, size_t len) { return true; }

void u2hts_tpint_set_mode(bool mode, bool pull) {
  U2HTS_UNUSED(mode);
  U2HTS_UNUSED(pull);
}

void u2hts_tpint_set(bool value) { U2HTS_UNUSED(value); }
bool u2hts_tpint_get() { return true; }
void u2hts_int_set(bool enable) { UNUSED(enable); }
void u2hts_int_init(U2HTS_INT_FLAGS int_flag) { UNUSED(int_flag); }

void u2hts_tprst_set(bool value) { funDigitalWrite(PC4, value); }
void u2hts_delay_ms(uint32_t ms) { Delay_Ms(ms); }
void u2hts_delay_us(uint32_t us) { Delay_Us(us); }

void u2hts_usb_hid_report(const u2hts_hid_report* report) {
  transfer_done = true;
  usb_tx_report = report;
  tx_offset = 0;
  transfer_done = false;
}

void u2hts_usb_init() {
  u2hts_usb_serial_init();
  usb_setup();
}

void u2hts_v003j4_usb_init_hid_reboot_dl_interface(uint8_t error_code) {
  u2hts_error_code = error_code;
  u2hts_usb_init();
}

uint16_t u2hts_get_timestamp() { return SysTick->CNT & 0xFFFF; }

void usb_handle_hid_get_report_start(struct usb_endpoint* e, int reqLen,
                                     uint32_t lValueLSBIndexMSB) {
  switch (lValueLSBIndexMSB - 0x0300) {
    case U2HTS_HID_REPORT_TP_MAX_COUNT_ID:
      e->max_len = reqLen < 2 ? reqLen : 2;
      usb_ctrl_buf[0] = U2HTS_HID_REPORT_TP_MAX_COUNT_ID;
      usb_ctrl_buf[1] = u2hts_get_max_tps();
      transfer_done = true;
      break;

    case U2HTS_V003J4_REBOOT_REPORT_ID:
      e->max_len = reqLen < 2 ? reqLen : 2;
      usb_ctrl_buf[0] = U2HTS_V003J4_REBOOT_REPORT_ID;
      usb_ctrl_buf[1] = u2hts_error_code;
      break;

    default:
      e->max_len = 0;
      break;
  }
  e->opaque = usb_ctrl_buf;
}

void usb_handle_hid_set_report_start(struct usb_endpoint* e, int reqLen,
                                     uint32_t lValueLSBIndexMSB) {
  e->opaque = usb_ctrl_buf;
  e->max_len = reqLen;
  /* wValue = report type (MSB) | report ID (LSB) */
  reboot_armed = (lValueLSBIndexMSB & 0xFFFF) ==
                 ((0x03 << 8) | U2HTS_V003J4_REBOOT_REPORT_ID);
}

void usb_handle_user_data(struct usb_endpoint* e, int endp, uint8_t* data,
                          int len, struct rv003usb_internal* ist) {
  UNUSED(e);
  UNUSED(ist);
  if (endp != 0 || !reboot_armed) return;
  reboot_armed = 0;
  if (len < 2 || data[0] != U2HTS_V003J4_REBOOT_REPORT_ID ||
      data[1] != U2HTS_V003J4_REBOOT_VALUE)
    return;
  /* Ask the bootloader to stay in download mode on the next reset. */
  FLASH->BOOT_MODEKEYR = FLASH_KEY1;
  FLASH->BOOT_MODEKEYR = FLASH_KEY2;
  FLASH->STATR = FLASH_STATR_MODE;
  NVIC_SystemReset();
}

void usb_handle_user_in_request(struct usb_endpoint* e, uint8_t* scratchpad,
                                int endp, uint32_t sendtok,
                                struct rv003usb_internal* ist) {
  if (endp && !transfer_done) {
    int8_t remaining_bytes = sizeof(u2hts_hid_report) - tx_offset;
    if (remaining_bytes <= 0) {
      transfer_done = true;
      usb_send_empty(sendtok);
    } else {
      uint8_t chunk = remaining_bytes > 8 ? 8 : remaining_bytes;
      usb_send_data((const uint8_t*)usb_tx_report + tx_offset, chunk, 0,
                    sendtok);
      tx_offset += chunk;
    }
  } else
    usb_send_empty(sendtok);
}

void usb_handle_other_control_message(struct usb_endpoint* e, struct usb_urb* s,
                                      struct rv003usb_internal* ist) {
  // LogUEvent( SysTick->CNT, s->wRequestTypeLSBRequestMSB,
  // s->lValueLSBIndexMSB, s->wLength );
}

// true = okay false = busy
bool u2hts_get_usb_status() { return transfer_done; }