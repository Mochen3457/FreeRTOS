/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "gpio.h"
#include "fmc.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "LCD\lcd.h"
#include "LCD/lcd_device.h"
#include "LCD\lcd_function.h"
#include "TOUCH\atk_md0700_touch.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "app_freertos.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* ============================================================================
 *  H723 LCD 工程 —— 用户代码区
 *
 *  软硬件分工（从上到下）：
 *    LVGL 8.3     负责画界面            Middlewares/LVGL（配置在 lv_conf.h）
 *    移植层       把"刷一块区域"翻译成 LCD 命令   lv_port_disp.c / lv_port_indev.c
 *    lcd.c        屏幕控制器命令与初始化表        BSP/LCD/
 *    FMC 并口     把地址访问变成并口时序          Core/Src/fmc.c（含写时序调优）
 *    SSD1963      屏幕内置控制器，自己管显存
 *
 *  本文件所有自定义代码都写在 USER CODE 区内 —— CubeMX 重新生成工程时会原样
 *  保留；USER CODE 之外的引脚/时钟/外设初始化由 CubeMX 生成，不要手改。
 *
 *  下一步（FreeRTOS）见《H723 FreeRTOS 移植与架构教程》：
 *  把下面的 while(1) 搬进 GUI 任务，并把 lv_tick_inc 移到 vApplicationTickHook。
 * ==========================================================================*/

/* ---------------------------------------------------------------------------
 *  临时验证界面：一个点击后在红/绿之间切换的按钮
 *  （换成 GUI Guider 生成的界面后，本段可整体删除）
 * ------------------------------------------------------------------------- */

static uint8_t g_btn_red = 0;

/* LCD 初始化结果：调试器里看这个值就知道是"屏不对"还是"LVGL 不对" */
volatile lcd_status_t g_lcd_status = LCD_ERR_NOT_READY;          /* 按钮当前是否为红色 */

/**
 * @brief 按钮点击回调：每点一次切换颜色和文字
 * @note  用颜色 + 文字双重反馈，肉眼更容易确认触摸是否生效
 */
static void btn_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_CLICKED)
    {
        lv_obj_t * btn = lv_event_get_target(e);

        lv_obj_set_style_bg_color(btn,
            lv_palette_main(g_btn_red ? LV_PALETTE_RED : LV_PALETTE_GREEN), 0);
        lv_label_set_text(lv_obj_get_child(btn, 0),
            g_btn_red ? "RED" : "GREEN");

        g_btn_red = !g_btn_red;
    }
}

/**
 * @brief 触摸初始化失败时，在左上角显示红色提示
 * @note  触摸芯片的 I2C 通信可能因接触不良而失败；不提示就是"静默失败"，
 *        调试时会误以为是 LVGL 的问题
 */
static void lvgl_show_touch_error(void)
{
    lv_obj_t * lb = lv_label_create(lv_scr_act());

    lv_label_set_text(lb, "TOUCH INIT FAIL");
    lv_obj_set_style_text_color(lb, lv_color_hex(0xFF0000), 0);
    lv_obj_align(lb, LV_ALIGN_TOP_LEFT, 8, 8);
}

/**
 * @brief 创建验证界面：屏幕正中的一个 200x100 按钮
 */
static void lvgl_touch_test(void)
{
    lv_obj_t * btn = lv_btn_create(lv_scr_act());
    lv_obj_set_size(btn, 200, 100);
    lv_obj_center(btn);

    lv_obj_t * label = lv_label_create(btn);
    lv_label_set_text(label, "Click Me!");
    lv_obj_center(label);

    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_ALL, NULL);

    /* 心跳数字：heartbeat_task 每秒 +1，gui_task 负责刷新。
     * 看到数字在跳 = 两个任务真的在同时跑。 */
    {
        lv_obj_t * hb = lv_label_create(lv_scr_act());
        lv_label_set_text(hb, "beat: 0");
        lv_obj_align(hb, LV_ALIGN_TOP_MID, 0, 40);
        App_SetHeartbeatLabel(hb);
    }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */
  /* 打开指令/数据 Cache：大幅加快 LVGL 软件绘制。
   * 注意：以后接入 MDMA/DMA2D 搬运像素时，启动传输前必须对源缓冲区调用
   *       SCB_CleanDCache_by_Addr()，否则 DMA 可能读到 Cache 里的旧数据。 */
  SCB_EnableICache();
  SCB_EnableDCache();
  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_FMC_Init();
  /* USER CODE BEGIN 2 */
    /* ---- 第 1 步：先把屏幕点起来（此时还没有 LVGL） ---- */
    /* 这一层会先用现有 lcd.c 完成 ID 识别与初始化表，再按 ID 选择窗口命令实现：
     *   0x5510 -> NT35510（4.3 寸）
     *   0x1963 -> SSD1963（7   寸，原始 ID 0x5761）
     * 第二个参数 1 = 横屏。 */
    g_lcd_status = LCD_DeviceInit(LCD_GetDevice(), 1);
    if (g_lcd_status != LCD_OK)
    {
        /* 分辨率无法确定，继续跑会越界写显存，所以在这里停住。
         * 用调试器看 g_lcd_status / LCD_GetDevice()->raw_id 即可知道原因。 */
        Error_Handler();
    }

    /* ---- 第 2 步：触摸初始化（返回值必须检查，否则失败是静默的） ---- */
    uint8_t touch_ok = atk_md0700_touch_init();

    /* ---- 第 3 步：打开 DMA2D 时钟 ----
     * LVGL 的 STM32 DMA2D 驱动是寄存器级实现，不会自己开时钟。
     * 它只用于"在内存里"加速填充/混合，不直接写 LCD 数据口
     * （本板 A12 作 RS，连续写窗口只有 8192 字节，整块 DMA2D 输出会越界）。 */
    __HAL_RCC_DMA2D_CLK_ENABLE();

    /* ---- 第 4 步：LVGL 内核 + 移植层 ---- */
    lv_init();                   /* 初始化 LVGL 内核（内部会挂载 DMA2D 绘制上下文） */
    lv_port_disp_init();         /* 显示：注册 flush_cb、分配 draw buffer、设 MPU 不可缓存 */
    lv_port_indev_init();        /* 输入：注册触摸读取回调 */

    /* ---- 第 5 步：创建验证界面 ---- */
    lvgl_touch_test();
    if (touch_ok != 0)
    {
        lvgl_show_touch_error(); /* 触摸没起来，屏幕上明确提示 */
    }
    /* ---- 第 6 步：启动 FreeRTOS ----
     * 顺序：创建同步对象 -> 创建任务 -> 启动调度器
     * 调度器一旦启动，main 就不再返回，下面的 while(1) 永远走不到。 */
    App_InitSyncObjects();
    App_CreateTasks();
    vTaskStartScheduler();

    /* 能执行到这里说明堆不够（任务栈分配失败），把 configTOTAL_HEAP_SIZE 调大 */
    Error_Handler();
    /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  /* LVGL 主循环：
   *   lv_timer_handler() 内部会做两件事 ——
   *     1) 按需调用 touchpad_read() 读触摸
   *     2) 把需要重绘的区域通过 disp_flush() 刷到屏幕
   *   5 ms 是刷新周期与 CPU 占用的折中。
   *
   * 接入 FreeRTOS 后：这段整体搬进 GUI 任务，HAL_Delay 换成 vTaskDelay，
   * 并保证只有这一个任务调用 LVGL（LVGL 不是线程安全的）。 */
  while (1)
  {
    lv_timer_handler();

    HAL_Delay(5);  
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = 64;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 13;
  RCC_OscInitStruct.PLL.PLLP = 1;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 6144;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x24000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_512KB;
  MPU_InitStruct.SubRegionDisable = 0x00;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_ENABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Number = MPU_REGION_NUMBER1;
  MPU_InitStruct.BaseAddress = 0x60000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_256MB;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
