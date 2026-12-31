#pragma once

#include "win/windows.h"

#include <QHash>
#include <QList>
#include <QString>

#include <memory>

// Values that are only available from the driver of the GPU
struct GpuSensors
{
    // In °C
    int temperature = 0;
    // In percent
    int fan = 0;
    // In watts. Only available for NVIDIA.
    double power = 0;
};

struct FreeModule
{
    using pointer = HMODULE;
    void operator()(HMODULE module) const { FreeLibrary(module); }
};
using Module = std::unique_ptr<HMODULE, FreeModule>;

// Uses the NVIDIA Management Library (NVML), which is installed with the driver
class NvidiaSensors
{
public:
    using Device = void *;

    NvidiaSensors();
    ~NvidiaSensors();
    Q_DISABLE_COPY_MOVE(NvidiaSensors)

    // Returns null if there is no GPU with this name
    Device device(const QString &name) const { return m_devices.value(name); }
    // In bytes, or 0 if it is unknown
    quint64 memory(Device device) const;
    GpuSensors read(Device device) const;

private:
    template<typename Function>
    Function function(const char *name) const
    {
        return reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(m_library.get(), name)));
    }

    Module m_library;
    bool m_started = false;
    QHash<QString, Device> m_devices;
};

// Uses the AMD Display Library (ADL), which is installed with the driver
class AmdSensors
{
public:
    AmdSensors();
    ~AmdSensors();
    Q_DISABLE_COPY_MOVE(AmdSensors)

    // The indices of the active adapters, in the order of Windows
    QList<int> adapters() const { return m_adapters; }
    GpuSensors read(int adapter) const;

private:
    template<typename Function>
    Function function(const char *name) const
    {
        return reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(m_library.get(), name)));
    }

    Module m_library;
    void *m_context = nullptr;
    QList<int> m_adapters;
};
