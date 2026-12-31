// Minimal shim: only what TinyUSB's WCH high-speed driver needs.
#pragma once
#include <stdint.h>
typedef enum { USBHS_IRQn = 85 } IRQn_Type;
// Interrupts stay globally disabled; the main loop polls the USB controller.
static inline void NVIC_EnableIRQ(IRQn_Type n)  { (void)n; }
static inline void NVIC_DisableIRQ(IRQn_Type n) { (void)n; }

#include <stddef.h>
// USB high-speed device registers (CH32V305)
typedef struct {
    volatile uint8_t CONTROL, HOST_CTRL, INT_EN, DEV_AD;
    volatile uint16_t FRAME_NO;
    volatile uint8_t SUSPEND, RESERVED0;
    volatile uint8_t SPEED_TYPE, MIS_ST, INT_FG, INT_ST;
    volatile uint16_t RX_LEN, RESERVED1;
    volatile uint32_t ENDP_CONFIG, ENDP_TYPE, BUF_MODE;
    volatile uint32_t UEP0_DMA;
    volatile uint32_t UEP1_RX_DMA, UEP2_RX_DMA, UEP3_RX_DMA, UEP4_RX_DMA, UEP5_RX_DMA, UEP6_RX_DMA, UEP7_RX_DMA, UEP8_RX_DMA, UEP9_RX_DMA, UEP10_RX_DMA, UEP11_RX_DMA, UEP12_RX_DMA, UEP13_RX_DMA, UEP14_RX_DMA, UEP15_RX_DMA;
    volatile uint32_t UEP1_TX_DMA, UEP2_TX_DMA, UEP3_TX_DMA, UEP4_TX_DMA, UEP5_TX_DMA, UEP6_TX_DMA, UEP7_TX_DMA, UEP8_TX_DMA, UEP9_TX_DMA, UEP10_TX_DMA, UEP11_TX_DMA, UEP12_TX_DMA, UEP13_TX_DMA, UEP14_TX_DMA, UEP15_TX_DMA;
    volatile uint16_t UEP0_MAX_LEN, RESERVED2;
    volatile uint16_t UEP1_MAX_LEN, RESERVED_M1;
    volatile uint16_t UEP2_MAX_LEN, RESERVED_M2;
    volatile uint16_t UEP3_MAX_LEN, RESERVED_M3;
    volatile uint16_t UEP4_MAX_LEN, RESERVED_M4;
    volatile uint16_t UEP5_MAX_LEN, RESERVED_M5;
    volatile uint16_t UEP6_MAX_LEN, RESERVED_M6;
    volatile uint16_t UEP7_MAX_LEN, RESERVED_M7;
    volatile uint16_t UEP8_MAX_LEN, RESERVED_M8;
    volatile uint16_t UEP9_MAX_LEN, RESERVED_M9;
    volatile uint16_t UEP10_MAX_LEN, RESERVED_M10;
    volatile uint16_t UEP11_MAX_LEN, RESERVED_M11;
    volatile uint16_t UEP12_MAX_LEN, RESERVED_M12;
    volatile uint16_t UEP13_MAX_LEN, RESERVED_M13;
    volatile uint16_t UEP14_MAX_LEN, RESERVED_M14;
    volatile uint16_t UEP15_MAX_LEN, RESERVED_M15;
    volatile uint16_t UEP0_TX_LEN; volatile uint8_t UEP0_TX_CTRL, UEP0_RX_CTRL;
    volatile uint16_t UEP1_TX_LEN; volatile uint8_t UEP1_TX_CTRL, UEP1_RX_CTRL;
    volatile uint16_t UEP2_TX_LEN; volatile uint8_t UEP2_TX_CTRL, UEP2_RX_CTRL;
    volatile uint16_t UEP3_TX_LEN; volatile uint8_t UEP3_TX_CTRL, UEP3_RX_CTRL;
    volatile uint16_t UEP4_TX_LEN; volatile uint8_t UEP4_TX_CTRL, UEP4_RX_CTRL;
    volatile uint16_t UEP5_TX_LEN; volatile uint8_t UEP5_TX_CTRL, UEP5_RX_CTRL;
    volatile uint16_t UEP6_TX_LEN; volatile uint8_t UEP6_TX_CTRL, UEP6_RX_CTRL;
    volatile uint16_t UEP7_TX_LEN; volatile uint8_t UEP7_TX_CTRL, UEP7_RX_CTRL;
    volatile uint16_t UEP8_TX_LEN; volatile uint8_t UEP8_TX_CTRL, UEP8_RX_CTRL;
    volatile uint16_t UEP9_TX_LEN; volatile uint8_t UEP9_TX_CTRL, UEP9_RX_CTRL;
    volatile uint16_t UEP10_TX_LEN; volatile uint8_t UEP10_TX_CTRL, UEP10_RX_CTRL;
    volatile uint16_t UEP11_TX_LEN; volatile uint8_t UEP11_TX_CTRL, UEP11_RX_CTRL;
    volatile uint16_t UEP12_TX_LEN; volatile uint8_t UEP12_TX_CTRL, UEP12_RX_CTRL;
    volatile uint16_t UEP13_TX_LEN; volatile uint8_t UEP13_TX_CTRL, UEP13_RX_CTRL;
    volatile uint16_t UEP14_TX_LEN; volatile uint8_t UEP14_TX_CTRL, UEP14_RX_CTRL;
    volatile uint16_t UEP15_TX_LEN; volatile uint8_t UEP15_TX_CTRL, UEP15_RX_CTRL;
} USBHSD_TypeDef;
#define USBHSD ((USBHSD_TypeDef *)0x40023400)
_Static_assert(offsetof(USBHSD_TypeDef, ENDP_CONFIG) == 16, "ENDP_CONFIG");
_Static_assert(offsetof(USBHSD_TypeDef, UEP0_DMA) == 28, "UEP0_DMA");
_Static_assert(offsetof(USBHSD_TypeDef, UEP1_RX_DMA) == 32, "UEP1_RX_DMA");
_Static_assert(offsetof(USBHSD_TypeDef, UEP1_TX_DMA) == 92, "UEP1_TX_DMA");
_Static_assert(offsetof(USBHSD_TypeDef, UEP0_MAX_LEN) == 152, "UEP0_MAX_LEN");
_Static_assert(offsetof(USBHSD_TypeDef, UEP0_TX_LEN) == 216, "UEP0_TX_LEN");
