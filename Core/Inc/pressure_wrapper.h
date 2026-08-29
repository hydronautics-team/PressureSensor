#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

#ifdef __cplusplus
}
#endif

#include <array>
#include <atomic>
#include <cstdint>

namespace PressureConversions {
    constexpr uint32_t adcToVoltage(uint32_t adc_press, uint32_t adc_z) noexcept {
        return (adc_press - adc_z) * 16575u / 2048u;
    }

    constexpr uint32_t voltageToPascals(uint32_t voltage_mv) noexcept {
        return voltage_mv * 68950u / 4u * 37u / 9u;
    }

    constexpr uint32_t pascalsToDepthMm(uint32_t pascals) noexcept {
        return pascals / (10u * 981u);
    }

    constexpr uint32_t tempAdcToVoltage(uint32_t adc_temp) noexcept {
        return adc_temp * 33120u / 4096u;
    }

    constexpr int32_t voltageToTempCelsius(uint32_t voltage_mv) noexcept {
        return (static_cast<int32_t>(voltage_mv) - 5000) * 10;
    }
}

class PressureWrapper {
public:
    PressureWrapper(ADC_HandleTypeDef& hadc, TIM_HandleTypeDef& htim) noexcept
        : hadc_(hadc), htim_(htim) {}

    bool init() noexcept {
        if (HAL_ADCEx_Calibration_Start(&hadc_) != HAL_OK) {
            return false;
        }
        HAL_Delay(100);

        if (HAL_TIM_Base_Start(&htim_) != HAL_OK) {
            return false;
        }
        HAL_Delay(100); // дополнительная задержка для стабильности

        // Запуск DMA с правильным типом буфера
        if (HAL_ADC_Start_DMA(&hadc_, adcRaw_.data(), kAdcBufferSize * 2) != HAL_OK) {
            return false;
        }
        return true;
    }

    void poll() noexcept {
        if (fullConvDone_.load(std::memory_order_acquire)) {
            bool half = halfConvDone_.load(std::memory_order_acquire);
            adcProcess(half);

            if (isFirst_) {
                adc_z_ = pressSum_;
                isFirst_ = false;
            }

            adcVoltage_ = PressureConversions::adcToVoltage(pressSum_, adc_z_);
            adcPascals_ = PressureConversions::voltageToPascals(adcVoltage_);
            depthMm_ = PressureConversions::pascalsToDepthMm(adcPascals_);
            tempMilliCelsius_ = PressureConversions::voltageToTempCelsius(
                PressureConversions::tempAdcToVoltage(tempSum_)
            );

            fullConvDone_.store(false, std::memory_order_release);
        }
    }

    uint32_t getDepthMm() const noexcept { return depthMm_; }
    uint32_t getPressurePascals() const noexcept { return adcPascals_; }
    uint32_t getAdcVoltage() const noexcept { return adcVoltage_; }
    int32_t  getTemperatureMilliCelsius() const noexcept { return tempMilliCelsius_; }

    // Эти методы должны вызываться из прерываний DMA
    void setHalfConvFlag() noexcept {
        halfConvDone_.store(true, std::memory_order_release);
        fullConvDone_.store(true, std::memory_order_release);
    }

    void setFullConvFlag() noexcept {
        fullConvDone_.store(true, std::memory_order_release);
    }

    ADC_HandleTypeDef& getHadc() noexcept { return hadc_; }

private:
    void adcProcess(bool isHalf) noexcept {
        const size_t start = isHalf ? 0 : kAdcBufferSize;
        const size_t end   = isHalf ? kAdcBufferSize : kAdcBufferSize * 2;

        uint32_t pressSumLocal = 0;
        uint32_t tempSumLocal  = 0;

        for (size_t i = start; i < end; ++i) {
            if ((i & 1) == 0) {
                pressSumLocal += adcRaw_[i];
            } else {
                tempSumLocal += adcRaw_[i];
            }
        }

        const size_t halfCount = kAdcBufferSize / 2; // количество пар в половине
        pressSum_ = pressSumLocal / halfCount;
        tempSum_  = tempSumLocal / halfCount;

        if (isHalf) {
            halfConvDone_.store(false, std::memory_order_release);
        } else {
            fullConvDone_.store(false, std::memory_order_release);
        }
    }

    ADC_HandleTypeDef& hadc_;
    TIM_HandleTypeDef& htim_;

    static constexpr size_t kAdcBufferSize = 200;
    // Буфер теперь 32-битный, как требует HAL
    std::array<uint32_t, kAdcBufferSize * 2> adcRaw_{};

    std::atomic<bool> halfConvDone_{false};
    std::atomic<bool> fullConvDone_{false};

    bool isFirst_ = true;

    uint32_t pressSum_ = 0;
    uint32_t tempSum_  = 0;
    uint32_t adc_z_    = 0;

    uint32_t adcVoltage_   = 0;
    uint32_t adcPascals_   = 0;
    uint32_t depthMm_      = 0;
    int32_t  tempMilliCelsius_ = 0;
};