/**
 * \author Mr.Nobody
 * \file Gpio.c
 * \ingroup Gpio
 * \brief General-Purpose Input/Output (GPIO) peripheral handler module common
 *        functionality.
 *
 * \note  STM32C0 family: ports A, B, C, F on every device, port D on STM32C031,
 *        C051, C071, C091, C092 (guarded by the CMSIS instance GPIOD), port
 *        clocks in RCC_IOPENR, alternate functions AF0 - AF15 (RM0490
 *        GPIOx_AFRL / AFRH).
 *
 */
/* ============================== INCLUDES ================================== */
#include "Gpio.h"                           /* Self include                   */
#include "Gpio_Port.h"                      /* Own port file include          */
#include "Gpio_Types.h"                     /* Module types definitions       */
#include <stddef.h>                         /* offsetof                       */
#include "Rcc_Port.h"                       /* RCC handler functionality      */
#include "Stm32_gpio.h"                     /* GPIO utilities functionality   */
/* ============================== TYPEDEFS ================================== */

/** \brief GPIO port configuration structure type */
typedef struct
{
    GPIO_TypeDef  *GpioReg;  /**< GPIO configuration register */
    rcc_PeriphId_t GpioRcc;  /**< GPIO RCC configuration ID   */
}   gpio_PortConfig_t;

/** \brief Pin configuration registers of a port (one field of every pin) */
typedef enum
{
    GPIO_PIN_REG_MODE = 0u, /**< MODER   - pin mode             */
    GPIO_PIN_REG_OTYPE    , /**< OTYPER  - output type          */
    GPIO_PIN_REG_OSPEED   , /**< OSPEEDR - output speed         */
    GPIO_PIN_REG_PUPD     , /**< PUPDR   - pull-up / pull-down  */
    GPIO_PIN_REG_AF       , /**< AFRL / AFRH - alternate function */
    GPIO_PIN_REG_CNT        /**< Count of pin configuration registers */
}   gpio_PinReg_t;

/** \brief Offset of a register in the GPIO port registers */
typedef uint8_t gpio_RegOffset_t;

/** \brief Count of bits of the field of one pin in a register */
typedef uint8_t gpio_FieldBits_t;

/** \brief Pin configuration register structure type */
typedef struct
{
    gpio_RegOffset_t RegOffset; /**< Offset of the (first) register of the fields */
    gpio_FieldBits_t FieldBits; /**< Bits of the field of one pin                */
}   gpio_PinRegConfig_t;

/* ======================== FORWARD DECLARATIONS ============================ */

static volatile uint32_t * Gpio_Get_PinFieldReg( gpio_PortId_t       portId,
                                                 gpio_PinId_t        pinId,
                                                 gpio_PinReg_t       pinReg,
                                                 uint32_t * const    fieldPos );
static gpio_RequestState_t Gpio_Set_PinField( gpio_PortId_t portId,
                                              gpio_PinId_t  pinId,
                                              gpio_PinReg_t pinReg,
                                              uint32_t      fieldVal,
                                              uint32_t      fieldValMax );
static gpio_RequestState_t Gpio_Get_PinField( gpio_PortId_t    portId,
                                              gpio_PinId_t     pinId,
                                              gpio_PinReg_t    pinReg,
                                              uint32_t * const fieldVal );

/* ========================== SYMBOLIC CONSTANTS ============================ */

/** Value of major version of SW module */
#define GPIO_MAJOR_VERSION           ( 1u )

/** Value of minor version of SW module */
#define GPIO_MINOR_VERSION           ( 0u )

/** Value of patch version of SW module */
#define GPIO_PATCH_VERSION           ( 0u )


/** Maximum delay for execution/checks in raw value. */
#define GPIO_TIMEOUT_RAW            ( 0x84FCB )

/** Count of bits of a GPIO register */
#define GPIO_REG_BITS               ( 32u )

/** Shift of a bit index to the index of its 32-bit register (bit index / 32) */
#define GPIO_REG_INDEX_SHIFT        ( 5u )


/* =============================== MACROS =================================== */

/** Mask of the pin in the port data registers (ODR, IDR, BSRR, BRR) */
#define GPIO_PIN_MASK( pinId )      ( 1u << (uint32_t)( pinId ) )

/* ========================== EXPORTED VARIABLES ============================ */

/* =========================== LOCAL VARIABLES ============================== */

static const gpio_PortConfig_t      gpio_PeriphConf[ GPIO_PORT_CNT ] =
{
#if defined(GPIOA)
    { .GpioReg = GPIOA, .GpioRcc = RCC_PERIPH_GPIOA },
#endif
#if defined(GPIOB)
    { .GpioReg = GPIOB, .GpioRcc = RCC_PERIPH_GPIOB },
#endif
#if defined(GPIOC)
    { .GpioReg = GPIOC, .GpioRcc = RCC_PERIPH_GPIOC },
#endif
#if defined(GPIOD)
    { .GpioReg = GPIOD, .GpioRcc = RCC_PERIPH_GPIOD },
#endif
#if defined(GPIOE)
    { .GpioReg = GPIOE, .GpioRcc = RCC_PERIPH_GPIOE },
#endif
#if defined(GPIOF)
    { .GpioReg = GPIOF, .GpioRcc = RCC_PERIPH_GPIOF },
#endif
#if defined(GPIOG)
    { .GpioReg = GPIOG, .GpioRcc = RCC_PERIPH_GPIOG },
#endif
#if defined(GPIOH)
    { .GpioReg = GPIOH, .GpioRcc = RCC_PERIPH_GPIOH },
#endif
#if defined(GPIOI)
    { .GpioReg = GPIOI, .GpioRcc = RCC_PERIPH_GPIOI },
#endif
#if defined(GPIOJ)
    { .GpioReg = GPIOJ, .GpioRcc = RCC_PERIPH_GPIOJ },
#endif
#if defined(GPIOK)
    { .GpioReg = GPIOK, .GpioRcc = RCC_PERIPH_GPIOK },
#endif

};


/** \brief Pin configuration registers - the field of pin n starts at bit n x FieldBits of the
 *         register group (AFRL / AFRH: pins 0 - 7 / 8 - 15), field width = position of the pin 1 field.
 *         The field values are the values of the module enumerations (LL_GPIO_MODE_xxx, LL_GPIO_AF_x ...). */
static const gpio_PinRegConfig_t    gpio_PinRegConfig[ GPIO_PIN_REG_CNT ] =
{
    [GPIO_PIN_REG_MODE  ] = { .RegOffset = offsetof( GPIO_TypeDef, MODER   ), .FieldBits = GPIO_MODER_MODE1_Pos     },
    [GPIO_PIN_REG_OTYPE ] = { .RegOffset = offsetof( GPIO_TypeDef, OTYPER  ), .FieldBits = GPIO_OTYPER_OT1_Pos      },
    [GPIO_PIN_REG_OSPEED] = { .RegOffset = offsetof( GPIO_TypeDef, OSPEEDR ), .FieldBits = GPIO_OSPEEDR_OSPEED1_Pos },
    [GPIO_PIN_REG_PUPD  ] = { .RegOffset = offsetof( GPIO_TypeDef, PUPDR   ), .FieldBits = GPIO_PUPDR_PUPD1_Pos     },
    [GPIO_PIN_REG_AF    ] = { .RegOffset = offsetof( GPIO_TypeDef, AFR     ), .FieldBits = GPIO_AFRL_AFSEL1_Pos     },
};

_Static_assert( LL_GPIO_AF_15 == ( GPIO_ALT_FUNC_CNT - 1u ), "Gpio: alternate function field value differs from gpio_AltFunction_t." );

/* ========================= EXPORTED FUNCTIONS ============================= */

/**
 * \brief Returns module SW version
 *
 * \return Module SW version
 */
gpio_ModuleVersion_t Gpio_Get_ModuleVersion( void )
{
    gpio_ModuleVersion_t retVersion;

    retVersion.Major = GPIO_MAJOR_VERSION;
    retVersion.Minor = GPIO_MINOR_VERSION;
    retVersion.Patch = GPIO_PATCH_VERSION;

    return (retVersion);
}


/**
 * \brief Initializes module Gpio
 *
 * Activates the port clock and configures the pin. Output level (inactive state),
 * output type, speed, pull and alternate function are configured before the pin
 * mode, so an output pin starts directly with its inactive level (no glitch).
 * Configuration stops at the first failed step.
 *
 * \param gpioConfig [in]: GPIO pin configuration. Must not be GPIO_NULL_PTR.
 *
 * \return State of request execution. Returns \ref GPIO_REQUEST_OK if request was
 *         success, otherwise returns \ref GPIO_REQUEST_ERROR.
 */
gpio_RequestState_t Gpio_Init( gpio_Config_t *gpioConfig )
{
    gpio_RequestState_t retState = GPIO_REQUEST_ERROR;

    if( GPIO_NULL_PTR != gpioConfig )
    {
        retState = Gpio_Set_PortActive( gpioConfig->PortId );

        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinStateInactive( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinActiveLevel );
        }
        else
        {
            /* Port activation failed */
        }

        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinOutType( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinOutType );
        }
        else
        {
            /* Error during initialization process */
        }

        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinSpeed( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinSpeed );
        }
        else
        {
            /* Error during initialization process */
        }

        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinPull( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinPull );
        }
        else
        {
            /* Error during initialization process */
        }

        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinAltFunction( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinAltFunction );
        }
        else
        {
            /* Error during initialization process */
        }

        /* Pin mode is configured as the last step */
        if( GPIO_REQUEST_OK == retState )
        {
            retState = Gpio_Set_PinMode( gpioConfig->PortId, gpioConfig->PinId, gpioConfig->PinMode );
        }
        else
        {
            /* Error during initialization process */
        }
    }
    else
    {
        /* Null pointer assigned */
        retState = GPIO_REQUEST_ERROR;
    }

    return ( retState );
}


/**
 * \brief Deinitializes module Gpio
 *
 * This function shall call every necessary sub-module deinitialization function 
 * and free all the resources allocated by the module. In case of failure, the 
 * function shall handle it by itself and shall not be transferred to AppMain 
 * layer.
 */
void Gpio_Deinit( void )
{
    return;
}


/**
 * \brief Main task of module Gpio
 *
 * This function shall be called in the main loop of the application or the task
 * scheduler. It shall be called periodically, depending on the module's 
 * requirements.
 */
void Gpio_Task( void )
{
    return;
}


/**
 * \brief Activates the required port dependencies
 *
 * When port activation is requested, the needed dependencies must be activated
 * (eg. RCC). If needed dependencies are already active, new activation request
 * is not triggered to avoid restart or unspecified behavior.
 *
 * \param portId [in]: GPIO port identification
 * \return Processing request state. If request executed successfully returns "OK",
 *         otherwise returns error.
 */
gpio_RequestState_t Gpio_Set_PortActive( gpio_PortId_t portId )
{
    gpio_RequestState_t retValue  = GPIO_REQUEST_ERROR;
    rcc_FunctionState_t funcState = RCC_FUNCTION_INACTIVE;

    if( GPIO_PORT_CNT > portId )
    {
        /* Activation of RCC */
        rcc_RequestState_t rccState = Rcc_Get_PeriphState( gpio_PeriphConf[ portId ].GpioRcc, &funcState );

        if( RCC_REQUEST_ERROR != rccState )
        {
            if( RCC_FUNCTION_INACTIVE == funcState )
            {
                /* Activation of RCC */
                rccState = Rcc_Set_PeriphActive( gpio_PeriphConf[ portId ].GpioRcc );

                if( RCC_REQUEST_ERROR != rccState )
                {
                    /* Clock has been successfully activated */
                    retValue = GPIO_REQUEST_OK;
                }
                else
                {
                    /* Error occurred during clock activation */
                    retValue = GPIO_REQUEST_ERROR;
                }
            }
            else
            {
                /* Clock is already active. No need to request another activation */
                retValue = GPIO_REQUEST_OK;
            }
        }
        else
        {
            /* Clock activation state returned error state */
            retValue = GPIO_REQUEST_ERROR;
        }
    }
    else
    {
        /* Port ID is incorrect. Thus we had to avoid access to configuration array out of range */
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief De-activates the required port dependencies
 *
 * \param portId [in]: GPIO port identification
 * \return Processing request state. If request executed successfully returns "OK",
 *         otherwise returns error.
 */
gpio_RequestState_t Gpio_Set_PortInactive( gpio_PortId_t portId )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( GPIO_PORT_CNT > portId )
    {
        /* Activation of RCC */
        rcc_RequestState_t rccState = Rcc_Set_PeriphInactive( gpio_PeriphConf[ portId ].GpioRcc );

        if( RCC_REQUEST_ERROR != rccState )
        {
            retValue = GPIO_REQUEST_OK;
        }
        else
        {
            retValue = GPIO_REQUEST_ERROR;
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Returns the required port necessary dependencies activation state
 *
 * \param portId     [in]: GPIO port identification
 * \param portState [out]: GPIO port dependencies activation state
 * \return Processing request state. If request executed successfully returns "OK",
 *         otherwise returns error.
 */
gpio_RequestState_t Gpio_Get_PortState( gpio_PortId_t portId, gpio_FunctionState_t * const portState )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( GPIO_PORT_CNT > portId )
    {
        /* Read of RCC clock state */
        rcc_RequestState_t rccState = Rcc_Get_PeriphState( gpio_PeriphConf[ portId ].GpioRcc, (rcc_FunctionState_t*)portState );

        if( RCC_REQUEST_ERROR != rccState )
        {
            retValue = GPIO_REQUEST_OK;
        }
        else
        {
            retValue = GPIO_REQUEST_ERROR;
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin type [analog/input/output/alternate]
 *
 * \param portId  [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId   [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinType [in]: Required pin type configuration [analog/input/output/alternate]
 *
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinMode(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinMode_t pinType )
{
    return ( Gpio_Set_PinField( portId, pinId, GPIO_PIN_REG_MODE, pinType, GPIO_PIN_MODE_ANALOG ) );
}


/**
 * \brief Configures pin type [analog/input/output/alternate]
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinType [out]: Actual pin type configuration [analog/input/output/alternate]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinMode(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinMode_t * const pinType )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;
    uint32_t            fieldVal = 0u;

    if( GPIO_NULL_PTR != pinType )
    {
        retValue = Gpio_Get_PinField( portId, pinId, GPIO_PIN_REG_MODE, &fieldVal );

        if( GPIO_REQUEST_OK == retValue )
        {
            *pinType = (gpio_PinMode_t)fieldVal;
        }
        else
        {
            /* Incorrect port or pin - output is not changed */
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin speed configuration [low/normal/high/very_high]
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinSpeed [in]: Required pin speed configuration [low/normal/high/very_high]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinSpeed(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinSpeed_t pinSpeed )
{
    return ( Gpio_Set_PinField( portId, pinId, GPIO_PIN_REG_OSPEED, pinSpeed, GPIO_PIN_SPEED_VERY_HIGH ) );
}


/**
 * \brief Returns pin speed configuration [low/normal/high/very_high]
 *
 * \param portId    [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId     [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinSpeed [out]: Actual pin speed configuration [low/normal/high/very_high]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinSpeed(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinSpeed_t * const pinSpeed )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;
    uint32_t            fieldVal = 0u;

    if( GPIO_NULL_PTR != pinSpeed )
    {
        retValue = Gpio_Get_PinField( portId, pinId, GPIO_PIN_REG_OSPEED, &fieldVal );

        if( GPIO_REQUEST_OK == retValue )
        {
            *pinSpeed = (gpio_PinSpeed_t)fieldVal;
        }
        else
        {
            /* Incorrect port or pin - output is not changed */
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin output type [push_pull/open_drain]
 *
 * \param portId     [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId      [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinOutType [in]: Required pin output type configuration [push_pull/open_drain]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinOutType(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinOutputType_t pinOutType )
{
    return ( Gpio_Set_PinField( portId, pinId, GPIO_PIN_REG_OTYPE, pinOutType, GPIO_PIN_OUTPUT_OPENDRAIN ) );
}


/**
 * \brief Returns pin output type [push_pull/open_drain]
 *
 * \param portId      [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId       [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinOutType [out]: Actual pin output type configuration [push_pull/open_drain]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinOutType(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinOutputType_t * const pinOutType )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;
    uint32_t            fieldVal = 0u;

    if( GPIO_NULL_PTR != pinOutType )
    {
        retValue = Gpio_Get_PinField( portId, pinId, GPIO_PIN_REG_OTYPE, &fieldVal );

        if( GPIO_REQUEST_OK == retValue )
        {
            *pinOutType = (gpio_PinOutputType_t)fieldVal;
        }
        else
        {
            /* Incorrect port or pin - output is not changed */
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin alternate function [AF0-AF15]
 *
 * \param portId  [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId   [in]: GPIO pin identification [Pin0,Pin1...]
 * \param altFunc [in]: Required pin alternative function configuration [AF0-AF15]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinAltFunction(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_AltFunction_t altFunc )
{
    return ( Gpio_Set_PinField( portId, pinId, GPIO_PIN_REG_AF, altFunc, GPIO_ALT_FUNC_15 ) );
}


/**
 * \brief Returns pin alternate function [AF0-AF15]
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \param altFunc [out]: Actual pin alternative function configuration [AF0-AF15]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinAltFunction(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_AltFunction_t * const altFunc )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;
    uint32_t            fieldVal = 0u;

    if( GPIO_NULL_PTR != altFunc )
    {
        retValue = Gpio_Get_PinField( portId, pinId, GPIO_PIN_REG_AF, &fieldVal );

        if( GPIO_REQUEST_OK == retValue )
        {
            *altFunc = (gpio_AltFunction_t)fieldVal;
        }
        else
        {
            /* Incorrect port or pin - output is not changed */
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin pull up/down configuration [up/down/no]
 *
 * \param portId  [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId   [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pullCfg [in]: Required pin pull configuration [up/down/no]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinPull( gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinPullCfg_t pullCfg )
{
    return ( Gpio_Set_PinField( portId, pinId, GPIO_PIN_REG_PUPD, pullCfg, GPIO_PIN_PULL_DOWN ) );
}


/**
 * \brief Returns pin pull up/down configuration [up/down/no]
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pullCfg [out]: Actual pin pull configuration [up/down/no]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinPull( gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinPullCfg_t * const pullCfg )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;
    uint32_t            fieldVal = 0u;

    if( GPIO_NULL_PTR != pullCfg )
    {
        retValue = Gpio_Get_PinField( portId, pinId, GPIO_PIN_REG_PUPD, &fieldVal );

        if( GPIO_REQUEST_OK == retValue )
        {
            *pullCfg = (gpio_PinPullCfg_t)fieldVal;
        }
        else
        {
            /* Incorrect port or pin - output is not changed */
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Toggles pin output level [high/low]
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Toggle_PinLevel(gpio_PortId_t portId, gpio_PinId_t pinId )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT   > portId ) &&
        ( GPIO_PIN_ID_CNT > pinId  )    )
    {
        LL_GPIO_TogglePin( gpio_PeriphConf[ portId ].GpioReg, GPIO_PIN_MASK( pinId ) );

        retValue = GPIO_REQUEST_OK;
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Configures pin output level [high/low]
 *
 * Output data register is written atomically (BSRR - set, BRR - reset) and
 * verified by read-back. Level is applied on the pin only if the pin is
 * configured as output.
 *
 * \param portId   [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId    [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinLevel [in]: Required pin output state, value from \ref gpio_PinLevel_t
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinLevel(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinLevel_t pinLevel )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT       >  portId   ) &&
        ( GPIO_PIN_ID_CNT     >  pinId    ) &&
        ( GPIO_PIN_LEVEL_HIGH >= pinLevel )    )
    {
        if( GPIO_PIN_LEVEL_HIGH == pinLevel )
        {
            LL_GPIO_SetOutputPin( gpio_PeriphConf[ portId ].GpioReg, GPIO_PIN_MASK( pinId ) );
        }
        else
        {
            LL_GPIO_ResetOutputPin( gpio_PeriphConf[ portId ].GpioReg, GPIO_PIN_MASK( pinId ) );
        }

        for( uint32_t iterationCnt = 0u; GPIO_TIMEOUT_RAW > iterationCnt; iterationCnt ++ )
        {
            const uint32_t  regValue    = LL_GPIO_IsOutputPinSet( gpio_PeriphConf[ portId ].GpioReg, GPIO_PIN_MASK( pinId ) );
            gpio_PinLevel_t actualLevel = GPIO_PIN_LEVEL_LOW;

            if( 0u != regValue )
            {
                actualLevel = GPIO_PIN_LEVEL_HIGH;
            }
            else
            {
                actualLevel = GPIO_PIN_LEVEL_LOW;
            }

            if( pinLevel == actualLevel )
            {
                retValue = GPIO_REQUEST_OK;
                break;
            }
            else
            {
                /* Register value has not been correctly configured yet */
                retValue = GPIO_REQUEST_ERROR;
            }
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Returns pin output level [high/low]
 *
 * \note  Level is read from input data register (actual level on the pin).
 *
 * \param portId    [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId     [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinLevel [out]: Pointer to store actual pin level. Must not be GPIO_NULL_PTR.
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Get_PinLevel(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinLevel_t * const pinLevel )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT   >  portId   ) &&
        ( GPIO_PIN_ID_CNT >  pinId    ) &&
        ( GPIO_NULL_PTR   != pinLevel )    )
    {
        uint32_t regValue = LL_GPIO_IsInputPinSet( gpio_PeriphConf[ portId ].GpioReg, GPIO_PIN_MASK( pinId ) );

        if( 0u != regValue )
        {
            *pinLevel = GPIO_PIN_LEVEL_HIGH;
        }
        else
        {
            *pinLevel = GPIO_PIN_LEVEL_LOW;
        }

        retValue = GPIO_REQUEST_OK;
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Sets pin active level
 *
 * \param portId         [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId          [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinActiveLevel [in]: Output level in active state [high/low]
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinStateActive(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinLevel_t pinActiveLevel )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT       >  portId         ) &&
        ( GPIO_PIN_ID_CNT     >  pinId          ) &&
        ( GPIO_PIN_LEVEL_HIGH >= pinActiveLevel )    )
    {
        retValue = Gpio_Set_PinLevel( portId, pinId, pinActiveLevel );
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Sets pin inactive level
 *
 * Pin is driven to the opposite of its active level.
 *
 * \param portId         [in]: GPIO port identification [GPIOA.GPIOB...]
 * \param pinId          [in]: GPIO pin identification [Pin0,Pin1...]
 * \param pinActiveLevel [in]: Output level in active state, value from \ref gpio_PinLevel_t
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
gpio_RequestState_t Gpio_Set_PinStateInactive(gpio_PortId_t portId, gpio_PinId_t pinId, gpio_PinLevel_t pinActiveLevel )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT       >  portId         ) &&
        ( GPIO_PIN_ID_CNT     >  pinId          ) &&
        ( GPIO_PIN_LEVEL_HIGH >= pinActiveLevel )    )
    {
        if( GPIO_PIN_LEVEL_HIGH == pinActiveLevel )
        {
            retValue = Gpio_Set_PinLevel( portId, pinId, GPIO_PIN_LEVEL_LOW );
        }
        else
        {
            retValue = Gpio_Set_PinLevel( portId, pinId, GPIO_PIN_LEVEL_HIGH );
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/* =========================== LOCAL FUNCTIONS ============================== */

/**
 * \brief Register holding the configuration field of the pin
 *
 * \param portId   [in]:  Valid GPIO port identification
 * \param pinId    [in]:  Valid GPIO pin identification
 * \param pinReg   [in]:  Pin configuration register
 * \param fieldPos [out]: Position of the field of the pin in the register
 *
 * \return Address of the register (AFRL / AFRH selected by the pin)
 */
static volatile uint32_t * Gpio_Get_PinFieldReg( gpio_PortId_t       portId,
                                                 gpio_PinId_t        pinId,
                                                 gpio_PinReg_t       pinReg,
                                                 uint32_t * const    fieldPos )
{
    const uint32_t bitIdx  = (uint32_t)pinId * gpio_PinRegConfig[ pinReg ].FieldBits;
    const uint32_t regAddr = (uint32_t)(uintptr_t)gpio_PeriphConf[ portId ].GpioReg +
                             gpio_PinRegConfig[ pinReg ].RegOffset +
                             ( ( bitIdx >> GPIO_REG_INDEX_SHIFT ) * sizeof( uint32_t ) );

    *fieldPos = bitIdx % GPIO_REG_BITS;

    return ( (volatile uint32_t *)(uintptr_t)regAddr );
}


/**
 * \brief Writes the configuration field of the pin and verifies it by read-back
 *
 * \param portId      [in]: GPIO port identification
 * \param pinId       [in]: GPIO pin identification
 * \param pinReg      [in]: Pin configuration register
 * \param fieldVal    [in]: Field value (value of the module enumeration)
 * \param fieldValMax [in]: Largest valid field value
 *
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
static gpio_RequestState_t Gpio_Set_PinField( gpio_PortId_t portId,
                                              gpio_PinId_t  pinId,
                                              gpio_PinReg_t pinReg,
                                              uint32_t      fieldVal,
                                              uint32_t      fieldValMax )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT   >  portId   ) &&
        ( GPIO_PIN_ID_CNT >  pinId    ) &&
        ( fieldValMax     >= fieldVal )    )
    {
        uint32_t                  fieldPos  = 0u;
        volatile uint32_t * const fieldReg  = Gpio_Get_PinFieldReg( portId, pinId, pinReg, &fieldPos );
        const uint32_t            fieldMask = ( ( 1u << gpio_PinRegConfig[ pinReg ].FieldBits ) - 1u ) << fieldPos;
        const uint32_t            regValue  = fieldVal << fieldPos;

        *fieldReg = ( *fieldReg & ~fieldMask ) | regValue;

        for( uint32_t iterationCnt = 0u; GPIO_TIMEOUT_RAW > iterationCnt; iterationCnt ++ )
        {
            const uint32_t readValue = *fieldReg & fieldMask;

            if( regValue == readValue )
            {
                retValue = GPIO_REQUEST_OK;
                break;
            }
            else
            {
                /* Register value has not been correctly configured yet */
                retValue = GPIO_REQUEST_ERROR;
            }
        }
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/**
 * \brief Reads the configuration field of the pin
 *
 * \param portId   [in]:  GPIO port identification
 * \param pinId    [in]:  GPIO pin identification
 * \param pinReg   [in]:  Pin configuration register
 * \param fieldVal [out]: Field value (value of the module enumeration), not changed on error
 *
 * \return State of request execution. Returns "OK" if request was success,
 *         otherwise return error.
 */
static gpio_RequestState_t Gpio_Get_PinField( gpio_PortId_t    portId,
                                              gpio_PinId_t     pinId,
                                              gpio_PinReg_t    pinReg,
                                              uint32_t * const fieldVal )
{
    gpio_RequestState_t retValue = GPIO_REQUEST_ERROR;

    if( ( GPIO_PORT_CNT   > portId ) &&
        ( GPIO_PIN_ID_CNT > pinId  )    )
    {
        uint32_t                  fieldPos  = 0u;
        volatile uint32_t * const fieldReg  = Gpio_Get_PinFieldReg( portId, pinId, pinReg, &fieldPos );
        const uint32_t            fieldMask = ( 1u << gpio_PinRegConfig[ pinReg ].FieldBits ) - 1u;

        *fieldVal = ( *fieldReg >> fieldPos ) & fieldMask;

        retValue = GPIO_REQUEST_OK;
    }
    else
    {
        retValue = GPIO_REQUEST_ERROR;
    }

    return ( retValue );
}


/* =========================== INTERRUPT HANDLERS =========================== */

/* ================================ TASKS =================================== */
