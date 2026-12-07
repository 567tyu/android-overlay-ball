#pragma once

#include <deque>
#include <string>
#include <vector>

/**
 * 触摸读取：直接读 /dev/input/event*（root 或 shell 身份）。
 *
 * 目标是「全安卓版本通用」，所以把各版本/各厂商的差异都做了兼容：
 *   - 设备发现：扫全部 event 节点，按 INPUT_PROP_DIRECT / ABS_MT / BTN_TOUCH 能力打分，
 *     同时打开所有候选触摸设备（主屏、副屏、折叠屏内外屏、手写笔都覆盖）；
 *   - 上报协议：MT 协议 B（ABS_MT_SLOT + TRACKING_ID）、协议 A（每帧重传 TRACKING_ID）、
 *     老式单点（BTN_TOUCH + ABS_X/Y）三种都能跑，主指 slot 自适应（不写死 slot 0）；
 *   - 坐标：按 EVIOCGABS 范围归一化，处理屏幕旋转、横竖轴交换；
 *   - 热插拔：inotify 监听 /dev/input，设备新增/删除自动重扫；
 *   - IO：poll 阻塞等待，有数据立刻返回，空闲不占 CPU；
 *   - 自愈：读出错自动重开设备，状态复位。
 */
class TouchReader
{
public:
    struct Event
    {
        int action; // 0 = down, 1 = move, 2 = up
        int x;
        int y;
    };

    bool Init();
    int Read(int screenWidth, int screenHeight, int theta, Event *out);
    /** 复位到"未按下"状态（防触摸卡死） */
    void ResetState();

    const char *DevicePath() const { return m_primary.empty() ? "" : m_primary.c_str(); }
    int DeviceCount() const { return (int)m_devs.size(); }
    const char *DeviceNames() const { return m_names.c_str(); }
    /** 当前采用的上报协议策略，如 "MT协议B · 1屏" */
    const char *Strategy() const { return m_strategy.c_str(); }

private:
    struct Dev
    {
        int fd = -1;
        std::string path;
        std::string name;
        int score = 0;

        int xMin = 0, xMax = 0, yMin = 0, yMax = 0;

        bool hasMt = false;
        bool hasLegacy = false;
        bool hasBtn = false;
        bool useLegacy = false;
        bool sawSlot = false;
        bool sawTracking = false;

        // 状态机（每个设备一份）
        int slot = 0;
        int primarySlot = -1;
        int rawX = 0, rawY = 0;
        bool down = false;
        bool pendingDown = false;
        bool pendingUp = false;
        bool moved = false;
        int errCount = 0;
    };

    std::vector<Dev> m_devs;
    std::deque<Event> m_queue;
    std::string m_names;
    std::string m_primary;
    int m_inotify = -1;
    int m_activeDev = -1;
    std::string m_strategy;
    int m_rounds = 4;
    int m_bufEvents = 64;

    void Scan();
    bool AddDevice(const char *path);
    void HandleEvent(Dev &d, const struct input_event &ev, int w, int h, int theta);
    void MapToScreen(const Dev &d, int screenWidth, int screenHeight, int theta, int *outX, int *outY) const;
    void Emit(Dev &d, int action, int w, int h, int theta);
    void RefreshNames();
};
