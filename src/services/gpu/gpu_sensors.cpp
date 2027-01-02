#include "services/gpu/gpu_sensors.h"

#include <cstdlib>

namespace {

Module loadDriverLibrary(const wchar_t *name)
{
    return Module(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
}

// Definitions from nvml.h
struct NvmlMemory
{
    unsigned long long total, free, used;
};
constexpr int NVML_TEMPERATURE_GPU = 0;
using NvmlCall = int (*)();
using NvmlCount = int (*)(unsigned *);
using NvmlHandle = int (*)(unsigned, void **);
using NvmlName = int (*)(void *, char *, unsigned);
using NvmlTemperature = int (*)(void *, int, unsigned *);
using NvmlValue = int (*)(void *, unsigned *);
using NvmlMemoryInfo = int (*)(void *, NvmlMemory *);

// Definitions from adl_sdk.h and adl_structures.h
struct AdlTemperature
{
    int size, temperature;
};
struct AdlFanSpeed
{
    int size, type, speed, flags;
};
struct AdlFanControl
{
    int mode, controlMode, currentSpeedMode, currentSpeed, targetSpeed, targetTemperature, minClock, minLimit;
};
constexpr int ADL_FAN_SPEED_PERCENT = 1;
using AdlAllocate = void *(__stdcall *)(int);
using AdlCreate = int (*)(AdlAllocate, int, void **);
using AdlDestroy = int (*)(void *);
using AdlCount = int (*)(void *, int *);
using AdlActive = int (*)(void *, int, int *);
using AdlTemperatureN = int (*)(void *, int, int, int *);
using AdlFanN = int (*)(void *, int, AdlFanControl *);
using AdlTemperature5 = int (*)(void *, int, int, AdlTemperature *);
using AdlFan5 = int (*)(void *, int, int, AdlFanSpeed *);

// ADL keeps using this memory until it is unloaded
void *__stdcall allocate(int size)
{
    return std::malloc(size_t(size));
}

} // namespace

NvidiaSensors::NvidiaSensors()
    : m_library(loadDriverLibrary(L"nvml.dll"))
{
    const auto start = m_library ? function<NvmlCall>("nvmlInit_v2") : nullptr;
    const auto count = m_library ? function<NvmlCount>("nvmlDeviceGetCount_v2") : nullptr;
    const auto handle = m_library ? function<NvmlHandle>("nvmlDeviceGetHandleByIndex_v2") : nullptr;
    const auto name = m_library ? function<NvmlName>("nvmlDeviceGetName") : nullptr;
    if (start == nullptr || count == nullptr || handle == nullptr || name == nullptr || start() != 0)
        return;
    m_started = true;
    unsigned devices = 0;
    count(&devices);
    for (unsigned index = 0; index < devices; ++index) {
        Device device = nullptr;
        char text[96];
        if (handle(index, &device) == 0 && name(device, text, sizeof text) == 0)
            m_devices.insert(QString::fromUtf8(text), device);
    }
}

NvidiaSensors::~NvidiaSensors()
{
    if (const auto stop = m_started ? function<NvmlCall>("nvmlShutdown") : nullptr)
        stop();
}

quint64 NvidiaSensors::memory(Device device) const
{
    NvmlMemory memory{};
    const auto read = function<NvmlMemoryInfo>("nvmlDeviceGetMemoryInfo");
    return read != nullptr && read(device, &memory) == 0 ? memory.total : 0;
}

GpuSensors NvidiaSensors::read(Device device) const
{
    unsigned temperature = 0, fan = 0, power = 0;
    if (const auto read = function<NvmlTemperature>("nvmlDeviceGetTemperature");
        read == nullptr || read(device, NVML_TEMPERATURE_GPU, &temperature) != 0)
        temperature = 0;
    if (const auto read = function<NvmlValue>("nvmlDeviceGetFanSpeed"); read == nullptr || read(device, &fan) != 0)
        fan = 0;
    // In milliwatts
    if (const auto read = function<NvmlValue>("nvmlDeviceGetPowerUsage"); read == nullptr || read(device, &power) != 0)
        power = 0;
    return {int(temperature), int(fan), power / 1000.0};
}

AmdSensors::AmdSensors()
    : m_library(loadDriverLibrary(L"atiadlxx.dll"))
{
    const auto create = m_library ? function<AdlCreate>("ADL2_Main_Control_Create") : nullptr;
    const auto count = m_library ? function<AdlCount>("ADL2_Adapter_NumberOfAdapters_Get") : nullptr;
    const auto active = m_library ? function<AdlActive>("ADL2_Adapter_Active_Get") : nullptr;
    if (create == nullptr || count == nullptr || active == nullptr || create(allocate, 1, &m_context) != 0) {
        m_context = nullptr;
        return;
    }
    int adapters = 0;
    count(m_context, &adapters);
    for (int adapter = 0; adapter < adapters; ++adapter) {
        int inUse = 0;
        if (active(m_context, adapter, &inUse) == 0 && inUse != 0)
            m_adapters.append(adapter);
    }
}

AmdSensors::~AmdSensors()
{
    if (const auto destroy = m_context ? function<AdlDestroy>("ADL2_Main_Control_Destroy") : nullptr)
        destroy(m_context);
}

GpuSensors AmdSensors::read(int adapter) const
{
    // Newer GPUs use Overdrive N and older ones Overdrive 5. Which of them is available depends on the driver.
    GpuSensors sensors;
    int millidegrees = 0;
    if (const auto read = function<AdlTemperatureN>("ADL2_OverdriveN_Temperature_Get");
        read != nullptr && read(m_context, adapter, 1, &millidegrees) == 0)
        sensors.temperature = millidegrees / 1000;
    AdlTemperature temperature{.size = sizeof temperature};
    if (const auto read = function<AdlTemperature5>("ADL2_Overdrive5_Temperature_Get");
        sensors.temperature == 0 && read != nullptr && read(m_context, adapter, 0, &temperature) == 0)
        sensors.temperature = temperature.temperature / 1000;
    AdlFanControl control{};
    if (const auto read = function<AdlFanN>("ADL2_OverdriveN_FanControl_Get");
        read != nullptr && read(m_context, adapter, &control) == 0)
        sensors.fan = control.currentSpeed;
    AdlFanSpeed fan{.size = sizeof fan, .type = ADL_FAN_SPEED_PERCENT};
    if (const auto read = function<AdlFan5>("ADL2_Overdrive5_FanSpeed_Get");
        sensors.fan == 0 && read != nullptr && read(m_context, adapter, 0, &fan) == 0)
        sensors.fan = fan.speed;
    return sensors;
}
