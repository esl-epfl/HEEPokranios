#include <stdint.h>
#include <stdlib.h>

#include "PWM_regs.h"
#include "core_v_mini_mcu.h"
#include "cheep.h"
#include "cheep_peripherals_regs.h"
#include "channel_multipath_regs.h"
#include "pgm_clock_divider_regs.h"
#include "BPE_ctrl_regs.h"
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

void main(){

    _writestr("\n========================\n");
    _writestr("\nstarting BPE bring-up\n");

    _writestr("Set all dMUX to BPE mode\n");
    set_all_dmux(dmux_PWM);

        // Enable the DUT
        _writestr("Enable the BPE\n");
        set_register(CH_0, CHANNEL_MULTIPATH_BPE_EN_REG_OFFSET, 1);


    uint8_t connect_internally = 1;

    if(connect_internally){
        // Connect the BPE and PWM filter internally so there is no need for the dMUX
        _writestr("BPE connected INTERNALLY to the PWM\n");
        set_register(CH_0,CHANNEL_MULTIPATH_BPE_CONNECT_INTERNALLY_REG_OFFSET, 1);
    } else {
        _writestr("BPE connected EXTERNALLY to the PWM\n");
        set_register(CH_0,CHANNEL_MULTIPATH_BPE_CONNECT_INTERNALLY_REG_OFFSET, 0);
    }


    uint8_t bpf_outputs[]   = {0b1, 0b10, 0b100, 0b1000, 0b10000, 0b100000};
    uint8_t ibias_sels[]    = {0b1, 0b11, 0b111, 0b1111, 0b11111, 0b111111};

    while(1){
        for( uint8_t i=0; i<sizeof(bpf_outputs); i++ ){
            uint8_t bpf_output = bpf_outputs[i];
            for( uint8_t j=0; j<sizeof(ibias_sels); j++ ){
                uint8_t ibias_sel = ibias_sels[j];
                set_register(CH_0_BPE_CTRL, BPE_CTRL_CH_EN_REG_OFFSET, bpf_output);
                set_register(CH_0_BPE_CTRL,BPE_CTRL_IBIAS_SEL_REG_OFFSET, ibias_sel);
                printf("Channel enable: %d\tCurrent selected:%d\n", bpf_output, ibias_sel);

                // Clock frequency and duty cycles
                uint8_t clk_div_divider     = 100;
                uint8_t pwm_clk_period_cc   = 100;
                uint8_t pwm_0_h_cc          = 40;
                uint8_t pwm_1_h_cc          = 1;
                uint8_t pwm_2_h_cc          = 10;
                uint8_t pwm_3_h_cc          = 10;


                uint8_t clk_div_enable = 1;
                uint8_t clk_div_change_freq = 1;
                // By default the clock of the BPE is /100 the system clock, but let's force it just in case
                set_register(CH_0_BPE_CLOCK_DIVIDER, PGM_CLOCK_DIVIDER_DIVIDER_REG_OFFSET,clk_div_divider);
                // Enable the frequency division
                set_register(CH_0_BPE_CLOCK_DIVIDER, PGM_CLOCK_DIVIDER_ENABLE_REG_OFFSET,clk_div_enable);
                // Set the frequency divider set above as valid so its taken by the programmable clock divider
                set_register(CH_0,CHANNEL_MULTIPATH_BPE_CHANGE_FREQ_REG_OFFSET, clk_div_change_freq);

                printf("Clock divider -- Divider: %d\tenable: %d\tchange freq: %d\n",clk_div_divider, clk_div_enable, clk_div_change_freq);

                uint8_t pwm_0_l_cc = pwm_clk_period_cc - pwm_0_h_cc;
                uint8_t pwm_1_l_cc = pwm_clk_period_cc - pwm_1_h_cc;
                uint8_t pwm_2_l_cc = pwm_clk_period_cc - pwm_2_h_cc;
                uint8_t pwm_3_l_cc = pwm_clk_period_cc - pwm_3_h_cc;

                // CONFIGURE THE PWMs TO DIFFERENT FREQUENCIES AND DUTY CYCLES
                // The L(ow) + H(igh) should add up to 100, because the system clock is 1MHz and we want the clock to be 10kHz.
                set_register(CH_0_BPE_PWM_0,PWM_H_CC_REG_OFFSET, pwm_0_h_cc );
                set_register(CH_0_BPE_PWM_0,PWM_L_CC_REG_OFFSET, pwm_0_l_cc );

                set_register(CH_0_BPE_PWM_1,PWM_H_CC_REG_OFFSET, pwm_1_h_cc );
                set_register(CH_0_BPE_PWM_1,PWM_L_CC_REG_OFFSET, pwm_1_l_cc );

                set_register(CH_0_BPE_PWM_2,PWM_H_CC_REG_OFFSET, pwm_2_h_cc );
                set_register(CH_0_BPE_PWM_2,PWM_L_CC_REG_OFFSET, pwm_2_l_cc );

                set_register(CH_0_BPE_PWM_3,PWM_H_CC_REG_OFFSET, pwm_3_h_cc );
                set_register(CH_0_BPE_PWM_3,PWM_L_CC_REG_OFFSET, pwm_3_l_cc );

                printf("Duties: (0,%dpc) (1,%dpc) (2,%dpc) (3,%dpc)\n", pwm_0_h_cc, pwm_1_h_cc, pwm_2_h_cc, pwm_3_h_cc );

                // ENABLE THE PWMs
                set_register(CH_0,CHANNEL_MULTIPATH_PWM_EN_REG_OFFSET, 0b0000);
                set_register(CH_0,CHANNEL_MULTIPATH_PWM_EN_REG_OFFSET, 0b1111);

                _writestr("PWMs enabled\n");
                wait_n(2000000);

            }
        }

    }
    _writestr("how the hell did i end up here?");
    return -1;
}