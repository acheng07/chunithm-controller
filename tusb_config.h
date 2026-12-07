#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_RHPORT0_MODE   OPT_MODE_DEVICE   // Pico is a device, not a host
#define CFG_TUD_ENDPOINT0_SIZE  64                // control mailbox size (standard)

#define CFG_TUD_HID             1                 // one HID interface (the keyboard)
#define CFG_TUD_CDC             0                 // no USB serial
#define CFG_TUD_MSC             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

#define CFG_TUD_HID_EP_BUFSIZE  16                // >= our 7-byte report

#endif