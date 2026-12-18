/*
 * Custom CHUNITHM Controller code by Kaan Akan (ka563) and Audrey Cheng (ac3269)
 * Starter code based on VGA animation code from Hunter Adams (vha3@cornell.edu)
 * 
 * Core 0 runs the main polling loop:
 * - if IRQ line pulled low, read MPR121 module for touch status register
 * - get GPIO snapshot of IR receiver
 * - construct snapshot of controller state
 * - if status changed and TinyUSB is ready, place new report in buffer
 * 
 * Core 1 handles the VGA screen and debug prints over UART.
 *
 * HARDWARE CONNECTIONS
 *  - USB (micro-USB) ---> PC (HID keyboard; also powers the board)
 *  - GPIO 0  (UART0 TX) ---> Debug Probe RX (printf debug)
 *  - GPIO 1  (UART0 RX) <--- Debug Probe TX
 *
 *  Capacitive touch: 3x MPR121 on I2C1
 *  - GPIO 14 (I2C1 SDA) <--> SDA on all three MPR121s
 *  - GPIO 15 (I2C1 SCL) ---> SCL on all three MPR121s
 *  - GPIO 8  <--- MPR121 #0 IRQ (addr 0x5A, ELE0-11  -> electrodes 0-11)
 *  - GPIO 9  <--- MPR121 #1 IRQ (addr 0x5B, ELE0-11  -> electrodes 12-23)
 *  - GPIO 10 <--- MPR121 #2 IRQ (addr 0x5C, ELE0-7   -> electrodes 24-31)
 *  - MPR121 ADDR pins: #0 -> GND, #1 -> 3.3V, #2 -> SDA 
 *  - MPR121 VCC ---> 3.3V (Pico 3V3 OUT), GND ---> RP2350 GND 
 *  - MPR121 electrodes ---> touch pads (mapping in electrode_to_key[])
 *
 *  IR air sensors (break-beam receivers)
 *  - GPIO 2 <--- IR receiver 0 (lowest beam)
 *  - GPIO 3 <--- IR receiver 1
 *  - GPIO 4 <--- IR receiver 2
 *  - GPIO 5 <--- IR receiver 3 (highest beam)
 *  - IR emitters/receivers VCC ---> RP2350 VCC, GND ---> RP2350 GND
 *
 *  VGA
 *  - GPIO 16 ---> VGA Hsync
 *  - GPIO 17 ---> VGA Vsync
 *  - GPIO 18 ---> 470 ohm resistor ---> VGA green low bit
 *  - GPIO 19 ---> 330 ohm resistor ---> VGA green high bit
 *  - GPIO 20 ---> 330 ohm resistor ---> VGA blue
 *  - GPIO 21 ---> 330 ohm resistor ---> VGA red
 *  - RP2350 GND ---> VGA GND
 *
 */

#include "VGA/vga16_graphics_v3.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "pico/stdlib.h"
// uncomment if using usb for print
//#include "pico/stdio_usb.h"
#include "pico/divider.h"
#include "pico/multicore.h"
#include "pico/sync.h"

#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/spi.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/i2c.h"
#include "hardware/irq.h"
#include "mpr121.h"
#include "pt_cornell_rp2040_v1_4.h"
#include "hardware/vreg.h"
#include "tusb.h"

#define CENTER_HORIZONTAL_OFFSET 320

#define GRID_START_X 70
#define GRID_START_Y 140

#define BAR_START_X  580
#define BAR_START_Y  60

#define IR_FIRST_PIN        2
#define IR_COUNT            4

char color = WHITE;

// Bitmask of touched electrodes (bit n = electrode n)
volatile uint32_t touched = 0;
// Bitmask of IR receivers
volatile uint8_t air = 0;
// State of controller in game input order: back keys 0-15, front keys 16-31, air sensors 32-37
volatile uint64_t snapshot = 0;

static const uint8_t electrode_to_key[32] = {
  //  e0   e1   e2   e3   e4   e5   e6   e7   e8   e9  e10  e11
      25,  24,  29,  26,  31,  28,  30,  27,   7,  22,  1,  21,   // chip 0 (0x5A)
       5,  16,  17,  19,  20,  18,   4,   0,  23,   2,  3,   6,   // chip 1 (0x5B)
      14,  11,  15,   9,  13,  12,   8,   10                      // chip 2 (0x5C), e0-e7
};

// snapshot bit -> HID key code (UMIGURI default map)
static const uint8_t keymap[38] = {
  0x1E,0x14,0x1F,0x1A,0x20,0x08,0x21,0x15,0x22,0x17,0x23,0x1C,0x24,0x18,0x25,0x0C, // back : 1 Q 2 W 3 E 4 R 5 T 6 Y 7 U 8 I
  0x04,0x1D,0x16,0x1B,0x07,0x06,0x09,0x19,0x0A,0x05,0x0B,0x11,0x0D,0x10,0x0E,0x26, // front: A Z S X D C F V G B H N J M K 9
  0x27,0x12,0x0F,0x13,0x36,0x37                                                    // air  : 0 O L P , .
};

/*
 * Converts 36-bit snapshot bitmask to USB report 
 * USB Report: bitmask of 52 keys covered from 'a' - '.'; 0 for not pressed 1 for pressed
 */
static void build_report(uint8_t report[7], uint64_t s) {
  memset(report, 0, 7);
  for (int bit = 0; bit < 38; bit++) {
    if (s & (1ULL << bit)) {
      // key code -> bit position
      uint8_t pos = keymap[bit] - 0x04;
      report[pos / 8] |= (uint8_t)(1u << (pos % 8));
    }
  }
}

static PT_THREAD (protothread_draw(struct pt *pt))
{
    PT_BEGIN(pt);

    while(1) {
      // Wait for the VGA buffer swap before drawing the next frame
      PT_YIELD_UNTIL(pt, draw_start_signal());

      clearRegion(0, 480, BLACK);

      //get current snapshot of all sensors
      uint64_t s     = snapshot;
      uint32_t now_t = (uint32_t)s;           // cells 0-31
      uint8_t  now_a = (uint8_t)(s >> 32);    // air bits

      for (int i = 0; i < 16; i++) {
        if (now_t & (1u << i))
          fillRect(GRID_START_X + i * 30 + 1, GRID_START_Y + 1,       28, 98, GREEN);
        if (now_t & (1u << (i + 16)))
          fillRect(GRID_START_X + i * 30 + 1, GRID_START_Y + 100 + 1, 28, 98, GREEN);
      }

      for (int i = 0; i < 16; i++) {
        char top_bar_text    [100];
        char bottom_bar_text [100];

        snprintf(top_bar_text,    sizeof(top_bar_text),    "%d", (i));
        snprintf(bottom_bar_text, sizeof(bottom_bar_text), "%d", (i) + 16);

        // Adjust center location depending on whether the number is single or double digit
        if ((i) < 10) {
          drawTextTiny8((GRID_START_X + 15) + i * 30, GRID_START_Y - 10, top_bar_text, WHITE, BLACK);
        }
        else {
          drawTextTiny8((GRID_START_X + 7) + i * 30, GRID_START_Y - 10, top_bar_text, WHITE, BLACK);
        }

        drawTextTiny8((GRID_START_X + 8) + i * 30, GRID_START_Y + 203, bottom_bar_text, WHITE, BLACK);

        drawRect(GRID_START_X + i * 30, GRID_START_Y,       30, 100, WHITE);
        drawRect(GRID_START_X + i * 30, GRID_START_Y + 100, 30, 100, WHITE);
      }

      // Height bar display section
      for (int i = 0; i < 6; i++) {
        drawRect(BAR_START_X, BAR_START_Y + i * 60, 30, 60, WHITE);
      }
      
      for (int i = 0; i < IR_COUNT; i++) {
        if (now_a & (1u << i))
          fillRect(BAR_START_X + 1, BAR_START_Y + (5 - i) * 60 + 1, 28, 58, GREEN);
      }

      char height_bar_text [100] = "Height Bar";
      drawTextTiny8(BAR_START_X - 25, 425, height_bar_text, WHITE, BLACK);

    }
  PT_END(pt);
}

// Debug print: print each electrode touch/release to serial
static PT_THREAD (protothread_touch_debug(struct pt *pt))
{
    PT_BEGIN(pt);
    static uint32_t prev = 0;
    static int ticks = 0;

    while(1) {
      uint32_t now = touched; //get current snapshot of touch sensors

      // Heartbeat once per second 
      if (++ticks >= 100) {
        ticks = 0;
        printf("alive: touched=0x%08lx irq0=%d irq1=%d irq2=%d\n", (unsigned long)now,
               gpio_get(MPR121_IRQ0_PIN), gpio_get(MPR121_IRQ1_PIN), gpio_get(MPR121_IRQ2_PIN));
      }
      uint32_t changed = now ^ prev;

      // Electrodes 0-11 are sensor 0, 12-23 are sensor 1, 24-31 are sensor 2 (ELE0-7)
      for (int i = 0; i < 32; i++) {
        if (changed & (1u << i)) {
          printf("Electrode %d %s\n", i, (now & (1u << i)) ? "touched" : "released");
        }
      }
      prev = now;

      PT_YIELD_usec(10000);   // poll every 10 ms
    }
  PT_END(pt);
}

// Core 1 entry
void core1_main(void) {
    pt_add_thread(protothread_draw);
    pt_add_thread(protothread_touch_debug);   // TEMPORARY DEBUG
    pt_schedule_start;                        // core 1's scheduler
}

int main(){

  stdio_init_all();

  // Give the host up to 3 s to open the USB serial port so boot messages aren't lost
  // Uncomment if not using pico debugger
  /*absolute_time_t usb_deadline = make_timeout_time_ms(3000);
  while (!stdio_usb_connected() && absolute_time_diff_us(get_absolute_time(), usb_deadline) > 0) {
    sleep_ms(10);
  }*/
  printf("\n=== Lab 4 boot ===\n");

  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, false);

  initVGA();

  ////////////////////////////////////////////////////////////////////////
  ///////////////////////// I2C CONFIGURATION ////////////////////////////
  i2c_init(MPR121_I2C_CHAN, MPR121_BAUD_RATE);
  gpio_set_function(MPR121_SDA_PIN, GPIO_FUNC_I2C);
  gpio_set_function(MPR121_SCL_PIN, GPIO_FUNC_I2C);

  // Check each MPR121 answers on the bus, then configure it
  const uint8_t mpr121_addrs[3] = {MPR121_ADDRESS0, MPR121_ADDRESS1, MPR121_ADDRESS2};
  for (int s = 0; s < 3; s++) {
    uint8_t probe;
    int probe_result = i2c_read_timeout_us(MPR121_I2C_CHAN, mpr121_addrs[s], &probe, 1, false, 1000);
    if (probe_result < 0) {
      printf("MPR121 NOT found at 0x%02x (err %d)\n",
             mpr121_addrs[s], probe_result, MPR121_SDA_PIN, MPR121_SCL_PIN);
    } else {
      printf("MPR121 found at 0x%02x\n", mpr121_addrs[s]);
    }
    // MPR121 config 
    mpr121_reset(mpr121_addrs[s]);
  }

  // Initial read of all sensors (also clears any pending IRQs)
  touched = mpr121_read_touched(MPR121_ADDRESS0) |
            ((uint32_t)mpr121_read_touched(MPR121_ADDRESS1) << 12) |
            ((uint32_t)mpr121_read_touched(MPR121_ADDRESS2) << 24);

  // MPR121 IRQ is open-drain active low, so pull up and read when low
  gpio_init(MPR121_IRQ0_PIN);
  gpio_set_dir(MPR121_IRQ0_PIN, GPIO_IN);
  gpio_pull_up(MPR121_IRQ0_PIN);
  gpio_init(MPR121_IRQ1_PIN);
  gpio_set_dir(MPR121_IRQ1_PIN, GPIO_IN);
  gpio_pull_up(MPR121_IRQ1_PIN);
  gpio_init(MPR121_IRQ2_PIN);
  gpio_set_dir(MPR121_IRQ2_PIN, GPIO_IN);
  gpio_pull_up(MPR121_IRQ2_PIN);

  for (int i = 0; i < IR_COUNT; i++) {
    gpio_init(IR_FIRST_PIN + i);
    gpio_set_dir(IR_FIRST_PIN + i, GPIO_IN);
    gpio_pull_up(IR_FIRST_PIN + i);
  }

  tusb_init();
  uint64_t last_sent = ~0ULL;   // forces one report on the first pass
  uint8_t  report[7];

  multicore_launch_core1(core1_main);

  while (1) {
    if (!gpio_get(MPR121_IRQ0_PIN))
        touched = (touched & 0xFFFFF000) | mpr121_read_touched(MPR121_ADDRESS0);
    if (!gpio_get(MPR121_IRQ1_PIN))
        touched = (touched & 0xFF000FFF) | ((uint32_t)mpr121_read_touched(MPR121_ADDRESS1) << 12);
    if (!gpio_get(MPR121_IRQ2_PIN))
        touched = (touched & 0x00FFFFFF) | ((uint32_t)mpr121_read_touched(MPR121_ADDRESS2) << 24);
    air = (uint8_t)(~(gpio_get_all() >> IR_FIRST_PIN)) & ((1u << IR_COUNT) - 1);

    uint32_t t = touched;
    uint64_t s = 0;
    for (int e = 0; e < 32; e++) {
      if (t & (1u << e)) {
        uint8_t key = electrode_to_key[e];
        s |= (1ULL << key); 
      }
    }
    s |= ((uint64_t)air) << 32;
    snapshot = s;

    tud_task();                                    // TinyUSB housekeeping func, must be called "often"
    if (s != last_sent && tud_hid_ready()) {       // changed, and mailbox free
      build_report(report, s);
      tud_hid_report(0, report, 7);
      last_sent = s;
    }
  }
}
