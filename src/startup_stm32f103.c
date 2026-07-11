/**
 * startup_stm32f103.c - C startup code and vector table (no vendor files).
 * Copies .data from flash, zeroes .bss, then calls main().
 */
#include <stdint.h>

/* Symbols defined by the linker script. */
extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;

int  main(void);
void SysTick_Handler(void);
void EXTI1_IRQHandler(void);

void Reset_Handler(void)
{
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss; ) *dst++ = 0;
    main();
    for (;;) { }
}

void Default_Handler(void)
{
    for (;;) { }
}

/* Weak aliases: any handler not defined elsewhere traps in Default_Handler. */
#define WEAK_DEFAULT __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void)        WEAK_DEFAULT;
void HardFault_Handler(void)  WEAK_DEFAULT;
void MemManage_Handler(void)  WEAK_DEFAULT;
void BusFault_Handler(void)   WEAK_DEFAULT;
void UsageFault_Handler(void) WEAK_DEFAULT;
void SVC_Handler(void)        WEAK_DEFAULT;
void DebugMon_Handler(void)   WEAK_DEFAULT;
void PendSV_Handler(void)     WEAK_DEFAULT;

/* Vector table - only the entries up to EXTI1 (IRQ7) are needed. */
__attribute__((section(".isr_vector"), used))
const void *vector_table[] = {
    &_estack,             /*  0: initial stack pointer   */
    Reset_Handler,        /*  1: reset                   */
    NMI_Handler,          /*  2: NMI                     */
    HardFault_Handler,    /*  3: hard fault              */
    MemManage_Handler,    /*  4: MPU fault               */
    BusFault_Handler,     /*  5: bus fault               */
    UsageFault_Handler,   /*  6: usage fault             */
    0, 0, 0, 0,           /*  7-10: reserved             */
    SVC_Handler,          /* 11: SVCall                  */
    DebugMon_Handler,     /* 12: debug monitor           */
    0,                    /* 13: reserved                */
    PendSV_Handler,       /* 14: PendSV                  */
    SysTick_Handler,      /* 15: SysTick                 */
    /* external interrupts (positions 16+) */
    Default_Handler,      /* IRQ0  WWDG                  */
    Default_Handler,      /* IRQ1  PVD                   */
    Default_Handler,      /* IRQ2  TAMPER                */
    Default_Handler,      /* IRQ3  RTC                   */
    Default_Handler,      /* IRQ4  FLASH                 */
    Default_Handler,      /* IRQ5  RCC                   */
    Default_Handler,      /* IRQ6  EXTI0                 */
    EXTI1_IRQHandler,     /* IRQ7  EXTI1  <- MPU-6050 INT */
};
