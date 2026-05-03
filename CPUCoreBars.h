// CPUCoreBars/CPUCoreBars.h - 性能优化版本
#pragma once
#include <windows.h>
#include <vector>
#include <Pdh.h>
// GDI+ headers must be included after windows.h
#include <gdiplus.h>
#include "PluginInterface.h"
#include "nvml.h"
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>

using namespace Gdiplus;

// =================================================================
// CPU Core Item - 优化版本
// =================================================================
class CCpuUsageItem : public IPluginItem
{
public:
    CCpuUsageItem(int core_index, bool is_e_core);
    virtual ~CCpuUsageItem();

    const wchar_t* GetItemName() const override;
    const wchar_t* GetItemId() const override;
    const wchar_t* GetItemLableText() const override;
    const wchar_t* GetItemValueText() const override;
    const wchar_t* GetItemValueSampleText() const override;
    bool IsCustomDraw() const override;
    int GetItemWidth() const override;
    void DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode) override;

    void SetUsage(double usage);

private:
    void DrawECoreSymbol(HDC hDC, const RECT& rect, bool dark_mode);

    // 新增：内联函数声明
    inline COLORREF CalculateBarColor(double usage) const;

    // 原有成员变量
    int m_core_index;
    double m_usage = 0.0;
    mutable std::mutex m_mtx;
    wchar_t m_item_name[32];
    wchar_t m_item_id[32];
    bool m_is_e_core;

    // 新增：静态字体缓存
    static HFONT s_symbolFont;
    static int s_fontRefCount;

    // 新增：GDI对象缓存
    mutable HBRUSH m_cachedBgBrush;
    mutable HBRUSH m_cachedBarBrush;
    mutable COLORREF m_lastBgColor;
    mutable COLORREF m_lastBarColor;
    mutable bool m_lastDarkMode;
};


// =================================================================
// GPU / System Error Combined Item - 优化版本
// =================================================================
class CNvidiaMonitorItem : public IPluginItem
{
public:
    CNvidiaMonitorItem();
    virtual ~CNvidiaMonitorItem();

    const wchar_t* GetItemName() const override;
    const wchar_t* GetItemId() const override;
    const wchar_t* GetItemLableText() const override;
    const wchar_t* GetItemValueText() const override;
    const wchar_t* GetItemValueSampleText() const override;

    bool IsCustomDraw() const override;
    int GetItemWidth() const override;
    void DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode) override;

    void SetValue(const wchar_t* value);
    void SetSystemErrorStatus(bool has_error);

private:
    // 新增：内联函数声明
    inline COLORREF CalculateTextColor(bool dark_mode, const wchar_t* current_value) const;

    // 原有成员变量
    wchar_t m_value_text[128];
    mutable wchar_t m_ret_buf[128];
    int m_width = 100;
    bool m_has_system_error = false;
    mutable std::mutex m_mtx;

    // 新增：Graphics对象缓存
    mutable Graphics* m_cachedGraphics;
    mutable HDC m_lastHdc;
};

// =================================================================
// Temperature Item (for CPU and GPU) - With Custom Colors
// =================================================================
class CTempMonitorItem : public IPluginItem
{
public:
    CTempMonitorItem(const wchar_t* name, const wchar_t* id, const wchar_t* label);
    virtual ~CTempMonitorItem() = default;

    const wchar_t* GetItemName() const override;
    const wchar_t* GetItemId() const override;
    const wchar_t* GetItemLableText() const override;
    const wchar_t* GetItemValueText() const override;
    const wchar_t* GetItemValueSampleText() const override;

    // Custom drawing overrides
    bool IsCustomDraw() const override;
    int GetItemWidth() const override;
    void DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode) override;

    void SetValue(int temp);

private:
    COLORREF GetTemperatureColor(int temp) const;

    wchar_t m_item_name[32];
    wchar_t m_item_id[32];
    wchar_t m_label[16];
    wchar_t m_value_text[32];
    mutable wchar_t m_ret_buf[32];
    int m_temp = 0;
    int m_width = 0;
    mutable std::mutex m_mtx;
};


// =================================================================
// Main Plugin Class - 优化版本
// =================================================================
class CCPUCoreBarsPlugin : public ITMPlugin
{
public:
    static CCPUCoreBarsPlugin& Instance();
    IPluginItem* GetItem(int index) override;
    void DataRequired() override;
    const wchar_t* GetInfo(PluginInfoIndex index) override;
    void OnMonitorInfo(const ITMPlugin::MonitorInfo& monitor_info) override;

private:
    CCPUCoreBarsPlugin();
    ~CCPUCoreBarsPlugin();
    CCPUCoreBarsPlugin(const CCPUCoreBarsPlugin&) = delete;
    CCPUCoreBarsPlugin& operator=(const CCPUCoreBarsPlugin&) = delete;

    // 原有函数
    void UpdateCpuUsage();
    void DetectCoreTypes();
    void InitNVML();
    void ShutdownNVML();
    void UpdateGpuLimitReason();
    void UpdateWheaErrorCount();
    void UpdateNvlddmkmErrorCount();

    // 新增：工作线程相关
    void StartWorker();
    void StopWorker();
    void WorkerLoop();

    // 新增：优化的事件日志查询函数
    DWORD QueryEventLogCount(LPCWSTR provider_name);

    // 成员变量
    std::vector<IPluginItem*> m_all_items;
    int m_num_cores;
    PDH_HQUERY m_query = nullptr;
    std::vector<PDH_HCOUNTER> m_counters;
    std::vector<BYTE> m_core_efficiency;
    CNvidiaMonitorItem* m_gpu_item = nullptr;
    bool m_nvml_initialized = false;
    HMODULE m_nvml_dll = nullptr;
    nvmlDevice_t m_nvml_device;
    int m_whea_error_count = 0;
    int m_nvlddmkm_error_count = 0;

    // 温度监控项
    CTempMonitorItem* m_cpu_temp_item = nullptr;
    CTempMonitorItem* m_gpu_temp_item = nullptr;
    int m_cpu_temp = 0;
    int m_gpu_temp = 0;

    ULONG_PTR m_gdiplusToken;

    decltype(nvmlInit_v2)* p_nvmlInit;
    decltype(nvmlShutdown)* p_nvmlShutdown;
    decltype(nvmlDeviceGetHandleByIndex_v2)* p_nvmlDeviceGetHandleByIndex;
    decltype(nvmlDeviceGetCurrentClocksThrottleReasons)* p_nvmlDeviceGetCurrentClocksThrottleReasons;

    // 事件日志查询缓存和频率控制
    DWORD m_cached_whea_count;
    DWORD m_cached_nvlddmkm_count;
    DWORD m_last_error_check_time;
    static const DWORD ERROR_CHECK_INTERVAL_MS = 300000; // 检查间隔

    DWORD m_last_cpu_update_time; // 新增：记录上次获取CPU使用率的时间

    // 工作线程变量
    std::thread m_worker;
    std::atomic<bool> m_stop{false};
    std::mutex m_cvMtx;
    std::condition_variable m_cv;
    bool m_data_requested{false};
};