// 桌面软件渲染预览（非手机截图），仅用于看布局
#define main unused_app_main
#include "ui.cpp"
#undef main

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstdio>
#include <vector>
#include "imgui_impl_opengl3.h"

int main(int argc, char **argv)
{
    int W = 720, H = 1600;
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(dpy, nullptr, nullptr);
    const EGLint cfgAttr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                              EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                              EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg; EGLint n = 0;
    eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n);
    const EGLint pb[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pb);
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    eglMakeCurrent(dpy, surf, surf, ctx);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2((float)W, (float)H);
    static ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder b;
    b.AddRanges(io.Fonts->GetGlyphRangesDefault());
    static const ImWchar cjk[] = {0x3000, 0x303F, 0x4E00, 0x9FA5, 0xFF00, 0xFFEF, 0};
    b.AddRanges(cjk);
    b.BuildRanges(&ranges);
    io.Fonts->AddFontFromFileTTF(argc > 1 ? argv[1] : "/tmp/deskstub/font.ttf", 26.0f, nullptr, ranges.Data);
    io.Fonts->Build();
    ImGui_ImplOpenGL3_Init("#version 300 es");

    for (int frame = 0; frame < 3; ++frame)
    {
        glViewport(0, 0, W, H);
        glClearColor(0.35f, 0.40f, 0.50f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_NewFrame();
        io.DeltaTime = 1.0f / 60.0f;
        io.DisplaySize = ImVec2((float)W, (float)H);
        io.DisplayFramebufferScale = ImVec2(1, 1);
        ImGui::NewFrame();
        ImVec2 pos(0, 0); bool close = false;
        ui::BuildOverlay(1.8f, 0, &pos, &close, ImVec2((float)W, (float)H));
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
    glFinish();
    std::vector<unsigned char> px(W * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    FILE *f = fopen("/tmp/deskstub/ball.raw", "wb");
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
    printf("ok\n");
    return 0;
}
