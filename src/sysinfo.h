#pragma once

#include <string>

/**
 * 运行环境探测：读 ro.build.version.sdk / release / abi / 厂商 / Magisk / SELinux。
 * 上层据此按安卓版本挑选"该版本能用的"实现路径。
 */
namespace sysinfo
{
    struct Info
    {
        int sdk = 0;            // ro.build.version.sdk，如 33
        std::string release;    // ro.build.version.release，如 "13"
        std::string abi;        // ro.product.cpu.abi
        std::string manufacturer;
        std::string model;
        bool magisk = false;    // 是否为 Magisk 环境（影响 su 行为、模块路径）
        bool selinuxStrict = false;
        int hwRotation = 0;     // ro.sf.hwrotation，老机型屏幕物理旋转

        // 版本能力开关
        bool multiUser() const { return sdk >= 21; }            // Android 5.0+ 才有用户概念
        bool adbStyle() const { return sdk >= 21; }             // disable-user/--user 0 的语义
        bool modernSurface() const { return sdk >= 29; }        // 10+ 的窗口/输入栈
        bool batterySaver() const { return sdk >= 21; }
    };

    void Load();
    const Info &Get();
    /** "Android 13 · API 33 · arm64" */
    const char *ShortDesc();
    /** 屏幕物理旋转兜底（0/90/180/270），新系统返回 0 */
    int RotationFallback();
}
