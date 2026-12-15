/* PA4 bias and ADC sequence shared with the overlay audio receiver.
 * Borrow peripherals for one 12 ms sample block, including all error exits. */
#include "py32f071x8.h"
static int afc_measure(void)
{
    static uint16_t samples[96] __attribute__((section(".scratch")));
    uint32_t mode=GPIOA->MODER, clock=RCC->APBENR1, dac=DAC1->CR, data=DAC1->DHR12R1;
    uint32_t seq=ADC1->SQR3, smp=ADC1->SMPR3, reload=SysTick->LOAD+1;
    /* The resident scheduler reloads every 10 ms, or 80 samples. */
    const uint32_t period=reload/80;
    if(period<1000 || !(SysTick->CTRL & SysTick_CTRL_ENABLE_Msk)) return 0;
    GPIOA->MODER=mode|(3u<<8);
    RCC->APBENR1=clock|RCC_APBENR1_DACEN;
    DAC1->CR=63; DAC1->DHR12R1=2048; DAC1->SWTRIGR=1;
    ADC1->SMPR3=(smp&~(7u<<12))|(((smp>>24)&7u)<<12);
    ADC1->SQR3=(seq&~31u)|4u;
    uint32_t phase=SysTick->VAL;
    unsigned n=0;
    for(;n<100;n++) {
        uint32_t elapsed;
        unsigned guard=4000;
        do {
            if(!guard--) break;
            uint32_t now=SysTick->VAL;
            elapsed=phase>=now ? phase-now : phase+reload-now;
        } while(elapsed<period);
        if(elapsed<period || elapsed>period+period/8) break;
        phase=(phase<period?phase+reload:phase)-period;
        ADC1->CR2|=ADC_CR2_SWSTART|ADC_CR2_EXTTRIG;
        unsigned limit=2000;
        while(!(ADC1->SR&ADC_SR_EOC) && limit) limit--;
        if(!limit) break;
        uint16_t v=ADC1->DR&4095;
        if(n>=4) samples[n-4]=v;
    }
    ADC1->SQR3=seq; ADC1->SMPR3=smp;
    DAC1->CR=dac; DAC1->DHR12R1=data; RCC->APBENR1=clock; GPIOA->MODER=mode;
    return n==100?tone_hz(samples):0;
}
