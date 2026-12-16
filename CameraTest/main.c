// this code will just display the data from the camera into a screen
#include <stdio.h>
#include <stdlib.h>

#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/pwm.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "OV7670.pio.h"

// SCCB pints
#define I2C_PORT i2c0
#define SIO_C 1
#define SIO_D 0

#define XCLK 2 // pin 3 is Xclk

#define OV_PIO_NUM pio0

#define SCK 10
#define MOSI 11
#define MISO 12
#define CS 13
#define DC 14
#define RESET 15

#define SPI_PORT spi1


// global vars

// pio
uint baseInPin = 3;// set GPIO3 as the base pin for PIO
uint hrefPin = 8;// set pin 8 as Href pin
uint offset;

PIO pio = OV_PIO_NUM;
uint sm = 0;

// camera-display
uint8_t Frame[320*480] = {0};// initialize the red frame (640x480 pixels but 2 pixels per byte)

/* Wiring
GPIO 0 => I2C0 SIO D
GPIO 1 => I2C0 SIO C

GPIO 2 => XCLK (12MHz clock for OV7670)

GPIO 3 => OV7670 Red Data
GPIO 4 => OV7670 Red Data
GPIO 5 => OV7670 Red Data
GPIO 6 => OV7670 Red Data

GPIO 7 => OV7670 PCLK (camera output clock)
GPIO 8 => OV7670 HREF
GPIO 9 => OV7670 VSYNC

GPIO 10 => ST7789V SPI1 SCK
GPIO 11 => ST7789V SPI1 MOSI
GPIO 12 => ST7789V SPI1 MISO
GPIO 13 => ST7789V CS (active low)
GPIO 14 => ST7789V DC (HIGH data, LOW command)
GPIO 15 => ST7789V RESET (active low)
*/

/* Important notes
Data arrives from ov7670 in 480 rows, each 640px long
Frame stores 2 pixels in one byte so instead of 640 bytes wide, its 320


*/


void sendCameraData(uint8_t reg, uint8_t val) {
    uint8_t data [2] = {reg,val};
    i2c_write_blocking(I2C_PORT,0x21, data, 2, false);
}

void setupOV() {
    // setup the ov7670 camera

    // OV7670 setup
    i2c_init(I2C_PORT, 120 * 1000 );// initialize i2c0 at 100khz baudrate
    gpio_set_function(SIO_C, GPIO_FUNC_I2C);
    gpio_set_function(SIO_D, GPIO_FUNC_I2C);
    gpio_pull_up(SIO_C);
    gpio_pull_up(SIO_D);

    gpio_set_function(XCLK, GPIO_FUNC_PWM);
    uint slice_num = pwm_gpio_to_slice_num(XCLK);
    pwm_set_clkdiv(slice_num, 1.0f);// get pwm freq of 12Mhz (above min 10MHz for ov7670)
    pwm_set_wrap(slice_num, 9);
    pwm_set_chan_level(slice_num, pwm_gpio_to_channel(XCLK), 5);
    pwm_set_enabled(slice_num, true);

    // setup ov7670 registers via sccb
    sendCameraData(0x12, 0x04);// set RGB mode
    sendCameraData(0x40, 0xc0);// disable RGB 565 anad 555
    sendCameraData(0x8c, 0x02);// enable RGB 444 and get RGBx as input
    sendCameraData(0x11, 0x0f);// set clock divider to 1/16

    // set camera in manual ISO and Exposure
    sendCameraData(0x13, 0x02);// set manual gain and exposure but AWB

    sendCameraData(0x0, 0x0f);// set gain to 16;
    sendCameraData(0x07, 0xf);// set upper exposure values to 0
    sendCameraData(0x04, 0x3);// set lowest 2 exposure values as 3

}

void setupPIO() {
    // setup the PIO
    offset = pio_add_program(pio, &ov7670_program);

    ov7670_program_init(pio, sm, offset, baseInPin, hrefPin);// setup the PIO
}

void sendDisplayCommand(uint8_t command) {
    gpio_put(CS, 0);// set CS pin low to select display
    gpio_put(DC, 0);// tell the display its a command that is gonna be sent

    // send the command
    spi_write_blocking(SPI_PORT, &command,1);// write the command through spi

    gpio_put(CS, 1);// pull CS high to finish transmission
}

void sendDisplayCommandData(uint8_t command, uint8_t *data, uint len) {
    gpio_put(CS, 0);// set CS pin low to select display
    gpio_put(DC, 0);// tell the display its a command that is gonna be sent

    // send the command
    spi_write_blocking(SPI_PORT, &command,1);// write the command through spi
    gpio_put(DC, 1);// tell display data is comming now

    // send data
    spi_write_blocking(SPI_PORT, data, len);

    gpio_put(CS, 1);// pull CS high to finish transmission
}

void sendDisplayData(uint8_t *data, uint len){
    gpio_put(CS, 0);// set CS pin low to select display
    gpio_put(DC, 1);// tell the display its data

    // send the frame
    spi_write_blocking(SPI_PORT, data,len);// write the data through spi

    gpio_put(CS, 1);// pull CS high to finish transmission
}

void setupDISP() {
    // init the spi
    spi_init(SPI_PORT, 1 * 1000 * 1000);// get the spi at 1MHZ

    //define the pins
    gpio_set_function(SCK, GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_set_function(MISO, GPIO_FUNC_SPI);

    gpio_init(CS);
    gpio_set_dir(CS, GPIO_OUT);
    gpio_put(CS,1);// pull high

    gpio_init(DC);
    gpio_set_dir(DC, GPIO_OUT);

    gpio_init(RESET);
    gpio_set_dir(RESET, GPIO_OUT);

    // init the display
    uint8_t SWRESET = 0x01;// software reset
    uint8_t SLPOUT = 0x11;// sleep exit
    uint8_t COLMOD = 0x3A;// color mode setting
    uint8_t MADCTL = 0x36;// control writing directions

    uint8_t RGB = 0x55;// set the color mode to RGB565
    uint8_t MADCTLVAL = 0x20;// set MV high to adress the 320px long part first

    uint8_t DISPON = 0x29;

    // reset
    gpio_put(RESET, 1);// pull high to normal value
    sleep_ms(200);

    gpio_put(RESET, 0);// pull low to reset
    sleep_ms(200);

    gpio_put(RESET, 1);// pull high to normal value
    sleep_ms(200);

    // software reset
    sendDisplayCommand(SWRESET);
    sleep_ms(200);
    
    // take out of sleep
    sendDisplayCommand(SLPOUT);
    sleep_ms(200);

    // setup colour mode
    sendDisplayCommandData(COLMOD, &RGB, 1);
    sleep_ms(200);

    //set memory adressing mode
    sendDisplayCommandData(MADCTL, &MADCTLVAL, 1);
    sleep_ms(200);

    // turn display on
    sendDisplayCommand(DISPON);
    sleep_ms(200);

}

void setUp () {
    set_sys_clock_khz(120000, true);//120 MHz
    stdio_init_all();

    setupOV();
    setupDISP();
    setupPIO();
}

void WriteFrame() {
    // set the memory adress sets (vertical and horizontal)
    uint8_t CASET = 0x2A; // column adress set command (0-319 normal operating mode) => 239 on MV high
    uint8_t RASET = 0x2B;// row adress set (0-239 normal operating mode) => 319 on MV high

    uint8_t RAMWR = 0x2C;// memory write command

    uint8_t CASETDATA[4] = {0x0,0x0,0x1, 0x3F};// send Xs = 0, XE = 319
    uint8_t RASETDATA[4] = {0x0,0x0,0x0, 0xEF};// send Ys = 0, YE = 239

    sendDisplayCommandData(CASET,CASETDATA,4);// set the x region
    sendDisplayCommandData(RASET,RASETDATA,4);// set the y region

    sendDisplayCommand(RAMWR);// start the frame write

    // send the data to the display
    for (int i = 0; i < 480; i += 2) {
        for (int pix = 0; pix < 320; pix++) {
            uint8_t data [2] = {
                Frame[i*320 + pix] & 0xF0,
                0x00
            };

            sendDisplayData(data, 2);// send this pixel over SPI
        }
    }

    // frame done
}
    
void GetFrame() {
    // get data from PIO and write it to the Frame

    // reset PIO to know initial state
    ov7670_program_init(pio, sm, offset, baseInPin, hrefPin);// setup the PIO
    pio_sm_set_enabled(pio,sm,true);// enable state machine

    // start reading the FIFO
    for (uint n=0; n<80*480; n++){
        uint FIFO = pio_sm_get_blocking(pio,sm);// read the fifo

        // load the pixels into the Frame
        Frame[n*4] = (uint8_t)(FIFO >> 24);
        Frame[n*4 + 1] = (uint8_t)(FIFO >> 16);
        Frame[n*4 + 2] = (uint8_t)(FIFO >> 8);
        Frame[n*4 + 3] = (uint8_t)(FIFO);
    }
}

int main() {
    sleep_ms(5000);
    printf("program loaded");

    setUp();

    printf("Setup done");

    while (true) {
        GetFrame();// get the pixels for the frame from the PIO
        WriteFrame();// write the pixels in the st3389V display
        
    }
}