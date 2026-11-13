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
#include "pico/divider.h"
#include "pico/multicore.h"
#include "pico/sync.h"

#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/spi.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "pt_cornell_rp2040_v1_4.h"
#include "hardware/vreg.h"

#define CENTER_HORIZONTAL_OFFSET 320

#define GRID_START_X 70
#define GRID_START_Y 140

#define BAR_START_X  580
#define BAR_START_Y  60

char color = WHITE;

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

int main(){

  stdio_init_all() ;
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, false);

  initVGA() ;

  pt_add_thread(protothread_draw);

  pt_schedule_start ;
}
