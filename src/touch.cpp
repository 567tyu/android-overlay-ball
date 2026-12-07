#include "touch.h"

#include "sysinfo.h"

#include <android/log.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#define LOG_TAG "ImGuiCN"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace
{
    bool TestBit(const unsigned char *buf, int bit)
    {
        return (buf[bit >> 3] & (1 << (bit & 7))) != 0;
    }

    bool NameLooksLikeTouch(const char *name)
    {
        if (!name || !*name)
            return false;
        static const char *keys[] = {
            "touch", "ts", "tp", "goodix", "fts", "synaptics", "syn", "elan",
            "hycon", "novatek", "ilitek", "focaltech", "gt9", "atmel", "melfas",
            "stmpe", "sec_touch", "sec_touchscreen", "touchscreen", "digitizer",
            "msm_touch", "nt36", "himax"};
        std::string lower;
        for (const char *p = name; *p; ++p)
            lower.push_back((char)tolower((unsigned char)*p));
        for (const char *k : keys)
            if (lower.find(k) != std::string::npos)
                return true;
        return false;
    }

    void ReadAbsRange(int fd, int code, int *mn, int *mx)
    {
        struct input_absinfo info{};
        if (ioctl(fd, EVIOCGABS(code), &info) == 0)
        {
            *mn = info.minimum;
            *mx = info.maximum;
        }
    }
} // namespace

bool TouchReader::AddDevice(const char *path)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return false;

    unsigned char absBits[ABS_MAX / 8 + 2] = {0};
    unsigned char keyBits[KEY_MAX / 8 + 2] = {0};
    unsigned char propBits[INPUT_PROP_MAX / 8 + 2] = {0};
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits);
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits);
    ioctl(fd, EVIOCGPROP(sizeof(propBits)), propBits);

    const bool hasMt = TestBit(absBits, ABS_MT_POSITION_X) && TestBit(absBits, ABS_MT_POSITION_Y);
    const bool hasLegacy = TestBit(absBits, ABS_X) && TestBit(absBits, ABS_Y);
    const bool hasBtn = TestBit(keyBits, BTN_TOUCH) || TestBit(keyBits, BTN_TOOL_FINGER);
    const bool direct = TestBit(propBits, INPUT_PROP_DIRECT);

    // 既没有多点、也没有"单点坐标 + 按键"的节点不是触摸屏（gpio-keys、传感器等）
    if (!hasMt && !(hasLegacy && hasBtn))
    {
        close(fd);
        return false;
    }

    char name[96] = {0};
    ioctl(fd, EVIOCGNAME(sizeof(name)), name);

    int score = 0;
    if (direct)
        score += 200; // 内核明确标记"直接输入设备"（触摸屏）
    if (hasMt)
        score += 100; // 多点协议，最可靠
    if (hasBtn)
        score += 40;
    if (hasLegacy)
        score += 20;
    if (NameLooksLikeTouch(name))
        score += 30;
    if (TestBit(keyBits, BTN_STYLUS))
        score -= 10; // 手写笔通常与触屏重复上报，优先级降低
    if (!direct && !NameLooksLikeTouch(name))
    {
        // Android 10 起驱动基本都会标 INPUT_PROP_DIRECT；没标又不叫触屏的多半是
        // 摇杆 / 加速度计 / 距离感应，压低分值
        score -= (sysinfo::Get().sdk >= 29 ? 80 : 30);
    }

    if (score < 30)
    {
        close(fd);
        return false;
    }

    Dev d;
    d.fd = fd;
    d.path = path;
    d.name = name[0] ? name : path;
    d.score = score;
    d.hasMt = hasMt;
    d.hasLegacy = hasLegacy;
    d.hasBtn = hasBtn;
    d.useLegacy = !hasMt;

    ReadAbsRange(fd, hasMt ? ABS_MT_POSITION_X : ABS_X, &d.xMin, &d.xMax);
    ReadAbsRange(fd, hasMt ? ABS_MT_POSITION_Y : ABS_Y, &d.yMin, &d.yMax);
    if (d.xMax <= d.xMin)
        d.xMax = d.xMin + 1;
    if (d.yMax <= d.yMin)
        d.yMax = d.yMin + 1;

    LOGI("触摸候选: %s  %s  score=%d  x[%d,%d] y[%d,%d] MT=%d DIRECT=%d",
         path, d.name.c_str(), score, d.xMin, d.xMax, d.yMin, d.yMax, (int)hasMt, (int)direct);

    m_devs.push_back(d);
    std::sort(m_devs.begin(), m_devs.end(), [](const Dev &a, const Dev &b)
              { return a.score > b.score; });
    return true;
}

void TouchReader::Scan()
{
    DIR *dir = opendir("/dev/input");
    if (!dir)
        return;

    std::vector<std::string> seen;
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        if (strncmp(entry->d_name, "event", 5) != 0)
            continue;
        seen.push_back(std::string("/dev/input/") + entry->d_name);
    }
    closedir(dir);

    // 先清掉已经消失的设备
    for (size_t i = 0; i < m_devs.size();)
    {
        if (access(m_devs[i].path.c_str(), F_OK) != 0)
        {
            if (m_devs[i].fd >= 0)
                close(m_devs[i].fd);
            m_devs.erase(m_devs.begin() + i);
            continue;
        }
        ++i;
    }

    for (const std::string &p : seen)
    {
        bool known = false;
        for (const Dev &d : m_devs)
            if (d.path == p) { known = true; break; }
        if (!known)
            AddDevice(p.c_str());
    }

    RefreshNames();
}

void TouchReader::RefreshNames()
{
    m_names.clear();
    for (size_t i = 0; i < m_devs.size(); ++i)
    {
        if (i >= 2) { m_names += "…"; break; }
        if (i)
            m_names += ", ";
        m_names += m_devs[i].name;
    }
    m_primary = m_devs.empty() ? "" : m_devs[0].name;
}

bool TouchReader::Init()
{
    for (Dev &d : m_devs)
        if (d.fd >= 0)
            close(d.fd);
    m_devs.clear();
    m_queue.clear();
    m_activeDev = -1;

    const sysinfo::Info &si = sysinfo::Get();
    // 新旧内核/报点率差异：老机缓冲小、少读几轮；新机 240Hz 高报点率，多读几轮
    if (si.sdk >= 31)
    {
        m_rounds = 8;
        m_bufEvents = 64;
    }
    else if (si.sdk <= 22)
    {
        m_rounds = 2;
        m_bufEvents = 32;
    }
    else
    {
        m_rounds = 4;
        m_bufEvents = 64;
    }

    Scan();

    {
        bool anyMt = false, anyLegacy = false;
        for (const Dev &d : m_devs)
        {
            anyMt = anyMt || d.hasMt;
            anyLegacy = anyLegacy || !d.hasMt;
        }
        std::string s;
        if (anyMt)
            s = si.sdk >= 26 ? "MT协议B" : "MT协议A/B自适应";
        else if (anyLegacy)
            s = "单点协议";
        else
            s = "未知";
        if (!m_devs.empty())
        {
            char c[24];
            snprintf(c, sizeof(c), " · %d屏", (int)m_devs.size());
            s += c;
        }
        m_strategy = s;
        LOGI("触摸策略: %s（SDK %d，读取 %d 轮）", m_strategy.c_str(), si.sdk, m_rounds);
    }

    if (m_inotify < 0)
    {
        m_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (m_inotify >= 0)
            inotify_add_watch(m_inotify, "/dev/input", IN_CREATE | IN_ATTRIB | IN_DELETE);
    }

    if (m_devs.empty())
    {
        LOGE("没有找到触摸设备（需 root / 需能读 /dev/input）");
        fprintf(stderr, "[!] 没有找到触摸设备（需 root）\n");
        return false;
    }
    LOGI("触摸设备 %d 个: %s", (int)m_devs.size(), m_names.c_str());
    fprintf(stderr, "[*] 触摸设备 %d 个: %s\n", (int)m_devs.size(), m_names.c_str());
    return true;
}

void TouchReader::MapToScreen(const Dev &d, int screenWidth, int screenHeight, int theta, int *outX, int *outY) const
{
    float xSpan = (float)(d.xMax - d.xMin);
    float ySpan = (float)(d.yMax - d.yMin);
    if (xSpan <= 0)
        xSpan = 1;
    if (ySpan <= 0)
        ySpan = 1;

    float fx = ((float)d.rawX - d.xMin) / xSpan;
    float fy = ((float)d.rawY - d.yMin) / ySpan;
    fx = fmaxf(0.0f, fminf(1.0f, fx));
    fy = fmaxf(0.0f, fminf(1.0f, fy));

    float px = fx, py = fy;

    if (theta == 90 || theta == 270)
    {
        px = theta == 90 ? fy : 1.0f - fy;
        py = theta == 90 ? 1.0f - fx : fx;
    }
    else
    {
        if (theta == 180)
        {
            px = 1.0f - fx;
            py = 1.0f - fy;
        }
        const bool rawLandscape = xSpan > ySpan;
        const bool screenLandscape = screenWidth > screenHeight;
        if (rawLandscape != screenLandscape && screenWidth != screenHeight)
        {
            float tmp = px;
            px = py;
            py = tmp;
        }
    }

    *outX = (int)(px * screenWidth);
    *outY = (int)(py * screenHeight);
}

void TouchReader::Emit(Dev &d, int action, int w, int h, int theta)
{
    const int idx = (int)(&d - m_devs.data());
    if (action == 0)
    {
        if (m_activeDev >= 0 && m_activeDev != idx)
            return; // 另一块屏 / 手写笔正在按着，忽略，避免双重点击
        m_activeDev = idx;
    }

    Event e{};
    MapToScreen(d, w, h, theta, &e.x, &e.y);
    e.action = action;
    if (m_queue.size() > 256)
        m_queue.clear();
    m_queue.push_back(e);

    if (action == 2 && m_activeDev == idx)
        m_activeDev = -1;
}

void TouchReader::HandleEvent(Dev &d, const struct input_event &ev, int w, int h, int theta)
{
    if (ev.type == EV_ABS)
    {
        switch (ev.code)
        {
        case ABS_MT_SLOT:
            d.slot = ev.value;
            d.sawSlot = true;
            d.useLegacy = false;
            break;

        case ABS_MT_TRACKING_ID:
            d.sawTracking = true;
            d.useLegacy = false;
            if (ev.value >= 0)
            {
                // 主指：第一个报下压的 slot 就是主指，不假定是 slot 0
                if (d.primarySlot < 0)
                {
                    d.primarySlot = d.slot;
                    d.down = true;
                    d.pendingDown = true;
                }
                else if (d.slot == d.primarySlot && !d.down)
                {
                    d.down = true;
                    d.pendingDown = true;
                }
            }
            else
            {
                if (d.primarySlot < 0 || d.slot == d.primarySlot)
                {
                    d.primarySlot = -1;
                    if (d.down)
                    {
                        d.down = false;
                        d.pendingUp = true;
                    }
                }
            }
            break;

        case ABS_MT_POSITION_X:
            if (d.primarySlot < 0 || d.slot == d.primarySlot)
            {
                d.rawX = ev.value;
                if (d.down && !d.pendingDown)
                    d.moved = true;
            }
            break;

        case ABS_MT_POSITION_Y:
            if (d.primarySlot < 0 || d.slot == d.primarySlot)
            {
                d.rawY = ev.value;
                if (d.down && !d.pendingDown)
                    d.moved = true;
            }
            break;

        case ABS_X:
            d.rawX = ev.value;
            if (d.down && !d.pendingDown)
                d.moved = true;
            break;

        case ABS_Y:
            d.rawY = ev.value;
            if (d.down && !d.pendingDown)
                d.moved = true;
            break;

        default:
            break;
        }
    }
    else if (ev.type == EV_KEY)
    {
        if (ev.code == BTN_TOUCH || ev.code == BTN_TOOL_FINGER)
        {
            // 已经上报过 TRACKING_ID 的设备，按下抬起以 MT 为准
            if (d.hasMt && d.sawTracking)
                return;

            if (ev.value == 1)
            {
                if (!d.down)
                {
                    d.down = true;
                    d.pendingDown = true;
                }
            }
            else if (ev.value == 0 && d.down)
            {
                d.down = false;
                d.pendingUp = true;
            }
        }
    }
    else if (ev.type == EV_SYN)
    {
        if (ev.code == SYN_DROPPED)
        {
            // 内核缓冲溢出，状态不可信
            LOGI("SYN_DROPPED，%s 复位", d.name.c_str());
            if (d.down)
            {
                d.down = false;
                d.pendingDown = false;
                d.pendingUp = true;
            }
            d.primarySlot = -1;
            d.moved = false;
            return;
        }
        if (ev.code == SYN_REPORT)
        {
            if (d.pendingUp)
            {
                d.pendingUp = false;
                d.moved = false;
                Emit(d, 2, w, h, theta);
            }
            else if (d.pendingDown)
            {
                d.pendingDown = false;
                Emit(d, 0, w, h, theta);
            }
            else if (d.moved && d.down)
            {
                d.moved = false;
                Emit(d, 1, w, h, theta);
            }
        }
    }
}

void TouchReader::ResetState()
{
    bool wasDown = false;
    for (Dev &d : m_devs)
    {
        wasDown = wasDown || d.down;
        d.down = false;
        d.primarySlot = -1;
        d.pendingDown = false;
        d.pendingUp = false;
        d.moved = false;
        d.slot = 0;
    }
    m_activeDev = -1;
    m_queue.clear();
    if (wasDown)
    {
        // 坐标为 -1：界面会判成"拖走"，不会误触发点击
        Event e{};
        e.x = -1;
        e.y = -1;
        e.action = 2;
        m_queue.push_back(e);
    }
}

int TouchReader::Read(int screenWidth, int screenHeight, int theta, Event *out)
{
    if (!m_queue.empty())
    {
        *out = m_queue.front();
        m_queue.pop_front();
        return 1;
    }

    const size_t n = m_devs.size();
    if (n == 0)
        return 0;

    std::vector<struct pollfd> pfds(n + 1);
    for (size_t i = 0; i < n; ++i)
    {
        pfds[i].fd = m_devs[i].fd >= 0 ? m_devs[i].fd : -1;
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
    }
    pfds[n].fd = m_inotify;
    pfds[n].events = POLLIN;
    pfds[n].revents = 0;

    // 阻塞到有数据，最多 60ms（之后回主循环检查退出标志）
    const int pr = poll(pfds.data(), (nfds_t)pfds.size(), 60);
    if (pr <= 0)
        return 0;

    std::vector<input_event> buffer((size_t)m_bufEvents);
    for (size_t i = 0; i < n && i < m_devs.size(); ++i)
    {
        if (!(pfds[i].revents & (POLLIN | POLLERR | POLLHUP)))
            continue;

        Dev &d = m_devs[i];
        if (d.fd < 0)
        {
            d.fd = open(d.path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            continue;
        }

        // 一次读干净，避免事件积压造成延迟
        for (int round = 0; round < m_rounds; ++round)
        {
            const int bytes = (int)read(d.fd, buffer.data(), buffer.size() * sizeof(input_event));
            if (bytes > 0)
            {
                d.errCount = 0;
                const int count = bytes / (int)sizeof(input_event);
                for (int k = 0; k < count; ++k)
                    HandleEvent(d, buffer[k], screenWidth, screenHeight, theta);
                continue;
            }
            if (bytes == 0)
                break;
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                break;

            // 真错误：设备被关闭/拔出/权限变化 → 重开
            if (++d.errCount > 3)
            {
                d.errCount = 0;
                if (d.down)
                {
                    d.down = false;
                    d.pendingDown = false;
                    Emit(d, 2, screenWidth, screenHeight, theta);
                }
                close(d.fd);
                d.fd = open(d.path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                LOGI("触摸设备 %s %s", d.path.c_str(), d.fd >= 0 ? "已重新打开" : "已失联");
            }
            break;
        }
    }

    // 设备事件处理完之后再重扫，避免 m_devs 索引与 pollfd 错位
    if (m_inotify >= 0 && (pfds[n].revents & POLLIN))
    {
        char buf[256];
        while (read(m_inotify, buf, sizeof(buf)) > 0)
        {
        }
        Scan();
    }

    if (m_queue.empty())
        return 0;
    *out = m_queue.front();
    m_queue.pop_front();
    return 1;
}
