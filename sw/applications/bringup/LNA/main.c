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

#define CH 1
#if CH == 0
    #define CHANNEL CH_0
    #define CTRL CH_0_LNA_CTRL
#elif CH == 1
    #define CHANNEL CH_1
    #define CTRL CH_1_LNA_CTRL
#elif CH == 3
    #define CHANNEL CH_3
    #define CTRL CH_3_LNA_CTRL
#else
    #error "No such LNA"
#endif

void main(){

    _writestr("live\n");

    /**********************************************************************************
     * PWM
     ***********************************************************************************/
   _writestr("starting LNA bring-up\n");

    // Enable the LNA
   set_register(CHANNEL, CHANNEL_MULTIPATH_LNA_EN_REG_OFFSET, 0);

   uint8_t enable = 0;
   uint8_t pres_n = 8;
   uint8_t gain_n = 4;
   uint8_t cutoff_n = 4;

   while(1){
       for( uint8_t en = 0; en < 2; en++){
            en = enable;
           for( uint8_t pres = 0; pres < pres_n; pres++){
               for( uint8_t gain = 0; gain < gain_n; gain++){
                   for( uint8_t cutoff = 0; cutoff < cutoff_n; cutoff++){
                       wait_n(2000000);
                       printf("Channel: %d, EN: %d\tPR %d\tGAIN:%d\tCUTOFF:%d\n", CH, en, pres, gain, cutoff);
                        set_register(CHANNEL, CHANNEL_MULTIPATH_LNA_EN_REG_OFFSET,  en      );
                        set_register(CTRL, LNA_CTRL_PR_REG_OFFSET,         pres    );
                        set_register(CTRL, LNA_CTRL_GAIN_REG_OFFSET,       gain    );
                        set_register(CTRL, LNA_CTRL_CUTOFF_REG_OFFSET,     cutoff  );
                    }
                }
            }
        }
    }

    _writestr("how the hell did i end up here?");
    return -1;
}