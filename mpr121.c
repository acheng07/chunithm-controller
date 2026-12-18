/**
 * MPR121 capacitive touch sensor driver
 */

#include "hardware/i2c.h"
#include "mpr121.h"

// Write one byte to one register (first byte register, second byte data)
static void mpr121_write_reg(uint8_t reg, uint8_t value, int addr) {
    uint8_t buf[] = {reg, value};
    i2c_write_blocking(MPR121_I2C_CHAN, addr, buf, 2, false);
}

void mpr121_reset(int addr) {
    // Soft reset
    mpr121_write_reg(MPR121_SOFT_RESET, 0x63, addr);

    // Enter stop mode as config registers can only be written while stopped
    mpr121_write_reg(MPR121_ECR, 0x00, addr);

    // Touch / release thresholds for all 12 electrodes
    for (int i = 0; i < 12; i++) {
        mpr121_write_reg(MPR121_TOUCH_THRESH_0 + 2*i,     MPR121_TOUCH_THRESHOLD, addr);
        mpr121_write_reg(MPR121_TOUCH_THRESH_0 + 2*i + 1, MPR121_RELEASE_THRESHOLD, addr);
    }

    // Baseline filtering (rising, falling, touched)
    mpr121_write_reg(0x2B, 0x01, addr);  // MHD rising
    mpr121_write_reg(0x2C, 0x01, addr);  // NHD rising
    mpr121_write_reg(0x2D, 0x0E, addr);  // NCL rising
    mpr121_write_reg(0x2E, 0x00, addr);  // FDL rising
    mpr121_write_reg(0x2F, 0x01, addr);  // MHD falling
    mpr121_write_reg(0x30, 0x05, addr);  // NHD falling
    mpr121_write_reg(0x31, 0x01, addr);  // NCL falling
    mpr121_write_reg(0x32, 0x00, addr);  // FDL falling
    mpr121_write_reg(0x33, 0x00, addr);  // NHD touched
    mpr121_write_reg(0x34, 0x00, addr);  // NCL touched
    mpr121_write_reg(0x35, 0x00, addr);  // FDL touched

    mpr121_write_reg(0x5B, 0x21, addr);  // Debounce active
    mpr121_write_reg(0x5C, 0x10, addr);  // 16 uA charge current
    mpr121_write_reg(0x5D, 0x20, addr);  // 0.5 us charge time, 1 ms sample period

    // Activate run mode after configure
    mpr121_write_reg(MPR121_ECR, 0x8C, addr);
}

uint16_t mpr121_read_touched(int addr) {
    // Same pattern as mpu6050_read_raw: send the register we want to read,
    // keep control of the bus (repeated start), then read. The register
    // auto-increments, so we get 0x00 then 0x01.
    // Reading the touch status registers also clears the MPR121's IRQ line.

    uint8_t buffer[2] = {0, 0};

    uint8_t val = MPR121_TOUCH_STATUS_L;
    i2c_write_timeout_us(MPR121_I2C_CHAN, addr, &val, 1, true, 250); // true to keep master control of bus
    i2c_read_timeout_us(MPR121_I2C_CHAN, addr, buffer, 2, false, 250); // false - finished with bus

    // Bit n = electrode n touched. Mask off the over-current flag (bit 15).
    return ((buffer[1] << 8) | buffer[0]) & 0x0FFF;
}
