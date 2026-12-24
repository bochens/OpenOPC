/* Which of ST's drivers are used, and what they need to know */
#ifndef STM32N6XX_HAL_CONF_H
#define STM32N6XX_HAL_CONF_H

#define HSE_VALUE 24000000UL             /* the crystal Y2, Hz */
#define HSE_STARTUP_TIMEOUT 100UL        /* ms */
#define LSE_VALUE 32768UL
#define LSE_STARTUP_TIMEOUT 5000UL
#define MSI_VALUE 4000000UL
#define HSI_VALUE 64000000UL
#define EXTERNAL_CLOCK_VALUE 12288000UL
#define VDD_VALUE 3300UL                 /* mV */
#define TICK_INT_PRIORITY 1U
#define USE_RTOS 0U
#define USE_SD_TRANSCEIVER 0U
#define USE_HAL_SD_REGISTER_CALLBACKS 0U
#define assert_param(expr) ((void)0U)

#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_RIF_MODULE_ENABLED
#define HAL_SD_MODULE_ENABLED
#include "stm32n6xx_hal_rcc.h"
#include "stm32n6xx_hal_gpio.h"
#include "stm32n6xx_hal_rif.h"
#include "stm32n6xx_hal_dma.h"
#include "stm32n6xx_hal_cortex.h"
#include "stm32n6xx_hal_pwr.h"
#include "stm32n6xx_hal_sd.h"
#endif
