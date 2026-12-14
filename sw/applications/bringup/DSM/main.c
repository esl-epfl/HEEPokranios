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

#define BUFFER_SIZE_HW 2048
static uint16_t data_buffer[BUFFER_SIZE_HW];


void main(){

   _writestr("starting DSM bring-up\n");

   _writestr("Cleaning input buffer\n");
   for(int i =0; i < BUFFER_SIZE_HW; i++) data_buffer[i]=0;

   // Set the dMUX 0 to be the DSM signals
   _writestr("Set all dMUX to DSM mode\n");
   set_all_dmux(dmux_DSM);

   // Enable the DUT
   _writestr("Enable the DSM\n");
   set_register(CH_0, CHANNEL_MULTIPATH_DSM_EN_REG_OFFSET, 1);

   // Set the output buffer to get data from the DSM
    _writestr("Output buffer to take data from the DSM\n");
    set_register(CH_0,CHANNEL_MULTIPATH_DATA_SOURCE_SEL_REG_OFFSET, source_DSM);


    uint8_t connect_internally = 1;

    if(connect_internally){
        // Connect the DSM and decimation filter internally so there is no need for the dMUX
        _writestr("DSM connected INTERNALLY to the decimation\n");
        set_register(CH_0,CHANNEL_MULTIPATH_DSM_CONNECT_INTERNALLY_REG_OFFSET, 1);
    } else {
        _writestr("DSM connected EXTERNALLY to the decimation\n");
        set_register(CH_0,CHANNEL_MULTIPATH_DSM_CONNECT_INTERNALLY_REG_OFFSET, 0);
    }




    // Configure the SES filter (disable the CIC filter)

    uint8_t ses_enable              = 0;
    uint8_t ses_active_stages       = 3;
    uint8_t ses_window[]            = {5,5,5};
    uint8_t ses_dec_factor[]        = {0,0,4};
    uint8_t ses_sysclk_division     = 1;
    uint8_t ses_gain_stage_0        = 16;


    set_register(CH_0_DSM_CIC, CIC_FILTER_CONTROL_REG_OFFSET, ~ses_enable);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_CONTROL_REG_OFFSET, ses_enable);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_SYSCLK_DIVISION_REG_OFFSET, ses_sysclk_division);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_ACTIVATED_STAGES_REG_OFFSET, (1<<ses_active_stages)-1); // 6 active stages
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_0_REG_OFFSET, ses_window[0]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_1_REG_OFFSET, ses_window[1]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_2_REG_OFFSET, ses_window[2]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_3_REG_OFFSET, ses_window[3]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_4_REG_OFFSET, ses_window[4]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_WINDOW_STAGE_5_REG_OFFSET, ses_window[5]);

    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_0_REG_OFFSET, ses_dec_factor[0]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_1_REG_OFFSET, ses_dec_factor[1]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_2_REG_OFFSET, ses_dec_factor[2]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_3_REG_OFFSET, ses_dec_factor[3]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_4_REG_OFFSET, ses_dec_factor[4]);
    set_register(CH_0_DSM_SES, SES_FILTER_SES_DECIMATION_FACTOR_STAGE_5_REG_OFFSET, ses_dec_factor[5]);
                                                                            // total decimation: /32
    set_register(CH_0_DSM_SES, SES_FILTER_SES_GAIN_STAGE_0_REG_OFFSET, ses_gain_stage_0);

    printf("SES enabled: %d, with sysclk division: %d\n", ses_enable,ses_sysclk_division);
    printf("SES %d (%d) stages (window, dec factor): ", ses_active_stages, (1<<ses_active_stages)-1);
    for(int i=0; i < ses_active_stages; i++) printf("(%d,%d) ",ses_window[i], ses_dec_factor[i]);
    printf("\n");
    printf("SES gain stage 0: %d\n", ses_gain_stage_0);


    _writestr("Enabling SES filter\n");
    set_register(CH_0_DSM_SES, SES_FILTER_SES_CONTROL_REG_OFFSET, 1);


    _writestr("Getting values\n");
    // Get 10 values from the data mux
    volatile uint16_t buffer_index = 0;
    for(int i=0; i<BUFFER_SIZE_HW; i++){
        while( !(get_register( CH_0, CHANNEL_MULTIPATH_DATA_AVAILABLE_REG_OFFSET) )){}
        data_buffer[i] = (uint16_t)(get_register( CH_0, CHANNEL_MULTIPATH_DATA_OUT_REG_OFFSET));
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