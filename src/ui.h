#pragma once

#include <atomic>

#include "imgui.h"

namespace ui
{
    // 界面上唯一的开关：控制组件的绘制
    extern std::atomic<bool> g_showComponents;

    // s: 以 1080p 宽度为基准的缩放系数；panelPos: 面板左上角（屏幕像素），可拖动
    // 触摸点指示（调试/反馈用）
    void SetTouchPos(float x, float y, int action); // action: 0 down, 1 move, 2 up

    // 网络控制脚本路径（由启动脚本传入）
    void SetScriptPath(const char *path);
    void SetTouchOk(bool ok);
    void SetTouchInfo(const char *desc);

    void BuildOverlay(float s, ImTextureID demoTexture, ImVec2 *panelPos, bool *closeRequested, ImVec2 displaySize);
}
