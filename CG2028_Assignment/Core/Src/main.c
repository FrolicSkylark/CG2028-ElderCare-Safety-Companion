/******************************************************************************/
/*                                                                            */
/* @file           : main.c                                                   */
/* @brief          : CG2028 Assignment - ElderCare Wearable Safety Companion  */
/* @author         : Hou Linxin                                               */
/*                                                                            */
/******************************************************************************/

/*--------------------------- Includes ---------------------------------------*/
#include "main.h"
#include "app_config.h"
#include "app_output.h"
#include "fall_recorder.h"

// For fall detection Functionalities
#include "fall_detector.h"
#include "sensor_processing.h"

#include "../../Drivers/BSP/B-L4S5I-IOT01/stm32l4s5i_iot01_accelero.h"
#include "../../Drivers/BSP/B-L4S5I-IOT01/stm32l4s5i_iot01_gyro.h"

#ifdef USING_WIFI
#include "wifi.h"
#endif

// For OLED Functionalities
#if USING_OLED
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#endif

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

/*--------------------------- Function Prototypes ----------------------------*/
// Initialisation Functions
void SystemClock_Config(void);
static void UART1_Init(void);
static void Run_EWMA_Sensors(SensorProcessor *processor, SensorSample *sample);
static void UpdateLed(FallStatus status, uint32_t now_ms, uint32_t *last_blink_ms);
static void Buzzer_Init(void);

/*--------------------------- Global Variables -------------------------------*/
/* Keep peripheral handles visible to the existing HAL/BSP/interrupt code. */
UART_HandleTypeDef huart1;
SPI_HandleTypeDef hspi3;
I2C_HandleTypeDef hi2c1;

static FallDetector detector = {0};

/*------------------------- OLED Configuration -------------------------------*/
#if USING_OLED
static void Display_Status(FallStatus status);
static void MX_I2C1_Init(void);
#endif

/*---------------------------- Main Program ----------------------------------*/

int main(void)
{

    /* Sensor/EWMA data and scheduling variables stay local to main(). */
    SensorProcessor processor = {0};
    SensorSample sample = {0};
    unsigned long sample_number = 0;
    uint32_t last_sample_time = 0;
    uint32_t last_output_time = 0;
    uint32_t last_blink_time = 0;
    int is_wifi_enabled = 0;

    // HAL initialization
    HAL_Init();
    SystemClock_Config();

    // UART initialization
    UART1_Init();

    // Sensor initialization
    BSP_LED_Init(LED2);
    BSP_ACCELERO_Init();
    BSP_GYRO_Init();
    BSP_LED_Off(LED2);

    // User button B2 initialization
    BSP_PB_Init(BUTTON_USER, BUTTON_MODE_EXTI);

    // OLED initialization
#if USING_OLED
    MX_I2C1_Init();
    ssd1306_Init();
#endif

#if USING_BUZZER
    Buzzer_Init();
#endif

#ifdef USING_WIFI
    // Connect to WiFi and open the required TCP connections
    if (WiFi_Setup() != 0)
    {
        UARTSend("WiFi setup failed. Continuing without WiFi...\r\n");
    }
    else
    {
        is_wifi_enabled = 1;
        UARTSend("WiFi connected successfully.\r\n");
    }
#endif

    while (1)
    {
        /* -------- Part 1: Core fall detection & output components --------*/
        uint32_t time_now = HAL_GetTick();
        FallRecorder_UpdateStatus(detector.status);

        // Run the essential fall detection very frequently
        if (detector.status != FALL_STATUS_SEVERE_FALL)
        {
            if (time_now - last_sample_time >= DATA_SAMPLING_FAST_MS)
            { // sample every 20ms
                last_sample_time = time_now;
                Run_EWMA_Sensors(&processor, &sample);
                Evaluate_Fall_Detection(&detector, &sample, HAL_GetTick());
                sample_number++;
                FallRecorder_Record(sample_number, &sample, detector.status, time_now);
            }
        }

        /* ----------- Part 2: Update Peripherals based on status -----------*/
        UpdateLed(detector.status, time_now, &last_blink_time);

#if USING_OLED
        Display_Status(detector.status);
#endif

#if USING_BUZZER
        if (detector.status == FALL_STATUS_SEVERE_FALL) {
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_SET);
        } else {
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_RESET);
        }
#endif

        /*------------------------- Send Data --------------------------------*/
        // Run the slower process separately
        if (time_now - last_output_time >= DATA_SAMPLING_SLOW_MS)
        {
            last_output_time = time_now;
            Output_Send(sample_number, &sample, detector.status, is_wifi_enabled);
        }
    }
}
/*---------------------------- main() ends here ------------------------------------*/

/* ============================================================
 * Section below covers the various functions called in main(). Includes:
 *
 * 1. Run_EWMA_Sensors() which collects and processes both accel & gyro data via EWMA filter
 * 2. Evaluate_Fall_Detection() in fall_detector.c which processes data from (1) and categorises falls into enum value
 * 3. Output_Send() in app_output.c which sends sample count, RMS values and fall status
 *
 * -- Ming & JR
 * ============================================================ */

/*------------------ Run sensors here & handle EWMA .asm processing ------------------*/
static void Run_EWMA_Sensors(SensorProcessor *processor, SensorSample *sample)
{
    /* Sensor initialization */
    int16_t accel_raw_mg[3] = {0};
    float gyro_raw_mdps[3] = {0.0f};
    BSP_ACCELERO_AccGetXYZ(accel_raw_mg);
    BSP_GYRO_GetXYZ(gyro_raw_mdps);
    SensorProcessor_Process(processor, accel_raw_mg, gyro_raw_mdps, sample);
}

static void UpdateLed(FallStatus status, uint32_t now_ms, uint32_t *last_blink_ms)
{
    uint32_t interval_ms;
    switch (status)
    {
    case FALL_STATUS_NORMAL:
        interval_ms = NORMAL_LED_DELAY_MS;
        break;
    case FALL_STATUS_FALL:
        interval_ms = FALL_LED_DELAY_MS;
        break;
    case FALL_STATUS_SEVERE_FALL:
        interval_ms = FALL_LED_DELAY_MS / 2;
        break;
    case FALL_STATUS_INVALID:
    default:
        BSP_LED_Off(LED2);
        *last_blink_ms = now_ms;
        return;
    }
    if ((now_ms - *last_blink_ms) >= interval_ms)
    {
        *last_blink_ms = now_ms;
        BSP_LED_Toggle(LED2);
    }
}

/* ============================================================
 * Section below covers the various sys configs used in our project. Includes:
 *
 * 1. System Clk Config -- supports 80MHz clock for I2C operations
 * 2. Wi-Fi setup -- moved to app_output.c, with hotspots in network_config.h
 * 3. IoT setup -- relevant config needed to setup connection to Thingsboard (app_output.c)
 * 4. PacketSender setup -- same as (3) but for Wi-Fi output via PacketSender (app_output.c)
 * 5. I2C1 setup and OLED display
 *
 * -- Ming & JR
 * ============================================================ */

/*---------------------------- UART Init -------------------------------------*/
static void UART1_Init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};

    GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
    GPIO_InitStruct.Pin = GPIO_PIN_7 | GPIO_PIN_6;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    huart1.Instance = USART1;

    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        while (1)
        {
        }
    }
}

void Error_Handler(void)
{
    UARTSend("OLED HAL Error occurred.\r\n");
    while (1)
    {
    }
}

/*---------------------------- I2C1 Init -------------------------------------*/
#if USING_OLED
static void MX_I2C1_Init(void)
{
    hi2c1.Instance = I2C1;
    hi2c1.Init.Timing = 0x00F12981;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&hi2c1) != HAL_OK)
    {
        Error_Handler();
    }

    if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
    {
        Error_Handler();
    }

    if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
    {
        Error_Handler();
    }
}

/*------------------------- OLED Display ----------------------------------*/
static void Display_Status(FallStatus status)
{
    static FallStatus last_status = FALL_STATUS_INVALID;

    // Only update the OLED screen if there is a change in status
    if (status == last_status)
    {
        return;
    }

    ssd1306_Fill(Black);

    if (status == FALL_STATUS_NORMAL || status == FALL_STATUS_INVALID)
    {
        // Centered "STATUS: OK", both horizontally and vertically
        const char *msg = (status == FALL_STATUS_NORMAL) ? "STATUS: OK" : "INVALID";
        uint8_t text_w = strlen(msg) * Font_7x10.width;
        uint8_t x = (SSD1306_WIDTH - text_w) / 2;
        uint8_t y = (SSD1306_HEIGHT - Font_7x10.height) / 2;

        ssd1306_SetCursor(x, y);
        ssd1306_WriteString((char *)msg, Font_7x10, White);
    }
    else
    {
        // Outer border card
        ssd1306_DrawRectangle(0, 0, 127, 63, White);

        // Solid header bar
        ssd1306_FillRectangle(0, 0, 127, 16, White);

        const char *header = (status == FALL_STATUS_SEVERE_FALL) ? "SEVERE FALL" : "FALL DETECTED";
        uint8_t header_w = strlen(header) * Font_6x8.width;
        uint8_t header_x = (SSD1306_WIDTH - header_w) / 2;
        ssd1306_SetCursor(header_x, 4);
        ssd1306_WriteString((char *)header, Font_6x8, Black);

        // "Contact:" label
        const char *label = "Contact:";
        uint8_t label_w = strlen(label) * Font_6x8.width;
        uint8_t label_x = (SSD1306_WIDTH - label_w) / 2;
        ssd1306_SetCursor(label_x, 24);
        ssd1306_WriteString((char *)label, Font_6x8, White);

        // Phone number, larger font
        uint8_t phone_w = strlen(NEXT_OF_KIN_PHONE) * Font_11x18.width;
        uint8_t phone_x = (SSD1306_WIDTH - phone_w) / 2;
        ssd1306_SetCursor(phone_x, 40);
        ssd1306_WriteString(NEXT_OF_KIN_PHONE, Font_11x18, White);
    }

    ssd1306_UpdateScreen();
    last_status = status;
}
#endif

/*---------------------------- Buzzer Init -----------------------------------*/
static void Buzzer_Init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_RESET);

    GPIO_InitTypeDef GPIO_InitStruct = {0};

    GPIO_InitStruct.Pin = GPIO_PIN_2; // Shield D8 = PB2
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

}

/*------------------------ Interrupt Handler ----------------------------------*/

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    switch (GPIO_Pin)
    {
#ifdef USING_WIFI
    case GPIO_PIN_1:
        SPI_WIFI_ISR();
        break;
#endif
    case GPIO_PIN_13:
    {
        static uint32_t last_press = 0;
        uint32_t now = HAL_GetTick();

        if (now - last_press > 200)
        {
            detector.current_state = STATE_NORMAL;
            detector.status = FALL_STATUS_NORMAL;
            last_press = now;
        }

        break;
    }
    default:
        break;
    }
}

void SPI3_IRQHandler(void)
{
    HAL_SPI_IRQHandler(&hspi3);
}

void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /** Configure the main internal regulator output voltage
     */
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
    {
        Error_Handler();
    }

    /** Configure LSE Drive Capability
     */
    HAL_PWR_EnableBkUpAccess();
    __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_LOW);

    /** Initializes the RCC Oscillators according to the specified parameters
     * in the RCC_OscInitTypeDef structure.
     */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSE | RCC_OSCILLATORTYPE_MSI;
    RCC_OscInitStruct.LSEState = RCC_LSE_ON;
    RCC_OscInitStruct.MSIState = RCC_MSI_ON;
    RCC_OscInitStruct.MSICalibrationValue = 0;
    RCC_OscInitStruct.MSIClockRange = RCC_MSIRANGE_6;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_MSI;
    RCC_OscInitStruct.PLL.PLLM = 1;
    RCC_OscInitStruct.PLL.PLLN = 40;
    RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV7;
    RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
    RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    /** Initializes the CPU, AHB and APB buses clocks
     */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
    {
        Error_Handler();
    }

    /** Enable MSI Auto calibration
     */
    HAL_RCCEx_EnableMSIPLLMode();
}

/* Do not modify these lines. They suppress UART-related warnings. */
int _write(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    return len;
}
int _read(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    return 0;
}
int _fstat(int file, struct stat *st)
{
    (void)file;
    (void)st;
    return 0;
}
int _lseek(int file, int ptr, int dir)
{
    (void)file;
    (void)ptr;
    (void)dir;
    return 0;
}
int _isatty(int file)
{
    (void)file;
    return 1;
}
int _close(int file)
{
    (void)file;
    return -1;
}
int _getpid(void) { return 1; }
int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;
    return -1;
}
