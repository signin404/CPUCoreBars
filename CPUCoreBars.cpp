// CPUCoreBars/CPUCoreBars.cpp - 性能优化版本
#include "CPUCoreBars.h"
#include <string>
#include <PdhMsg.h>
#include <winevt.h>

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "wevtapi.lib")
#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

// =================================================================
// CCpuUsageItem implementation - 优化版本
// =================================================================

// 静态成员变量定义
HFONT CCpuUsageItem::s_symbolFont = nullptr;
int CCpuUsageItem::s_fontRefCount = 0;

CCpuUsageItem::CCpuUsageItem(int core_index, bool is_e_core)
    : m_core_index(core_index), m_is_e_core(is_e_core),
      m_cachedBgBrush(nullptr), m_cachedBarBrush(nullptr),
      m_lastBgColor(0), m_lastBarColor(0), m_lastDarkMode(false)
{
    // 初始化静态字体（只创建一次）
    if (s_symbolFont == nullptr) {
        s_symbolFont = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Symbol");
    }
    s_fontRefCount++;

    swprintf_s(m_item_name, L"CPU Core %d", m_core_index);
    swprintf_s(m_item_id, L"cpu_core_%d", m_core_index);
}

CCpuUsageItem::~CCpuUsageItem()
{
    // 清理缓存的画刷
    if (m_cachedBgBrush) DeleteObject(m_cachedBgBrush);
    if (m_cachedBarBrush) DeleteObject(m_cachedBarBrush);

    // 减少字体引用计数
    s_fontRefCount--;
    if (s_fontRefCount == 0 && s_symbolFont) {
        DeleteObject(s_symbolFont);
        s_symbolFont = nullptr;
    }
}

const wchar_t* CCpuUsageItem::GetItemName() const
{
    return m_item_name;
}

const wchar_t* CCpuUsageItem::GetItemId() const
{
    return m_item_id;
}

const wchar_t* CCpuUsageItem::GetItemLableText() const
{
    return L"";
}

const wchar_t* CCpuUsageItem::GetItemValueText() const
{
    return L"";
}

const wchar_t* CCpuUsageItem::GetItemValueSampleText() const
{
    return L"";
}

bool CCpuUsageItem::IsCustomDraw() const
{
    return true;
}

int CCpuUsageItem::GetItemWidth() const
{
    return 8;
}

void CCpuUsageItem::SetUsage(double usage)
{
    std::lock_guard<std::mutex> lk(m_mtx);
    m_usage = max(0.0, min(1.0, usage));
}

inline COLORREF CCpuUsageItem::CalculateBarColor(double usage) const
{
    // 高使用率优先显示（性能优化：重新排列条件优先级）
    if (usage >= 0.9) return RGB(217, 66, 53);  // 红色

    // 根据核心类型设置颜色
    if (m_is_e_core) {
        return RGB(246, 182, 78);  // E-Core
    }
    else {
        // 非 E-Core (P-Core)
        return (m_core_index % 2 == 0) ? RGB(118, 202, 83) : RGB(38, 160, 218); // 偶数核心: 绿色, 奇数核心: 蓝色
    }
}

void CCpuUsageItem::DrawECoreSymbol(HDC hDC, const RECT& rect, bool dark_mode)
{
    COLORREF icon_color = dark_mode ? RGB(255, 255, 255) : RGB(0, 0, 0);
    SetTextColor(hDC, icon_color);
    SetBkMode(hDC, TRANSPARENT);
    const wchar_t* symbol = L"\u2618";

    // 使用缓存的静态字体
    if (s_symbolFont) {
        HGDIOBJ hOldFont = SelectObject(hDC, s_symbolFont);
        DrawTextW(hDC, symbol, -1, (LPRECT)&rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hDC, hOldFont);
    }
}

void CCpuUsageItem::DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode)
{
    HDC dc = (HDC)hDC;
    RECT rect = { x, y, x + w, y + h };

    double usage = 0.0;
    {
        std::lock_guard<std::mutex> lk(m_mtx);
        usage = m_usage;
    }

    // 使用缓存的背景画刷
    COLORREF bg_color = dark_mode ? RGB(32, 32, 32) : RGB(255, 255, 255);
    if (!m_cachedBgBrush || m_lastBgColor != bg_color || m_lastDarkMode != dark_mode) {
        if (m_cachedBgBrush) DeleteObject(m_cachedBgBrush);
        m_cachedBgBrush = CreateSolidBrush(bg_color);
        m_lastBgColor = bg_color;
        m_lastDarkMode = dark_mode;
    }
    FillRect(dc, &rect, m_cachedBgBrush);

    // 计算条形图颜色
    COLORREF bar_color = CalculateBarColor(usage);

    // 使用缓存的条形画刷
    if (!m_cachedBarBrush || m_lastBarColor != bar_color) {
        if (m_cachedBarBrush) DeleteObject(m_cachedBarBrush);
        m_cachedBarBrush = CreateSolidBrush(bar_color);
        m_lastBarColor = bar_color;
    }

    int bar_height = static_cast<int>(h * usage);
    if (bar_height > 0) {
        RECT bar_rect = { x, y + (h - bar_height), x + w, y + h };
        FillRect(dc, &bar_rect, m_cachedBarBrush);
    }

    if (m_is_e_core) {
        DrawECoreSymbol(dc, rect, dark_mode);
    }
}


// =================================================================
// CNvidiaMonitorItem implementation - 优化版本
// =================================================================
CNvidiaMonitorItem::CNvidiaMonitorItem()
    : m_cachedGraphics(nullptr), m_lastHdc(nullptr)
{
    wcscpy_s(m_value_text, L"N/A");
    wcscpy_s(m_ret_buf, L"N/A");

    HDC hdc = GetDC(NULL);
    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

    const wchar_t* sample_value = GetItemValueSampleText();
    SIZE value_size;
    GetTextExtentPoint32W(hdc, sample_value, (int)wcslen(sample_value), &value_size);

    m_width = 18 + 4 + value_size.cx;

    SelectObject(hdc, hOldFont);
    ReleaseDC(NULL, hdc);
}

CNvidiaMonitorItem::~CNvidiaMonitorItem()
{
    if (m_cachedGraphics) {
        delete m_cachedGraphics;
    }
}

const wchar_t* CNvidiaMonitorItem::GetItemName() const
{
    return L"GPU/WHEA";
}

const wchar_t* CNvidiaMonitorItem::GetItemId() const
{
    return L"gpu_system_status";
}

const wchar_t* CNvidiaMonitorItem::GetItemLableText() const
{
    return L"";
}

const wchar_t* CNvidiaMonitorItem::GetItemValueText() const
{
    std::lock_guard<std::mutex> lk(m_mtx);
    wcscpy_s(m_ret_buf, m_value_text);
    return m_ret_buf;
}

const wchar_t* CNvidiaMonitorItem::GetItemValueSampleText() const
{
    return L"宽度";
}

bool CNvidiaMonitorItem::IsCustomDraw() const
{
    return true;
}

int CNvidiaMonitorItem::GetItemWidth() const
{
    return m_width;
}

inline COLORREF CNvidiaMonitorItem::CalculateTextColor(bool dark_mode, const wchar_t* current_value) const
{
    if (wcscmp(current_value, L"过热") == 0) return RGB(217, 66, 53);
    if (wcscmp(current_value, L"功耗") == 0) return RGB(246, 182, 78);
    return dark_mode ? RGB(255, 255, 255) : RGB(0, 0, 0);
}

void CNvidiaMonitorItem::DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode)
{
    HDC dc = (HDC)hDC;

    const int LEFT_MARGIN = 2;
    int icon_size = min(w, h) - 2;
    int icon_y_offset = (h - icon_size) / 2;

    bool has_error;
    wchar_t value_text[128];
    {
        std::lock_guard<std::mutex> lk(m_mtx);
        has_error = m_has_system_error;
        wcscpy_s(value_text, m_value_text);
    }

    // 缓存Graphics对象
    if (!m_cachedGraphics || m_lastHdc != dc) {
        if (m_cachedGraphics) delete m_cachedGraphics;
        m_cachedGraphics = new Graphics(dc);
        m_cachedGraphics->SetSmoothingMode(SmoothingModeAntiAlias);
        m_lastHdc = dc;
    }

    // 使用缓存的Graphics对象绘制圆形
    Color circle_color = has_error ? Color(217, 66, 53) : Color(118, 202, 83);
    SolidBrush circle_brush(circle_color);
    m_cachedGraphics->FillEllipse(&circle_brush,
        x + LEFT_MARGIN, y + icon_y_offset, icon_size, icon_size);

    // --- 绘制文本 ---
    RECT text_rect = { x + LEFT_MARGIN + icon_size + 4, y, x + w, y + h };
    COLORREF value_text_color = CalculateTextColor(dark_mode, value_text);

    SetTextColor(dc, value_text_color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, value_text, -1, &text_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void CNvidiaMonitorItem::SetValue(const wchar_t* value)
{
    std::lock_guard<std::mutex> lk(m_mtx);
    wcscpy_s(m_value_text, value);
}

void CNvidiaMonitorItem::SetSystemErrorStatus(bool has_error)
{
    std::lock_guard<std::mutex> lk(m_mtx);
    m_has_system_error = has_error;
}

// =================================================================
// CTempMonitorItem implementation - With Custom Colors
// =================================================================
CTempMonitorItem::CTempMonitorItem(const wchar_t* name, const wchar_t* id, const wchar_t* label)
{
    wcscpy_s(m_item_name, name);
    wcscpy_s(m_item_id, id);
    wcscpy_s(m_label, label);
    wcscpy_s(m_value_text, L"N/A");
    wcscpy_s(m_ret_buf, L"N/A");

    // Calculate width
    HDC hdc = GetDC(NULL);
    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

    SIZE label_size, value_size;
    GetTextExtentPoint32W(hdc, m_label, (int)wcslen(m_label), &label_size);
    GetTextExtentPoint32W(hdc, GetItemValueSampleText(), (int)wcslen(GetItemValueSampleText()), &value_size);

    m_width = value_size.cx; // 4 pixels for padding

    SelectObject(hdc, hOldFont);
    ReleaseDC(NULL, hdc);
}

const wchar_t* CTempMonitorItem::GetItemName() const
{
    return m_item_name;
}

const wchar_t* CTempMonitorItem::GetItemId() const
{
    return m_item_id;
}

const wchar_t* CTempMonitorItem::GetItemLableText() const
{
    return m_label;
}

const wchar_t* CTempMonitorItem::GetItemValueText() const
{
    std::lock_guard<std::mutex> lk(m_mtx);
    wcscpy_s(m_ret_buf, m_value_text);
    return m_ret_buf;
}

const wchar_t* CTempMonitorItem::GetItemValueSampleText() const
{
    return L"99°C";
}

bool CTempMonitorItem::IsCustomDraw() const
{
    return true;
}

int CTempMonitorItem::GetItemWidth() const
{
    return m_width;
}

void CTempMonitorItem::SetValue(int temp)
{
    std::lock_guard<std::mutex> lk(m_mtx);
    m_temp = temp;
    if (temp > 0)
        swprintf_s(m_value_text, L"%d°C", temp);
    else
        wcscpy_s(m_value_text, L"N/A");
}

COLORREF CTempMonitorItem::GetTemperatureColor(int temp) const
{
    if (temp >= 80) return RGB(217, 66, 53); // Red
    if (temp >= 70) return RGB(246, 182, 78); // Orange
    return RGB(118, 202, 83);                  // Green
}

void CTempMonitorItem::DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode)
{
    HDC dc = (HDC)hDC;
    RECT rect = { x, y, x + w, y + h };

    int temp;
    wchar_t value_text[32];
    {
        std::lock_guard<std::mutex> lk(m_mtx);
        temp = m_temp;
        wcscpy_s(value_text, m_value_text);
    }

    // Draw background
    HBRUSH bg_brush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(dc, &rect, bg_brush);
    DeleteObject(bg_brush);

    SetBkMode(dc, TRANSPARENT);

    // Draw label
    COLORREF label_color = dark_mode ? RGB(255, 255, 255) : RGB(0, 0, 0);
    SetTextColor(dc, label_color);
    RECT label_rect = rect;
    DrawTextW(dc, m_label, -1, &label_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Draw value
    COLORREF value_color = (temp > 0) ? GetTemperatureColor(temp) : label_color;
    SetTextColor(dc, value_color);
    RECT value_rect = rect;
    DrawTextW(dc, value_text, -1, &value_rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}


// =================================================================
// CCPUCoreBarsPlugin implementation - 优化版本
// =================================================================
CCPUCoreBarsPlugin& CCPUCoreBarsPlugin::Instance()
{
    static CCPUCoreBarsPlugin instance;
    return instance;
}

CCPUCoreBarsPlugin::CCPUCoreBarsPlugin()
    : m_cached_whea_count(0), m_cached_nvlddmkm_count(0), m_last_error_check_time(0), m_last_cpu_update_time(0)
{
    GdiplusStartupInput gdiplusStartupInput;
    GdiplusStartup(&m_gdiplusToken, &gdiplusStartupInput, NULL);

    SYSTEM_INFO sys_info;
    GetSystemInfo(&sys_info);
    m_num_cores = sys_info.dwNumberOfProcessors;
    DetectCoreTypes();
    for (int i = 0; i < m_num_cores; ++i)
    {
        bool is_e_core = (m_core_efficiency[i] == 0);
        m_all_items.push_back(new CCpuUsageItem(i, is_e_core));
    }

    InitNVML();

    // 创建并添加温度监控项
    if (m_gpu_item) m_all_items.push_back(m_gpu_item);
    m_cpu_temp_item = new CTempMonitorItem(L"CPU温度(动态颜色)", L"cpu_temp", L"");
    m_all_items.push_back(m_cpu_temp_item);
    m_gpu_temp_item = new CTempMonitorItem(L"GPU温度(动态颜色)", L"gpu_temp", L"");
    m_all_items.push_back(m_gpu_temp_item);

    StartWorker();
}

CCPUCoreBarsPlugin::~CCPUCoreBarsPlugin()
{
    StopWorker();

    for (auto item : m_all_items) delete item;
    ShutdownNVML();
    GdiplusShutdown(m_gdiplusToken);
}

IPluginItem* CCPUCoreBarsPlugin::GetItem(int index)
{
    if (index >= 0 && static_cast<size_t>(index) < m_all_items.size()) {
        return m_all_items[index];
    }
    return nullptr;
}

void CCPUCoreBarsPlugin::DataRequired()
{
    // 更新温度项的文本
    if (m_cpu_temp_item) m_cpu_temp_item->SetValue(m_cpu_temp);
    if (m_gpu_temp_item) m_gpu_temp_item->SetValue(m_gpu_temp);

    // 唤醒工作线程
    {
        std::lock_guard<std::mutex> lk(m_cvMtx);
        m_data_requested = true;
    }
    m_cv.notify_all();
}

void CCPUCoreBarsPlugin::StartWorker()
{
    if (m_worker.joinable()) return;
    m_stop.store(false);
    m_worker = std::thread(&CCPUCoreBarsPlugin::WorkerLoop, this);
}

void CCPUCoreBarsPlugin::StopWorker()
{
    m_stop.store(true);
    m_cv.notify_all();
    if (m_worker.joinable()) m_worker.detach();
}

void CCPUCoreBarsPlugin::WorkerLoop()
{
    // 初始化 COM，某些 PDH 计数器和 EvtQuery 依赖 COM 环境
    // 在后台线程中如果不初始化 COM，可能会导致获取数据失败或出现异常值
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // PDH 查询必须在调用它的同一线程中创建和管理
    if (PdhOpenQuery(nullptr, 0, &m_query) == ERROR_SUCCESS) {
        m_counters.resize(m_num_cores);
        for (int i = 0; i < m_num_cores; ++i) {
            wchar_t counter_path[128];
            swprintf_s(counter_path, L"\\Processor(%d)\\%% Processor Time", i);
            PdhAddCounterW(m_query, counter_path, 0, &m_counters[i]);
        }
        PdhCollectQueryData(m_query);
    }

    while (!m_stop.load()) {
        {
            std::unique_lock<std::mutex> lk(m_cvMtx);
            // 仅等待 DataRequired 唤醒，移除超时机制以避免与主程序的定时器发生竞争
            m_cv.wait(lk, [this]{ return m_stop.load() || m_data_requested; });
            m_data_requested = false;
        }

        if (m_stop.load()) break;

        UpdateCpuUsage();
        UpdateGpuLimitReason();

        DWORD current_time = GetTickCount();
        if (current_time - m_last_error_check_time > ERROR_CHECK_INTERVAL_MS || m_last_error_check_time == 0) {
            UpdateWheaErrorCount();
            UpdateNvlddmkmErrorCount();
            m_last_error_check_time = current_time;
        }

        if (m_gpu_item) {
            bool has_error = (m_cached_whea_count > 0 || m_cached_nvlddmkm_count > 0);
            m_gpu_item->SetSystemErrorStatus(has_error);
        }
    }

    // 退出线程前清理 PDH
    if (m_query) {
        PdhCloseQuery(m_query);
        m_query = nullptr;
    }

    // 清理 COM
    if (SUCCEEDED(hrCom)) {
        CoUninitialize();
    }
}

void CCPUCoreBarsPlugin::OnMonitorInfo(const ITMPlugin::MonitorInfo& monitor_info)
{
    // 从主程序获取温度信息
    m_cpu_temp = monitor_info.cpu_temperature;
    m_gpu_temp = monitor_info.gpu_temperature;
}

const wchar_t* CCPUCoreBarsPlugin::GetInfo(PluginInfoIndex index)
{
    switch (index) {
    case TMI_NAME: return L"性能/错误监控";
    case TMI_DESCRIPTION: return L"CPU核心条形图/GPU受限&错误/WHEA错误";
    case TMI_AUTHOR: return L"Your Name";
    case TMI_COPYRIGHT: return L"Copyright (C) 2025";
    case TMI_URL: return L"";
    case TMI_VERSION: return L"3.8.0";
    default: return L"";
    }
}

void CCPUCoreBarsPlugin::InitNVML()
{
    m_nvml_dll = LoadLibrary(L"nvml.dll");
    if (!m_nvml_dll) return;

    p_nvmlInit = (decltype(p_nvmlInit))GetProcAddress(m_nvml_dll, "nvmlInit_v2");
    p_nvmlShutdown = (decltype(p_nvmlShutdown))GetProcAddress(m_nvml_dll, "nvmlShutdown");
    p_nvmlDeviceGetHandleByIndex = (decltype(p_nvmlDeviceGetHandleByIndex))GetProcAddress(m_nvml_dll, "nvmlDeviceGetHandleByIndex_v2");
    p_nvmlDeviceGetCurrentClocksThrottleReasons = (decltype(p_nvmlDeviceGetCurrentClocksThrottleReasons))GetProcAddress(m_nvml_dll, "nvmlDeviceGetCurrentClocksThrottleReasons");

    if (!p_nvmlInit || !p_nvmlShutdown || !p_nvmlDeviceGetHandleByIndex || !p_nvmlDeviceGetCurrentClocksThrottleReasons) {
        ShutdownNVML();
        return;
    }
    if (p_nvmlInit() != NVML_SUCCESS) {
        ShutdownNVML();
        return;
    }
    if (p_nvmlDeviceGetHandleByIndex(0, &m_nvml_device) != NVML_SUCCESS) {
        ShutdownNVML();
        return;
    }
    m_nvml_initialized = true;
    m_gpu_item = new CNvidiaMonitorItem();
}

void CCPUCoreBarsPlugin::ShutdownNVML()
{
    if (m_nvml_initialized && p_nvmlShutdown) {
        p_nvmlShutdown();
    }
    if (m_nvml_dll) {
        FreeLibrary(m_nvml_dll);
    }
    m_nvml_initialized = false;
    m_nvml_dll = nullptr;
}

void CCPUCoreBarsPlugin::UpdateGpuLimitReason()
{
    if (!m_nvml_initialized || !m_gpu_item) return;

    unsigned long long reasons = 0;
    if (p_nvmlDeviceGetCurrentClocksThrottleReasons(m_nvml_device, &reasons) == NVML_SUCCESS) {
        if (reasons & nvmlClocksThrottleReasonHwThermalSlowdown) { m_gpu_item->SetValue(L"过热"); }
        else if (reasons & nvmlClocksThrottleReasonSwThermalSlowdown) { m_gpu_item->SetValue(L"过热"); }
        else if (reasons & nvmlClocksThrottleReasonHwPowerBrakeSlowdown) { m_gpu_item->SetValue(L"功耗"); }
        else if (reasons & nvmlClocksThrottleReasonSwPowerCap) { m_gpu_item->SetValue(L"功耗"); }
        else if (reasons & nvmlClocksThrottleReasonGpuIdle) { m_gpu_item->SetValue(L"空闲"); }
        else if (reasons == nvmlClocksThrottleReasonApplicationsClocksSetting) { m_gpu_item->SetValue(L"无限"); }
        else { m_gpu_item->SetValue(L"无"); }
    } else {
        m_gpu_item->SetValue(L"错误");
    }
}

void CCPUCoreBarsPlugin::UpdateCpuUsage()
{
    if (!m_query) return;

    // 限制 PDH 采集频率，最小间隔设为 800ms。
    // 间隔过短会导致 PDH 计算速率时出现除零错误或精度溢出（表现为 100%）
    DWORD current_time = GetTickCount();
    if (m_last_cpu_update_time != 0 && current_time - m_last_cpu_update_time < 800) {
        return; 
    }
    m_last_cpu_update_time = current_time;

    if (PdhCollectQueryData(m_query) == ERROR_SUCCESS) {
        for (int i = 0; i < m_num_cores; ++i) {
            PDH_FMT_COUNTERVALUE value;
            if (PdhGetFormattedCounterValue(m_counters[i], PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS) {
                if(auto cpu_item = dynamic_cast<CCpuUsageItem*>(m_all_items[i])) {
                    cpu_item->SetUsage(value.doubleValue / 100.0);
                }
            }
            // 移除 else 分支：如果获取失败（如间隔过短导致计算失败），
            // 保留上一次的有效值，而不是强行归零，避免画面闪烁为 0%。
        }
    }
}

void CCPUCoreBarsPlugin::DetectCoreTypes()
{
    m_core_efficiency.assign(m_num_cores, 1);
    DWORD length = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return;

    std::vector<char> buffer(length);
    PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX proc_info = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buffer.data();
    if (!GetLogicalProcessorInformationEx(RelationProcessorCore, proc_info, &length)) return;

    char* ptr = buffer.data();
    while (ptr < buffer.data() + length) {
        PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX current_info = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)ptr;
        if (current_info->Relationship == RelationProcessorCore) {
            BYTE efficiency = current_info->Processor.EfficiencyClass;
            for (int i = 0; i < current_info->Processor.GroupCount; ++i) {
                KAFFINITY mask = current_info->Processor.GroupMask[i].Mask;
                for (int j = 0; j < sizeof(KAFFINITY) * 8; ++j) {
                    if ((mask >> j) & 1) {
                        int logical_proc_index = j;
                        if (logical_proc_index < m_num_cores) {
                            m_core_efficiency[logical_proc_index] = efficiency;
                        }
                    }
                }
            }
        }
        ptr += current_info->Size;
    }
}

// 优化的事件日志查询函数
DWORD CCPUCoreBarsPlugin::QueryEventLogCount(LPCWSTR provider_name)
{
    // 使用更高效的查询字符串
    wchar_t query[256];
    swprintf_s(query,
        L"*[System[Provider[@Name='%s'] and TimeCreated[timediff(@SystemTime) <= 86400000]]]",
        provider_name);

    EVT_HANDLE hResults = EvtQuery(NULL, L"System", query,
        EvtQueryChannelPath | EvtQueryReverseDirection);
    if (hResults == NULL) return 0;

    DWORD total_count = 0;
    EVT_HANDLE hEvents[256]; // 增大批处理大小
    DWORD returned = 0;

    while (EvtNext(hResults, ARRAYSIZE(hEvents), hEvents, 1000, 0, &returned)) {
        total_count += returned;
        // 批量关闭事件句柄
        for (DWORD i = 0; i < returned; i++) {
            EvtClose(hEvents[i]);
        }
    }

    EvtClose(hResults);
    return total_count;
}

void CCPUCoreBarsPlugin::UpdateWheaErrorCount()
{
    m_cached_whea_count = QueryEventLogCount(L"WHEA-Logger");
    m_whea_error_count = m_cached_whea_count;
}

void CCPUCoreBarsPlugin::UpdateNvlddmkmErrorCount()
{
    m_cached_nvlddmkm_count = QueryEventLogCount(L"nvlddmkm");
    m_nvlddmkm_error_count = m_cached_nvlddmkm_count;
}

extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance()
{
    return &CCPUCoreBarsPlugin::Instance();
}