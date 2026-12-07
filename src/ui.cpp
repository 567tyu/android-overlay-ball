// 悬浮小球：全屏透明层，屏幕中央画一个可拖动的小球
//   - 单指拖动移动
//   - 长按 1.2 秒退出（进度环提示）
//   - 松手回弹到上次位置之外不做吸附，位置会被记住

#include "ui.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace ui
{
    std::atomic<bool> g_showComponents{true};

    namespace
    {
        float g_s = 1.8f;
        float g_W = 720, g_H = 1600;

        ImFont *g_font = nullptr;
        ImDrawList *g_dl = nullptr;

        bool g_down = false;
        bool g_drag = false;
        bool g_moved = false;
        float g_downX = 0, g_downY = 0;
        float g_offX = 0, g_offY = 0;
        double g_downAt = 0;
        float g_ballX = -1, g_ballY = -1;
        float g_ballR = 0;

        double Now()
        {
            using namespace std::chrono;
            static const auto t0 = steady_clock::now();
            return duration<double>(steady_clock::now() - t0).count();
        }

        float S(float v) { return v * g_s; }

        void Text(const char *s, ImVec2 pos, ImU32 col, float size)
        {
            g_dl->AddText(g_font, size, pos, col, s);
        }

        void TextCenter(const char *s, ImVec2 c, ImU32 col, float size)
        {
            ImVec2 sz = g_font->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
            Text(s, ImVec2(c.x - sz.x * 0.5f, c.y - sz.y * 0.5f), col, size);
        }

        void DrawBall(float base)
        {
            ImVec2 c(g_ballX, g_ballY);
            const float r = g_ballR;

            // 投影
            g_dl->AddCircleFilled(ImVec2(c.x, c.y + S(6)), r * 0.98f, IM_COL32(0, 0, 0, 90));
            g_dl->AddCircleFilled(ImVec2(c.x, c.y + S(3)), r * 0.92f, IM_COL32(0, 0, 0, 60));

            // 本体：由深到浅的同心圆，做出一点球面感
            g_dl->AddCircleFilled(c, r, IM_COL32(96, 78, 168, 255));
            g_dl->AddCircleFilled(ImVec2(c.x - r * 0.06f, c.y - r * 0.08f), r * 0.82f, IM_COL32(126, 106, 204, 255));
            g_dl->AddCircleFilled(ImVec2(c.x - r * 0.12f, c.y - r * 0.16f), r * 0.55f, IM_COL32(160, 140, 236, 255));

            // 高光
            g_dl->AddCircleFilled(ImVec2(c.x - r * 0.26f, c.y - r * 0.30f), r * 0.20f, IM_COL32(255, 255, 255, 210));
            g_dl->AddCircleFilled(ImVec2(c.x - r * 0.20f, c.y - r * 0.24f), r * 0.10f, IM_COL32(255, 255, 255, 245));

            // 外描边
            g_dl->AddCircle(c, r, IM_COL32(255, 255, 255, 46), 0, S(1.6f));

            // 呼吸光晕（按时间做正弦，不用计时器）
            const float t = (float)Now();
            const float pulse = 0.5f + 0.5f * sinf(t * 2.2f);
            g_dl->AddCircle(c, r + S(6) + S(4) * pulse, IM_COL32(160, 140, 236, (int)(28 + 24 * pulse)), 0, S(2.0f));

            // 长按退出进度环
            if (g_down && g_drag && !g_moved)
            {
                float p = (float)((Now() - g_downAt) / 1.2);
                if (p > 0.02f)
                {
                    p = p > 1.0f ? 1.0f : p;
                    const int seg = 40;
                    const float rr = r + S(11);
                    for (int i = 0; i < (int)(seg * p); ++i)
                    {
                        const float a0 = -1.5707963f + 6.2831853f * (float)i / seg;
                        const float a1 = -1.5707963f + 6.2831853f * (float)(i + 1) / seg;
                        g_dl->AddLine(ImVec2(c.x + cosf(a0) * rr, c.y + sinf(a0) * rr),
                                      ImVec2(c.x + cosf(a1) * rr, c.y + sinf(a1) * rr),
                                      IM_COL32(120, 226, 178, 255), S(3.4f));
                    }
                }
            }

            // 拖动时轻微放大
            if (g_down && g_moved)
                g_dl->AddCircle(c, r + S(3), IM_COL32(255, 255, 255, 26), 0, S(1.2f));
        }
    } // namespace

    void SetScriptPath(const char *) {}
    void SetTouchOk(bool) {}
    void SetTouchInfo(const char *) {}

    void SetTouchPos(float x, float y, int action)
    {
        if (action == 0)
        {
            if (g_down) // 上次的 UP 丢了，先收手势
            {
                g_down = false;
                g_drag = false;
                g_moved = false;
            }
            g_down = true;
            g_downX = x;
            g_downY = y;
            g_downAt = Now();
            g_moved = false;
            const float dx = x - g_ballX, dy = y - g_ballY;
            g_drag = (dx * dx + dy * dy <= (g_ballR + S(18)) * (g_ballR + S(18)));
            g_offX = dx;
            g_offY = dy;
        }
        else if (action == 1)
        {
            if (!g_down || !g_drag)
                return;
            const float nx = x - g_offX, ny = y - g_offY;
            if (fabsf(nx - g_ballX) + fabsf(ny - g_ballY) > S(6))
                g_moved = true;
            g_ballX = nx;
            g_ballY = ny;
            const float m = g_ballR + S(10);
            g_ballX = fmaxf(m, fminf(g_ballX, g_W - m));
            g_ballY = fmaxf(m + S(24), fminf(g_ballY, g_H - m - S(16)));
        }
        else if (action == 2)
        {
            g_down = false;
            g_drag = false;
            g_moved = false;
        }
    }

    void BuildOverlay(float s, ImTextureID, ImVec2 *, bool *closeRequested, ImVec2 displaySize)
    {
        g_s = s > 0.1f ? s : 1.8f;
        g_W = displaySize.x;
        g_H = displaySize.y;
        g_font = ImGui::GetFont();
        g_dl = ImGui::GetBackgroundDrawList();
        const float base = ImGui::GetFontSize();

        if (g_ballX < 0)
        {
            g_ballX = g_W * 0.5f;
            g_ballY = g_H * 0.5f;
        }
        g_ballR = S(46);

        // 长按 1.2 秒退出
        if (g_down && g_drag && !g_moved && Now() - g_downAt > 1.2)
            g_showComponents = false;

        DrawBall(base);

        if (g_down && g_drag && !g_moved && Now() - g_downAt > 0.9)
        {
            char tip[64];
            snprintf(tip, sizeof(tip), "松手取消 · 继续按住退出");
            TextCenter(tip, ImVec2(g_ballX, g_ballY + g_ballR + S(28)),
                       IM_COL32(190, 182, 206, 220), base * 0.62f);
        }

        if (!g_showComponents && closeRequested)
            *closeRequested = true;
    }
} // namespace ui
