/**
 * MPR121 capacitive touch sensor driver
 * Structure mirrors Hunter Adams' mpu6050.h from Lab 3.
 */

#include <stdint.h>

#define MPR121_ADDRESS   0x5A
#define MPR121_I2C_CHAN  i2c1
#define MPR121_SDA_PIN   14     // must be an i2c1 SDA pin (2, 6, 10, 14, 26)
#define MPR121_SCL_PIN   15     // must be an i2c1 SCL pin (3, 7, 11, 15, 27)
#define MPR121_IRQ_PIN   8     // MPR121 IRQ output (open-drain, active low)
#define MPR121_BAUD_RATE 400000

// MPR121 registers
#define MPR121_TOUCH_STATUS_L 0x00
#define MPR121_TOUCH_STATUS_H 0x01
#define MPR121_TOUCH_THRESH_0 0x41   // ELEn touch thresh = 0x41 + 2n, release = 0x42 + 2n
#define MPR121_ECR            0x5E   // Electrode configuration register
#define MPR121_SOFT_RESET     0x80

#define MPR121_TOUCH_THRESHOLD   12
#define MPR121_RELEASE_THRESHOLD 6

void mpr121_reset(void) ;
uint16_t mpr121_read_touched(void) ;
