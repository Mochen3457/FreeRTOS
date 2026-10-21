/******************************************************************************
 * Copyright (C) 2026 Mochen, Inc.(Gmbh) or its affiliates.
 *
 * All Rights Reserved.
 *
 * @file mc_bsp_aht21_driver.h
 *
 * @par dependencies
 * - stdio.h
 * - stdint.h
 *
 * @author Mochen
 *
 * @brief Defines AHT21 driver objects, bus adapters, and timing interfaces.
 *
 * Usage:
 * Zero-initialize the object and bind persistent bus and timing interfaces with inst().
 * After binding, initialize the sensor and read samples through the object methods.
 *
 * @version V1.0 2026-10-17
 *
 * @note 1 tab == 4 spaces
 *
 *****************************************************************************/
#ifndef MC_BSP_AHT21_DRIVER_H
#define MC_BSP_AHT21_DRIVER_H

//******************************* Includes **********************************//
#include <stdio.h>
#include <stdint.h>
//******************************* Includes **********************************//


//******************************* Defines ***********************************// 
#define OS_SUPPORTING            /* Enable if OS support is available        */
#define DEBUG                    /* Enable debugging                         */
#define DEBUG_OUT(...) printf(__VA_ARGS__) /* Supports formatted debug output */

/* Device address and measurement command */
#define AHT21_IIC_ADDR_7BIT          0x38U
#define AHT21_IIC_WRITE_ADDR         0x70U
#define AHT21_IIC_READ_ADDR          0x71U

#define AHT21_MEASURE_CMD            0xACU
#define AHT21_MEASURE_ARG1           0x33U
#define AHT21_MEASURE_ARG2           0x00U

/* Status masks: calibration check follows the A3 datasheet */
#define AHT21_STATUS_BUSY_MASK       0x80U
#define AHT21_STATUS_CALIB_MASK      0x18U

/* Default timing parameters */
#define AHT21_POWER_ON_DELAY_MS      120U
#define AHT21_MEASURE_DELAY_MS       85U
#define AHT21_DEFAULT_TIMEOUT_MS     150U

typedef struct bsp_aht21_driver bsp_aht21_driver_t;

typedef enum
{
    AHT21_DRIVER_UNBOUND = 0,   /* Required interfaces are not bound         */
    AHT21_DRIVER_BOUND          /* Interfaces are bound; sensor may not be ready */
} aht21_driver_state_t;

typedef enum
{
	AHT21_OK             = 0,      /* Operation completed successfully         */
	AHT21_ERROR          = 1,      /* General runtime error                    */
	AHT21_ERRORTIMEOUT   = 2,      /* Operation timed out                      */
	AHT21_ERRORRESOURCE  = 3,      /* Required resource is unavailable         */
	AHT21_ERRORPARAMETER = 4,      /* Invalid parameter error                  */
	AHT21_ERRORNOMEMORY  = 5,      /* Memory allocation failed                 */
	AHT21_ERRORISR       = 6,      /* Not allowed in ISR context               */
	AHT21_RESERVED       = 0xFF,   /* Reserved status                          */
} aht21_status_t;

typedef struct
{
    float temperature_c; // Temperature in Celsius
    float humidity_rh;   // Relative humidity in %RH
} aht21_sample_t;

typedef struct
{
    aht21_status_t (*pf_iic_init)          (void*);  /*   IIC init    interf.*/
    aht21_status_t (*pf_iic_deinit)        (void*);  /* Optional deinit     */
    aht21_status_t (*pf_iic_start)         (void*);  /*   IIC start   interf.*/
    aht21_status_t (*pf_iic_stop)          (void*);  /*   IIC stop    interf.*/
    aht21_status_t (*pf_iic_wait_ack)      (void*);  /*   IIC w-ack   interf.*/
    aht21_status_t (*pf_iic_send_ack)      (void*);  /*   IIC s-ack   interf.*/
    aht21_status_t (*pf_iic_send_no_ack)   (void*);  /*   IIC s-n-ack interf.*/
    aht21_status_t (*pf_iic_send_byte)     (void*,   /*   IIC s-byte  interf.*/
                                            const    uint8_t);
    aht21_status_t (*pf_iic_receive_byte)  (void*,   /*   IIC r-byte  interf.*/
                                            uint8_t * const );  
    aht21_status_t (*pf_critical_enter)     (void);  /* Optional paired hook */
    aht21_status_t (*pf_critical_exit )     (void);  /* Optional paired hook */

} aht21_operations_t;

typedef struct
{
    aht21_status_t (*pf_get_time_ms)  ( uint32_t * const );
                                                     /* Retrieves time in ms */
} time_base_ms_t;

#ifdef OS_SUPPORTING
typedef struct
{
    aht21_status_t (*pf_os_delay_ms)  ( const   uint32_t );
                                                        /* OS-specific delay   */
} os_delay_t;
#endif //OS_SUPPORTING

struct bsp_aht21_driver
{
    /******************* Internal State **************************************/
    aht21_driver_state_t state; // 对象是否完成接口装配。
    uint8_t is_sensor_ready;    // 真实传感器是否已完成初始化检查。
    uint8_t last_status;        // 最近读到的 AHT21 状态字节。

    /******************* Measurement Configuration ***************************/
    uint32_t measurement_timeout_ms; // 从触发测量前到读完数据帧的总超时时间。

    /******************* Interface Pointers **********************************/
    const aht21_operations_t *p_aht21_opes_inst; // IIC 操作表。
    const time_base_ms_t *p_time_base_ms;        // 获取当前毫秒时间。

#ifdef OS_SUPPORTING
    const os_delay_t *p_os_time_delay;           // 毫秒延时接口。
#endif

    void *bus_context; // 本对象使用的 IIC 总线实例。

    /******************* Public APIs *****************************************/
    aht21_status_t (*pf_init)(
        bsp_aht21_driver_t *self); // 初始化并检查真实传感器。

    aht21_status_t (*pf_read_temp_humi)(
        bsp_aht21_driver_t *self,
        aht21_sample_t *sample);   // 测量一次，将温湿度写入 sample。
};

//******************************* Defines ***********************************//


//******************************* Declaring *********************************//
/**
 * @brief Instantiates the bsp_aht21_driver_t structure.
 * 
 * Binds interfaces and sets object defaults without accessing the sensor.
 * The object must be zero-initialized. Tables and bus context must outlive it.
 * 
 * @param[in] self      : Pointer to the AHT21 driver instance.
 * @param[in] aht21_ops : Core AHT21 operations interface.
 * @param[in] os_delay  : OS delay interface (if OS support is enabled).
 * @param[in] time_base : Timebase interface.
 * @param[in] bus_context : IIC bus context.
 *
 * @return aht21_status_t : Operation status
 * 
 */
aht21_status_t aht21_driver_inst (
                                      bsp_aht21_driver_t * const      self, 
                                      const aht21_operations_t * const aht21_ops,
                                      void               *       bus_context,
#ifdef OS_SUPPORTING
                                      const os_delay_t   * const    os_delay,
#endif //OS_SUPPORTING
                                      const time_base_ms_t * const time_base);
                                      
//******************************* Declaring *********************************//

#endif /* MC_BSP_AHT21_DRIVER_H */

