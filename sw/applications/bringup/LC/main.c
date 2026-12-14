#include <stdint.h>
#include <stdlib.h>

#include "PWM_regs.h"
#include "core_v_mini_mcu.h"
#include "cheep.h"
#include "cheep_peripherals_regs.h"
#include "channel_multipath_regs.h"
#include "pgm_clock_divider_regs.h"
#include "pad_control_regs.h"
#include "SES_filter_regs.h"
#include "CIC_filter_regs.h"
#include "dlc_regs.h"
#include "LC_ctrl_regs.h"
#include "gpio.h"
#include "dma.h"
#include "csr.h"
#include "fast_intr_ctrl.h"
#include "iDAC_ctrl_regs.h"
#include "LNA_ctrl_regs.h"

#define DATA_LENGTH_N 100
#define DATA_LC_LENGTH_N 200
#define CHANNELS_N 5

typedef enum{
    source_None      = 0,
    source_DSM      = 1,
    source_VCO_P    = 2,
    source_VCO_N    = 4,
    source_PDVCO    = 6,
    source_LC       = 8,
}channel_soure_t;

typedef enum{
    dmux_PWM = 0,
    dmux_DSM = 1,
    dmux_VCO = 2,
    dmux_LC  = 3,
    dmux_BYTE = 4,
    dmux_OTHERS = 5,
    dmux_GPIO = 6,
} dmux_sel_t;

volatile int32_t transactions_intr_flag = 0;

static inline void set_register( peripheral, register_offset, value ){
    *(volatile int32_t *)(peripheral + register_offset) = value;
}

static inline int32_t get_register( peripheral, register_offset ){
    return *(volatile int32_t *)(peripheral + register_offset);
}

static inline void set_all_dmux(dmux_sel_t dmux_sel ){
    // Set the dMUX control to "manual"
    set_register(CHEEP_PERIPHERALS, CHEEP_PERIPHERALS_DMUX_CPU_SEL_REG_OFFSET, 1);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_0_REG_OFFSET, dmux_sel); // This will be communicated to the testbench
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_1_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_2_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_3_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_4_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_5_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_6_REG_OFFSET, dmux_sel);
    set_register(PAD_CONTROL_START_ADDRESS, PAD_CONTROL_PAD_MUX_DMUX_IO_7_REG_OFFSET, dmux_sel);
}

static inline void wait(){
    for (int i = 0 ; i < 1000 ; i++) { asm volatile ("nop"); }
}

static inline void wait_n(int32_t cycles){
    #pragma GCC unroll 4
    for (int i = 0 ; i < cycles ; i++) { asm volatile ("nop"); }
}

volatile uint32_t debug __attribute__((section(".debug_mem")));

void dma_intr_handler_trans_done(uint8_t channel){
    transactions_intr_flag ++;
}

#define CH 3
#if CH == 2
    #define CHANNEL CH_2
    #define CTRL CH_2_LC_CTRL
#elif CH == 3
    #define CHANNEL CH_3
    #define CTRL CH_3_LC_CTRL
#elif CH == 4
    #define CHANNEL CH_4
    #define CTRL CH_4_LC_CTRL
#else
    #error "No such LNA"
#endif


#define TEST_DISCHARGE 0

void main(){

   _writestr("starting LC bring-up (channel 3)\n");

   if( TEST_DISCHARGE ){
       _writestr("Set all dMUX to OTHER to test DISCHARGE\n");
       set_all_dmux(dmux_OTHERS);
    } else {
        _writestr("Set all dMUX to LC mode\n");
        set_all_dmux(dmux_LC);
   }

   // Enable the DUT
   _writestr("Enable the LC\n");
   set_register(CHANNEL,CHANNEL_MULTIPATH_LC_EN_REG_OFFSET, 1 );
    // Set the output buffer to not get data from any of the ADCs
    set_register(CHANNEL,CHANNEL_MULTIPATH_DATA_SOURCE_SEL_REG_OFFSET, source_None );

    _writestr("Testing LC configurations...\n");

    uint8_t width   = 0b1000;
    uint8_t dir     = 1;
    uint8_t cap     = 0b11;

    set_register( CTRL, LC_CTRL_LVL_WIDTH_SEL_REG_OFFSET, width);
    set_register( CTRL, LC_CTRL_DIR_WIDTH_SEL_REG_OFFSET, dir);
    set_register( CTRL, LC_CTRL_CAP_SEL_REG_OFFSET, cap);
    printf("Channel:%d\t width %d\tdir:%d\tcaps:%d\n", CH, width, dir, cap);

    // for(  uint8_t width = 0; width< 5; width++){
    //     for(  uint8_t dir = 0; dir< 5; dir++){
    //         for(  uint8_t cap = 0; cap<4; cap++){
    //             wait_n(2000000);
    //             printf("Trying: width %d\tdir:%d\tcaps:%d\n", width, dir, cap);
    //             set_register( CTRL, LC_CTRL_LVL_WIDTH_SEL_REG_OFFSET, width);
    //             set_register( CTRL, LC_CTRL_DIR_WIDTH_SEL_REG_OFFSET, dir);
    //             set_register( CTRL, LC_CTRL_CAP_SEL_REG_OFFSET, cap);
    //         }
    //     }
    // }



    _writestr("Done\n");
    while(1){
        _writestr(".");
        wait_n(500000);
    }

    _writestr("how the hell did i end up here?");
    return -1;
}