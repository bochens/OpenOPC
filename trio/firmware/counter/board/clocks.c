/* Core 800 MHz, memories and timers 240 MHz, everything else 120 MHz.
 *
 * 240 MHz is chosen for the converters: 80 ticks make a sample at exactly 3
 * million a second, and 4 ticks make a data clock of 60 MHz, the converters'
 * limit, that is high for just half of the time. */
#include "board.h"

static void need(HAL_StatusTypeDef s)
{
    if (s != HAL_OK)
        NVIC_SystemReset();
}

void clocks_start(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    need(HAL_PWREx_ConfigSupply(PWR_SMPS_SUPPLY)); /* the chip's own converter feeds the core */
    need(HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE0)); /* for more than 600 MHz */

    /* The boot ROM may have left the core on a PLL. Change that one only
     * while nobody uses it. */
    RCC_ClkInitTypeDef c = {.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK,
                            .CPUCLKSource = RCC_CPUCLKSOURCE_HSI,
                            .SYSCLKSource = RCC_SYSCLKSOURCE_HSI};
    need(HAL_RCC_ClockConfig(&c));

    RCC_OscInitTypeDef o = {.OscillatorType = RCC_OSCILLATORTYPE_HSE, .HSEState = RCC_HSE_ON};
    o.PLL1.PLLState = RCC_PLL_ON;
    o.PLL1.PLLSource = RCC_PLLSOURCE_HSE;
    o.PLL1.PLLM = 1;
    o.PLL1.PLLN = 100; /* 24 MHz x 100 = 2.4 GHz */
    o.PLL1.PLLP1 = o.PLL1.PLLP2 = 1;
    o.PLL2.PLLState = o.PLL3.PLLState = o.PLL4.PLLState = RCC_PLL_NONE;
    need(HAL_RCC_OscConfig(&o));

    c = (RCC_ClkInitTypeDef){
        .ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 |
                     RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_PCLK4 | RCC_CLOCKTYPE_PCLK5,
        .CPUCLKSource = RCC_CPUCLKSOURCE_IC1,
        .SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11,
        .IC1Selection = {RCC_ICCLKSOURCE_PLL1, 3},
        .IC2Selection = {RCC_ICCLKSOURCE_PLL1, 10},
        .IC6Selection = {RCC_ICCLKSOURCE_PLL1, 10},
        .IC11Selection = {RCC_ICCLKSOURCE_PLL1, 10},
        .AHBCLKDivider = RCC_HCLK_DIV2,
        .APB1CLKDivider = RCC_APB1_DIV1,
        .APB2CLKDivider = RCC_APB2_DIV1,
        .APB4CLKDivider = RCC_APB4_DIV1,
        .APB5CLKDivider = RCC_APB5_DIV1,
    };
    need(HAL_RCC_ClockConfig(&c));

    RCC_PeriphCLKInitTypeDef p = {0};
    p.PeriphClockSelection = RCC_PERIPHCLK_SDMMC2;
    p.Sdmmc2ClockSelection = RCC_SDMMC2CLKSOURCE_IC4;
    p.ICSelection[RCC_IC4].ClockSelection = RCC_ICCLKSOURCE_PLL1;
    p.ICSelection[RCC_IC4].ClockDivider = 24; /* 100 MHz */
    need(HAL_RCCEx_PeriphCLKConfig(&p));
}
