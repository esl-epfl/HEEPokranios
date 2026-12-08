// Generated register defines for BPE_ctrl

// Copyright information found in source file:
// Copyright 2026 EPFL contributors

// Licensing information found in source file:
// 
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1

#ifndef _BPE_CTRL_REG_DEFS_
#define _BPE_CTRL_REG_DEFS_

#ifdef __cplusplus
extern "C" {
#endif
// Register width
#define BPE_CTRL_PARAM_REG_WIDTH 32

// Select the bias current
#define BPE_CTRL_IBIAS_SEL_REG_OFFSET 0x0
#define BPE_CTRL_IBIAS_SEL_IBIAS_SEL_MASK 0x3f
#define BPE_CTRL_IBIAS_SEL_IBIAS_SEL_OFFSET 0
#define BPE_CTRL_IBIAS_SEL_IBIAS_SEL_FIELD \
  ((bitfield_field32_t) { .mask = BPE_CTRL_IBIAS_SEL_IBIAS_SEL_MASK, .index = BPE_CTRL_IBIAS_SEL_IBIAS_SEL_OFFSET })

// Enable a channel
#define BPE_CTRL_CH_EN_REG_OFFSET 0x4
#define BPE_CTRL_CH_EN_CH_EN_MASK 0x3f
#define BPE_CTRL_CH_EN_CH_EN_OFFSET 0
#define BPE_CTRL_CH_EN_CH_EN_FIELD \
  ((bitfield_field32_t) { .mask = BPE_CTRL_CH_EN_CH_EN_MASK, .index = BPE_CTRL_CH_EN_CH_EN_OFFSET })

#ifdef __cplusplus
}  // extern "C"
#endif
#endif  // _BPE_CTRL_REG_DEFS_
// End generated register defines for BPE_ctrl