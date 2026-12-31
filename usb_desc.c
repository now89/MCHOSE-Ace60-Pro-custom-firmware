#include <string.h>
#include "tusb.h"
static const tusb_desc_device_t dev = {
    .bLength = sizeof(dev), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD, .bMaxPacketSize0 = 64,
    .idVendor = 0xCAFE, .idProduct = 0x4002, .bcdDevice = 0x0001,   // test IDs, not for release
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 0, .bNumConfigurations = 1,
};
uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&dev; }
static const uint8_t hid_report[] = { TUD_HID_REPORT_DESC_KEYBOARD() };
uint8_t const *tud_hid_descriptor_report_cb(uint8_t i) { (void)i; return hid_report; }
#define LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_HID_DESC_LEN)
#define HID(iv) TUD_HID_DESCRIPTOR(2, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof(hid_report), 0x83, 8, iv)
static const uint8_t cfg_hs[] = { TUD_CONFIG_DESCRIPTOR(1, 3, 0, LEN, 0, 100),
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, 512), HID(1) };
static const uint8_t cfg_fs[] = { TUD_CONFIG_DESCRIPTOR(1, 3, 0, LEN, 0, 100),
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, 64), HID(1) };
uint8_t const *tud_descriptor_configuration_cb(uint8_t i) {
    (void)i; return tud_speed_get() == TUSB_SPEED_HIGH ? cfg_hs : cfg_fs;
}
uint8_t const *tud_descriptor_device_qualifier_cb(void) {
    static const tusb_desc_device_qualifier_t q = {
        sizeof(q), TUSB_DESC_DEVICE_QUALIFIER, 0x0200, TUSB_CLASS_MISC,
        MISC_SUBCLASS_COMMON, MISC_PROTOCOL_IAD, 64, 1, 0 };
    return (uint8_t const *)&q;
}
uint8_t const *tud_descriptor_other_speed_configuration_cb(uint8_t i) {
    static uint8_t buf[LEN];
    (void)i;
    memcpy(buf, tud_speed_get() == TUSB_SPEED_HIGH ? cfg_fs : cfg_hs, LEN);
    buf[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
    return buf;
}
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    static uint16_t out[32];
    static const char *const s[] = { "", "DIY", "Ace60 custom" };
    unsigned n = 0;
    (void)langid;
    if (index == 0) { out[1] = 0x0409; n = 1; }
    else { if (index > 2) return 0; for (; s[index][n]; n++) out[1 + n] = s[index][n]; }
    out[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return out;
}
