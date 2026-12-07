#include <stdint.h>
#include <stdlib.h>

#include "PWM_regs.h"
#include "core_v_mini_mcu.h"
#include "cheep.h"
#include "cheep_peripherals_regs.h"
#include "channel_multipath_regs.h"
#include "pgm_clock_divider_regs.h"
#include "VCO_counter_regs.h"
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
    dmux_GPIO = 5,
} dmux_sel_t;

volatile int32_t transactions_intr_flag = 0;

static inline void set_register( peripheral, register_offset, value ){
    *(volatile int32_t *)(peripheral + register_offset) = value;
}

static inline int32_t get_register( peripheral, register_offset ){
    return *(volatile int32_t *)(peripheral + register_offset);
}

static inline void set_all_dmux(dmux_sel_t dmux_sel ){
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

void main(){

    static int16_t ch_data[CHANNELS_N][DATA_LENGTH_N];
    static int32_t funneled_data[CHANNELS_N*DATA_LENGTH_N];
    static int32_t lc_rec_data[DATA_LC_LENGTH_N];
    static int32_t lc_rec_time[DATA_LC_LENGTH_N];
    static uint8_t ch_data_idx[CHANNELS_N];
    static uint8_t ch_idx = 0;
    static int32_t ch_offset[] = {CH_0, CH_1, CH_2, CH_3, CH_4};
    static uint8_t finished = 0;
    static int32_t data = 0;

    _writestr("live\n");

    /**********************************************************************************
     * PWM
     ***********************************************************************************/
   _writestr("starting BPE tests\n");

   // By default the clock of the BPE is /100 the system clock, but let's force it just in case
   set_register(CH_0_BPE_CLOCK_DIVIDER, PGM_CLOCK_DIVIDER_DIVIDER_REG_OFFSET,100);
   // Enable the frequency division
   set_register(CH_0_BPE_CLOCK_DIVIDER, PGM_CLOCK_DIVIDER_ENABLE_REG_OFFSET,1);
   // Set the frequency divider set above as valid so its taken by the programmable clock divider
   set_register(CH_0,CHANNEL_MULTIPATH_BPE_CHANGE_FREQ_REG_OFFSET, 1);

   // CONFIGURE THE PWMs TO DIFFERENT FREQUENCIES AND DUTY CYCLES
   // The L(ow) + H(igh) should add up to 100, because the system clock is 1MHz and we want the clock to be 10kHz.
   set_register(CH_0_BPE_PWM_0,PWM_L_CC_REG_OFFSET, 60);
   set_register(CH_0_BPE_PWM_0,PWM_H_CC_REG_OFFSET, 40);

   set_register(CH_0_BPE_PWM_1,PWM_L_CC_REG_OFFSET, 99);
   set_register(CH_0_BPE_PWM_1,PWM_H_CC_REG_OFFSET, 1);

   set_register(CH_0_BPE_PWM_2,PWM_L_CC_REG_OFFSET, 90);
   set_register(CH_0_BPE_PWM_2,PWM_H_CC_REG_OFFSET, 10);

   set_register(CH_0_BPE_PWM_3,PWM_L_CC_REG_OFFSET, 90);
   set_register(CH_0_BPE_PWM_3,PWM_H_CC_REG_OFFSET, 10);

   // ENABLE THE PWMs
   set_register(CH_0,CHANNEL_MULTIPATH_PWM_EN_REG_OFFSET, 0b1111);

   _writestr("PWMs enabled\n");
   wait();

   _writestr("starting BPE tests\n");

    // Connect the PWMs internally to the BPE, so the dMUX is free to do other things
    set_register(CH_0,CHANNEL_MULTIPATH_BPE_CONNECT_INTERNALLY_REG_OFFSET, 1);

    wait();

    // Should be enabled by default, but just in case
    set_register(CH_0,CHANNEL_MULTIPATH_BPE_EN_REG_OFFSET, 1);


    while(1){
        wait_n(1000000);
        _writestr(".");
    }

    _writestr("how the hell did i end up here?");
    return -1;
}