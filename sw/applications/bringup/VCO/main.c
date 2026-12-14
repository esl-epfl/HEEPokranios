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

#define BUFFER_SIZE_HW 128
static uint16_t data_buffer[BUFFER_SIZE_HW];


#define CHANNEL CH_4

void main(){

   _writestr("starting VCO bring-up (channel 3)\n");

   _writestr("Cleaning input buffer\n");
   for(int i =0; i < BUFFER_SIZE_HW; i++) data_buffer[i]=0;

   // Set the dMUX 0 to be the VCO signals
   _writestr("Set all dMUX to VCO mode\n");
   set_all_dmux(dmux_VCO);

   // Enable the DUT
   _writestr("Enable the VCO\n");
   set_register(CHANNEL, CHANNEL_MULTIPATH_PDVCO_EN_REG_OFFSET, 1);
   switch(CHANNEL){
        case CH_3:
            set_register(CH_3_VCO_COUNTER,VCO_COUNTER_COUNTER_OVF_RAISE_BIT_REG_OFFSET, 8);
            set_register(CH_3_VCO_COUNTER,VCO_COUNTER_COUNTER_OVF_FALL_BIT_REG_OFFSET, 7);
            set_register(CH_3_VCO_COUNTER,VCO_COUNTER_INTEGRATION_CC_REG_OFFSET, 10000);
            set_register(CH_3_VCO_COUNTER,VCO_COUNTER_ENABLE_REG_OFFSET, 1);
            break;

        case CH_4:
            set_register(CH_4_VCO_COUNTER,VCO_COUNTER_COUNTER_OVF_RAISE_BIT_REG_OFFSET, 8);
            set_register(CH_4_VCO_COUNTER,VCO_COUNTER_COUNTER_OVF_FALL_BIT_REG_OFFSET, 7);
            set_register(CH_4_VCO_COUNTER,VCO_COUNTER_INTEGRATION_CC_REG_OFFSET, 10000);
            set_register(CH_4_VCO_COUNTER,VCO_COUNTER_ENABLE_REG_OFFSET, 1);
            break;
   }

   // Set the output buffer to get data from the VCO
    _writestr("Output buffer to take data from the VCO\n");
    set_register(CHANNEL,CHANNEL_MULTIPATH_DATA_SOURCE_SEL_REG_OFFSET, source_VCO_P);
    set_register(CHANNEL,CHANNEL_MULTIPATH_BUFFER_FLUSH_REG_OFFSET, 1);
    set_register(CHANNEL,CHANNEL_MULTIPATH_BUFFER_FLUSH_REG_OFFSET, 0);



    _writestr("Getting values\n");
    // Get 10 values from the data mux
    volatile uint16_t buffer_index = 0;
    for(int i=0; i<BUFFER_SIZE_HW; i++){
        while( !(get_register( CHANNEL, CHANNEL_MULTIPATH_DATA_AVAILABLE_REG_OFFSET) )){}
        data_buffer[i] = (uint16_t)(get_register( CHANNEL, CHANNEL_MULTIPATH_DATA_OUT_REG_OFFSET));
    }

    for(int i=0; i<BUFFER_SIZE_HW; i++){
        printf("%d\n", data_buffer[i]);
    }

    _writestr("\n\nDone!\n");
    while(1){
        wait_n(1000000);
        _writestr(".");
    }



    _writestr("how the hell did i end up here?");
    return -1;
}