// MCHOSE Ace 60 Pro scan map, read from the 1.18 firmware by static analysis (not yet verified on hardware)
// slot = mux_step * 8 + adc_rank * 2 + adc_index   (adc_index 0 = ADC1, 1 = ADC2)
#pragma once

// Mux select: GPIOC bits 0..2 (PC0 = LSB), 8 steps
#define MUX_PORT_MASK 0x0007u
#define MUX_STEPS     8

// Regular-channel order, dual ADC. ADC1: PC4, PA0, PA4, PA2.  ADC2: PA7, PA1, PA6, PA3.
static const unsigned char ADC1_CH[4] = {14, 0, 4, 2};
static const unsigned char ADC2_CH[4] = { 7, 1, 6, 3};

// 61 keys; "" = no key in that slot
static const char *const KEY_AT_SLOT[64] = {
    "q", "e", "y", "-", "Ent", "v", ".", "Fn",  // mux 0
    "a", "d", "g", "o", "", "c", ",", "Menu",  // mux 1
    "z", "r", "h", "p", "", "x", "k", "RSft",  // mux 2
    "1", "4", "7", "0", "\\", "b", "RAlt", "RCtl",  // mux 3
    "LSft", "3", "t", "i", "Bksp", "LCtl", "j", "l",  // mux 4
    "Esc", "2", "5", "8", "=", "LAlt", "m", "/",  // mux 5
    "Caps", "s", "f", "u", "]", "", "n", ";",  // mux 6
    "Tab", "w", "6", "9", "[", "Win", "Spc", "'",  // mux 7
};
