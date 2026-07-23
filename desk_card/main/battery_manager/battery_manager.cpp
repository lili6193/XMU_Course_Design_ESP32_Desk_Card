#include "battery_manager.h"

#include <Arduino.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#include "esp_err.h"
#include "esp_log.h"

#include "model.h"


//==================================================
// 硬件参数
//==================================================

// ADC_BAT -> GPIO1
// ESP32-S3 GPIO1 = ADC1 Channel 0

#define BAT_ADC_GPIO           GPIO_NUM_1
#define BAT_ADC_UNIT           ADC_UNIT_1
#define BAT_ADC_CHANNEL        ADC_CHANNEL_0


// ADC_CTRL -> GPIO2
#define ADC_CTRL_GPIO          GPIO_NUM_2


// GPIO2拉低：打开电池采样通路
#define ADC_CTRL_ENABLE_LEVEL  0

// GPIO2拉高：关闭电池采样通路
#define ADC_CTRL_DISABLE_LEVEL 1


//==================================================
// 采样参数
//==================================================

// 连续采样次数
#define BATTERY_SAMPLE_COUNT          64

// MOS与分压节点稳定等待时间
#define BATTERY_STABILIZE_TIME_MS     20

// 两次采样之间的间隔
#define BATTERY_SAMPLE_INTERVAL_MS    1


//==================================================
// 电阻分压
//==================================================

// R17 = 100k
// R18 = 100k
//
// ADC电压 = 电池电压 / 2
// 电池电压 = ADC电压 × 2

#define VOLTAGE_DIVIDER_NUMERATOR     2
#define VOLTAGE_DIVIDER_DENOMINATOR   1


//==================================================
// ADC无校准时的备用估算参数
//==================================================

// 仅在ADC曲线校准不可用时使用。
// 正常情况下优先使用 adc_cali_raw_to_voltage()。
#define ADC_FALLBACK_MAX_RAW           4095
#define ADC_FALLBACK_FULL_SCALE_MV     3100


//==================================================
// 日志
//==================================================

static const char* TAG =
    "battery_manager";


//==================================================
// ADC句柄
//==================================================

static adc_oneshot_unit_handle_t
    adcHandle = nullptr;


static adc_cali_handle_t
    adcCalibrationHandle = nullptr;


//==================================================
// 模块状态
//==================================================

static bool initialized = false;

static bool calibrationEnabled = false;

static bool batteryReady = false;


//==================================================
// 最近一次测量结果
//==================================================

static int lastRaw = 0;

static int lastAdcVoltageMv = 0;

static int lastBatteryVoltageMv = 0;

static int filteredBatteryVoltageMv = 0;

static int lastBatteryPercent = 0;


//==================================================
// 单节锂电池近似电压曲线
//
// 这是显示用途的近似估算，不是专业电量计。
// 实际百分比会受到负载、温度、老化和充电状态影响。
//==================================================

struct BatteryCurvePoint
{
    int voltageMv;
    int percent;
};


static const BatteryCurvePoint
batteryCurve[] =
{
    {4200, 100},
    {4150,  95},
    {4110,  90},
    {4080,  85},
    {4040,  80},
    {4000,  75},
    {3960,  70},
    {3920,  60},
    {3880,  50},
    {3840,  40},
    {3800,  30},
    {3760,  20},
    {3700,  10},
    {3600,   5},
    {3300,   0}
};


static const int batteryCurveCount =
    sizeof(batteryCurve) /
    sizeof(batteryCurve[0]);


//==================================================
// GPIO初始化
//==================================================

static bool batteryControlInit()
{
    gpio_config_t gpioConfig =
    {
        .pin_bit_mask =
            1ULL << ADC_CTRL_GPIO,

        .mode =
            GPIO_MODE_OUTPUT,

        .pull_up_en =
            GPIO_PULLUP_DISABLE,

        .pull_down_en =
            GPIO_PULLDOWN_DISABLE,

        .intr_type =
            GPIO_INTR_DISABLE
    };


    esp_err_t result =
        gpio_config(
            &gpioConfig
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "ADC_CTRL config failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }


    // 默认关闭采样通路

    result =
        gpio_set_level(
            ADC_CTRL_GPIO,
            ADC_CTRL_DISABLE_LEVEL
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "ADC_CTRL disable failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }


    return true;
}


//==================================================
// 打开采样电路
//==================================================

static bool batteryMeasurementEnable()
{
    esp_err_t result =
        gpio_set_level(
            ADC_CTRL_GPIO,
            ADC_CTRL_ENABLE_LEVEL
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Measurement enable failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }


    // 等待MOS、分压节点、ADC输入稳定

    vTaskDelay(
        pdMS_TO_TICKS(
            BATTERY_STABILIZE_TIME_MS
        )
    );


    return true;
}


//==================================================
// 关闭采样电路
//==================================================

static void batteryMeasurementDisable()
{
    esp_err_t result =
        gpio_set_level(
            ADC_CTRL_GPIO,
            ADC_CTRL_DISABLE_LEVEL
        );


    if(result != ESP_OK)
    {
        ESP_LOGW(
            TAG,
            "Measurement disable failed: %s",
            esp_err_to_name(result)
        );
    }
}


//==================================================
// ADC初始化
//==================================================

static bool batteryAdcInit()
{
    adc_oneshot_unit_init_cfg_t unitConfig =
    {
        .unit_id =
            BAT_ADC_UNIT,

        .clk_src =
            ADC_RTC_CLK_SRC_DEFAULT,

        .ulp_mode =
            ADC_ULP_MODE_DISABLE
    };


    esp_err_t result =
        adc_oneshot_new_unit(
            &unitConfig,
            &adcHandle
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "ADC unit init failed: %s",
            esp_err_to_name(result)
        );

        adcHandle = nullptr;

        return false;
    }


    adc_oneshot_chan_cfg_t channelConfig =
    {
        .atten =
            ADC_ATTEN_DB_12,

        .bitwidth =
            ADC_BITWIDTH_DEFAULT
    };


    result =
        adc_oneshot_config_channel(
            adcHandle,
            BAT_ADC_CHANNEL,
            &channelConfig
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "ADC channel config failed: %s",
            esp_err_to_name(result)
        );

        adc_oneshot_del_unit(
            adcHandle
        );

        adcHandle = nullptr;

        return false;
    }


    return true;
}


//==================================================
// ADC校准初始化
//==================================================

static bool batteryCalibrationInit()
{
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED

    adc_cali_curve_fitting_config_t calibrationConfig =
    {
        .unit_id =
            BAT_ADC_UNIT,

        .chan =
            BAT_ADC_CHANNEL,

        .atten =
            ADC_ATTEN_DB_12,

        .bitwidth =
            ADC_BITWIDTH_DEFAULT
    };


    esp_err_t result =
        adc_cali_create_scheme_curve_fitting(
            &calibrationConfig,
            &adcCalibrationHandle
        );


    if(result == ESP_OK)
    {
        ESP_LOGI(
            TAG,
            "ADC calibration enabled"
        );

        return true;
    }


    ESP_LOGW(
        TAG,
        "ADC calibration unavailable: %s",
        esp_err_to_name(result)
    );

#else

    ESP_LOGW(
        TAG,
        "Curve fitting calibration unsupported"
    );

#endif


    adcCalibrationHandle = nullptr;

    return false;
}


//==================================================
// 连续采样并求平均值
//==================================================

static esp_err_t batteryReadAverage(
    int* rawAverage
)
{
    if(
        rawAverage == nullptr ||
        adcHandle == nullptr
    )
    {
        return ESP_ERR_INVALID_ARG;
    }


    int64_t rawTotal = 0;


    for(
        int i = 0;
        i < BATTERY_SAMPLE_COUNT;
        i++
    )
    {
        int rawValue = 0;


        esp_err_t result =
            adc_oneshot_read(
                adcHandle,
                BAT_ADC_CHANNEL,
                &rawValue
            );


        if(result != ESP_OK)
        {
            return result;
        }


        rawTotal += rawValue;


        vTaskDelay(
            pdMS_TO_TICKS(
                BATTERY_SAMPLE_INTERVAL_MS
            )
        );
    }


    *rawAverage =
        static_cast<int>(
            rawTotal /
            BATTERY_SAMPLE_COUNT
        );


    return ESP_OK;
}


//==================================================
// 原始值转换为ADC引脚电压
//==================================================

static bool batteryRawToAdcVoltage(
    int rawValue,
    int* adcVoltageMv
)
{
    if(adcVoltageMv == nullptr)
    {
        return false;
    }


    // 优先使用ESP-IDF校准驱动

    if(
        calibrationEnabled &&
        adcCalibrationHandle != nullptr
    )
    {
        esp_err_t result =
            adc_cali_raw_to_voltage(
                adcCalibrationHandle,
                rawValue,
                adcVoltageMv
            );


        if(result == ESP_OK)
        {
            return true;
        }


        ESP_LOGW(
            TAG,
            "Calibrated conversion failed: %s",
            esp_err_to_name(result)
        );
    }


    // 校准不可用时使用备用估算

    *adcVoltageMv =
        (
            rawValue *
            ADC_FALLBACK_FULL_SCALE_MV
            +
            ADC_FALLBACK_MAX_RAW / 2
        )
        /
        ADC_FALLBACK_MAX_RAW;


    ESP_LOGW(
        TAG,
        "Using uncalibrated ADC estimate"
    );


    return true;
}


//==================================================
// 根据电阻分压还原电池电压
//==================================================

static int batteryRestoreInputVoltage(
    int adcVoltageMv
)
{
    return
        (
            adcVoltageMv *
            VOLTAGE_DIVIDER_NUMERATOR
        )
        /
        VOLTAGE_DIVIDER_DENOMINATOR;
}


//==================================================
// 锂电池电压转换为百分比
//==================================================

static int batteryVoltageToPercent(
    int voltageMv
)
{
    // 高于满电电压，限制为100%

    if(
        voltageMv >=
        batteryCurve[0].voltageMv
    )
    {
        return 100;
    }


    // 低于最低有效电压，限制为0%

    if(
        voltageMv <=
        batteryCurve[
            batteryCurveCount - 1
        ].voltageMv
    )
    {
        return 0;
    }


    // 分段线性插值

    for(
        int i = 0;
        i < batteryCurveCount - 1;
        i++
    )
    {
        const BatteryCurvePoint& high =
            batteryCurve[i];


        const BatteryCurvePoint& low =
            batteryCurve[i + 1];


        if(
            voltageMv <= high.voltageMv &&
            voltageMv >= low.voltageMv
        )
        {
            int voltageRange =
                high.voltageMv -
                low.voltageMv;


            int percentRange =
                high.percent -
                low.percent;


            int voltageOffset =
                voltageMv -
                low.voltageMv;


            int percent =
                low.percent +
                (
                    voltageOffset *
                    percentRange
                )
                /
                voltageRange;


            if(percent < 0)
            {
                percent = 0;
            }


            if(percent > 100)
            {
                percent = 100;
            }


            return percent;
        }
    }


    return 0;
}


//==================================================
// 简单低通滤波
// 防止状态栏电量来回跳动
//==================================================

static int batteryFilterVoltage(
    int newVoltageMv
)
{
    if(!batteryReady)
    {
        filteredBatteryVoltageMv =
            newVoltageMv;
    }
    else
    {
        // 旧值权重3，新值权重1

        filteredBatteryVoltageMv =
            (
                filteredBatteryVoltageMv * 3
                +
                newVoltageMv
            )
            /
            4;
    }


    return filteredBatteryVoltageMv;
}


//==================================================
// 对外：初始化
//==================================================

bool batteryInit()
{
    if(initialized)
    {
        return true;
    }


    Serial.println();
    Serial.println(
        "BATTERY INIT..."
    );


    if(!batteryControlInit())
    {
        return false;
    }


    if(!batteryAdcInit())
    {
        return false;
    }


    calibrationEnabled =
        batteryCalibrationInit();


    initialized = true;


    Serial.println(
        "BATTERY INIT OK"
    );


    Serial.print(
        "ADC GPIO:"
    );

    Serial.println(
        static_cast<int>(
            BAT_ADC_GPIO
        )
    );


    Serial.print(
        "ADC CTRL GPIO:"
    );

    Serial.println(
        static_cast<int>(
            ADC_CTRL_GPIO
        )
    );


    Serial.print(
        "CALIBRATION:"
    );

    Serial.println(
        calibrationEnabled
        ?
        "ENABLED"
        :
        "FALLBACK"
    );


    return true;
}


//==================================================
// 对外：采样并更新 ui.battery
//==================================================

bool batteryUpdate()
{
    if(!initialized)
    {
        if(!batteryInit())
        {
            Serial.println(
                "BATTERY UPDATE FAILED: NOT INITIALIZED"
            );

            return false;
        }
    }


    if(!batteryMeasurementEnable())
    {
        return false;
    }


    int rawAverage = 0;


    esp_err_t readResult =
        batteryReadAverage(
            &rawAverage
        );


    // 无论成功失败，都关闭采样通路

    batteryMeasurementDisable();


    if(readResult != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "ADC read failed: %s",
            esp_err_to_name(readResult)
        );

        return false;
    }


    int adcVoltageMv = 0;


    if(
        !batteryRawToAdcVoltage(
            rawAverage,
            &adcVoltageMv
        )
    )
    {
        Serial.println(
            "BATTERY VOLTAGE CONVERSION FAILED"
        );

        return false;
    }


    int batteryVoltageMv =
        batteryRestoreInputVoltage(
            adcVoltageMv
        );


    int filteredVoltageMv =
        batteryFilterVoltage(
            batteryVoltageMv
        );


    int batteryPercent =
        batteryVoltageToPercent(
            filteredVoltageMv
        );


    lastRaw =
        rawAverage;


    lastAdcVoltageMv =
        adcVoltageMv;


    lastBatteryVoltageMv =
        filteredVoltageMv;


    lastBatteryPercent =
        batteryPercent;


    batteryReady =
        true;


    // 更新显示模型

    ui.battery =
        batteryPercent;


    Serial.println();
    Serial.println(
        "===== BATTERY UPDATE ====="
    );


    Serial.print(
        "RAW:"
    );

    Serial.println(
        lastRaw
    );


    Serial.print(
        "ADC:"
    );

    Serial.print(
        lastAdcVoltageMv
    );

    Serial.println(
        " mV"
    );


    Serial.print(
        "BATTERY:"
    );

    Serial.print(
        lastBatteryVoltageMv
    );

    Serial.println(
        " mV"
    );


    Serial.print(
        "PERCENT:"
    );

    Serial.print(
        lastBatteryPercent
    );

    Serial.println(
        "%"
    );


    Serial.println(
        "=========================="
    );


    return true;
}


//==================================================
// Getter
//==================================================

bool batteryIsReady()
{
    return batteryReady;
}


int batteryGetRaw()
{
    return lastRaw;
}


int batteryGetAdcVoltageMv()
{
    return lastAdcVoltageMv;
}


int batteryGetVoltageMv()
{
    return lastBatteryVoltageMv;
}


int batteryGetPercent()
{
    return lastBatteryPercent;
}