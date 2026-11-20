/*
 * Starter code based on Hunter Adams (vha3@cornell.edu).
 * Lab completed by Kaan Akan (ka563) and Audrey Cheng (ac3269).
 *
 * HARDWARE CONNECTIONS
 *  - GPIO 16 ---> VGA Hsync
 *  - GPIO 17 ---> VGA Vsync
 *  - GPIO 18 ---> 470 ohm resistor ---> VGA green low bit
 *  - GPIO 19 ---> 330 ohm resistor ---> VGA green high bit
 *  - GPIO 20 ---> 330 ohm resistor ---> VGA blue
 *  - GPIO 21 ---> 330 ohm resistor ---> VGA red
 *  - RP2040 GND ---> VGA GND
 *
 */

#include "VGA/vga16_graphics_v3.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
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

#define CENTER_HORIZONTAL_OFFSET 320

#define GRID_START_X 70
#define GRID_START_Y 140

#define BAR_START_X  580
#define BAR_START_Y  60

char color = WHITE;

// Bitmask of touched electrodes (bit n = electrode n), updated by the ISR
volatile uint32_t touched = 0;

// Interrupt service routine -- MPR121 pulls its IRQ pin low when touch status changes
void mpr121_irq_callback(uint gpio, uint32_t events) {
    uint32_t temp;
    if(gpio == MPR121_IRQ0_PIN) {
        temp = mpr121_read_touched(MPR121_ADDRESS0);
        touched = (touched & 0xFFFFF000) | (temp);
    }else if(gpio == MPR121_IRQ1_PIN) {
        temp = mpr121_read_touched(MPR121_ADDRESS1);
        touched = (touched & 0xFF000FFF) | (temp << 12);
    }else if(gpio == MPR121_IRQ2_PIN) {
        temp = mpr121_read_touched(MPR121_ADDRESS2);
        touched = (touched & 0x00FFFFFF) | (temp << 24);
    }
}

static PT_THREAD (protothread_draw(struct pt *pt))
{
    PT_BEGIN(pt);

    while(1) {
      // Wait for the VGA buffer swap before drawing the next frame
      PT_YIELD_UNTIL(pt, draw_start_signal());

      clearRegion(0, 480, BLACK);

      for (int i = 0; i < 16; i++) {
        char top_bar_text    [100];
        char bottom_bar_text [100];

        snprintf(top_bar_text,    sizeof(top_bar_text),    "%d", (i + 1));
        snprintf(bottom_bar_text, sizeof(bottom_bar_text), "%d", (i + 1) + 16);

        // Adjust center location depending on whether the number is single or double digit
        if ((i + 1) < 10) {
          drawTextTiny8((GRID_START_X + 15) + i * 30, GRID_START_Y - 10, top_bar_text, WHITE, BLACK);
        }
        else {
          drawTextTiny8((GRID_START_X + 7) + i * 30, GRID_START_Y - 10, top_bar_text, WHITE, BLACK);
        }

        drawTextTiny8((GRID_START_X + 8) + i * 30, GRID_START_Y + 203, bottom_bar_text, WHITE, BLACK);

        drawRect(GRID_START_X + i * 30, GRID_START_Y,       30, 100, WHITE);
        drawRect(GRID_START_X + i * 30, GRID_START_Y + 100, 30, 100, WHITE);
      }

      for (int i = 0; i < 16; i++) {

        // Grid display section

        char top_bar_text    [100];
        char bottom_bar_text [100];

        snprintf(top_bar_text,    sizeof(top_bar_text),    "%d", (i + 1));
        snprintf(bottom_bar_text, sizeof(bottom_bar_text), "%d", (i + 1) + 16);

        // Adjust center location depending on whether the number is single or double digit
        if ((i + 1) < 10) {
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

      char height_bar_text [100] = "Height Bar";
      drawTextTiny8(BAR_START_X - 25, 425, height_bar_text, WHITE, BLACK);

    }
  PT_END(pt);
}

// TEMPORARY DEBUG: print each electrode touch/release to serial.
// Printing lives in a thread (not the ISR) so the ISR stays fast.
static PT_THREAD (protothread_touch_debug(struct pt *pt))
{
    PT_BEGIN(pt);
    static uint32_t prev = 0;
    static int ticks = 0;

    while(1) {
      // If an IRQ line is stuck low, we missed the falling edge (e.g. it went
      // low before the interrupt was enabled) and no new edge will ever come.
      // Read the status here to release the line. Disable ALL IRQs so another
      // sensor's ISR can't start an I2C transfer in the middle of ours.
      if (!gpio_get(MPR121_IRQ0_PIN) || !gpio_get(MPR121_IRQ1_PIN) || !gpio_get(MPR121_IRQ2_PIN)) {
        gpio_set_irq_enabled(MPR121_IRQ0_PIN, GPIO_IRQ_EDGE_FALL, false);
        gpio_set_irq_enabled(MPR121_IRQ1_PIN, GPIO_IRQ_EDGE_FALL, false);
        gpio_set_irq_enabled(MPR121_IRQ2_PIN, GPIO_IRQ_EDGE_FALL, false);
        touched = mpr121_read_touched(MPR121_ADDRESS0) |
                  ((uint32_t)mpr121_read_touched(MPR121_ADDRESS1) << 12) |
                  ((uint32_t)mpr121_read_touched(MPR121_ADDRESS2) << 24);
        gpio_set_irq_enabled(MPR121_IRQ0_PIN, GPIO_IRQ_EDGE_FALL, true);
        gpio_set_irq_enabled(MPR121_IRQ1_PIN, GPIO_IRQ_EDGE_FALL, true);
        gpio_set_irq_enabled(MPR121_IRQ2_PIN, GPIO_IRQ_EDGE_FALL, true);
      }

      uint32_t now = touched;

      // Heartbeat once per second so we know the thread and USB are alive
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

int main(){

  stdio_init_all() ;

  // Give the host up to 3 s to open the USB serial port so boot messages aren't lost
  absolute_time_t usb_deadline = make_timeout_time_ms(3000);
  while (!stdio_usb_connected() && absolute_time_diff_us(get_absolute_time(), usb_deadline) > 0) {
    sleep_ms(10);
  }
  printf("\n=== Lab 4 boot ===\n");

  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, false);

  initVGA() ;

  ////////////////////////////////////////////////////////////////////////
  ///////////////////////// I2C CONFIGURATION ////////////////////////////
  i2c_init(MPR121_I2C_CHAN, MPR121_BAUD_RATE) ;
  gpio_set_function(MPR121_SDA_PIN, GPIO_FUNC_I2C) ;
  gpio_set_function(MPR121_SCL_PIN, GPIO_FUNC_I2C) ;

  // Check each MPR121 answers on the bus, then configure it
  const uint8_t mpr121_addrs[3] = {MPR121_ADDRESS0, MPR121_ADDRESS1, MPR121_ADDRESS2};
  for (int s = 0; s < 3; s++) {
    uint8_t probe;
    int probe_result = i2c_read_timeout_us(MPR121_I2C_CHAN, mpr121_addrs[s], &probe, 1, false, 1000);
    if (probe_result < 0) {
      printf("MPR121 NOT found at 0x%02x (err %d) -- check SDA=%d SCL=%d, ADDR pin, power, pull-ups\n",
             mpr121_addrs[s], probe_result, MPR121_SDA_PIN, MPR121_SCL_PIN);
    } else {
      printf("MPR121 found at 0x%02x\n", mpr121_addrs[s]);
    }
    mpr121_reset(mpr121_addrs[s]);
  }

  // Initial read of all sensors (also clears any pending IRQs)
  touched = mpr121_read_touched(MPR121_ADDRESS0) |
            ((uint32_t)mpr121_read_touched(MPR121_ADDRESS1) << 12) |
            ((uint32_t)mpr121_read_touched(MPR121_ADDRESS2) << 24);

  // MPR121 IRQ is open-drain active low, so pull up and trigger on falling edge
  gpio_init(MPR121_IRQ0_PIN) ;
  gpio_set_dir(MPR121_IRQ0_PIN, GPIO_IN) ;
  gpio_pull_up(MPR121_IRQ0_PIN) ;
  gpio_set_irq_enabled_with_callback(MPR121_IRQ0_PIN, GPIO_IRQ_EDGE_FALL, true, mpr121_irq_callback);
  gpio_init(MPR121_IRQ1_PIN) ;
  gpio_set_dir(MPR121_IRQ1_PIN, GPIO_IN) ;
  gpio_pull_up(MPR121_IRQ1_PIN) ;
  gpio_set_irq_enabled(MPR121_IRQ1_PIN, GPIO_IRQ_EDGE_FALL, true);
  gpio_init(MPR121_IRQ2_PIN) ;
  gpio_set_dir(MPR121_IRQ2_PIN, GPIO_IN) ;
  gpio_pull_up(MPR121_IRQ2_PIN) ;
  gpio_set_irq_enabled(MPR121_IRQ2_PIN, GPIO_IRQ_EDGE_FALL, true);

  pt_add_thread(protothread_draw);
  pt_add_thread(protothread_touch_debug);   // TEMPORARY DEBUG

  pt_schedule_start ;
}
