#include "sysinfo.h"

#include <sys/system_properties.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace sysinfo
{
    namespace
    {
        Info g_info;
        std::string g_short;
        bool g_loaded = false;

        std::string Prop(const char *key)
        {
            char buf[PROP_VALUE_MAX] = {0};
            __system_property_get(key, buf);
            return std::string(buf);
        }

        bool FileExists(const char *p)
        {
            return access(p, F_OK) == 0;
        }

        bool ReadIntFile(const char *path, int *out)
        {
            std::ifstream f(path);
            if (!f)
                return false;
            int v = -1;
            if (!(f >> v))
                return false;
            *out = v;
            return true;
        }
    } // namespace

    void Load()
    {
        if (g_loaded)
            return;
        g_loaded = true;

        Info &i = g_info;
        i.sdk = atoi(Prop("ro.build.version.sdk").c_str());
        i.release = Prop("ro.build.version.release");
        i.abi = Prop("ro.product.cpu.abi");
        if (i.abi.empty())
            i.abi = Prop("ro.product.cpu.abilist");
        i.manufacturer = Prop("ro.product.manufacturer");
        i.model = Prop("ro.product.model");

        // Magisk 环境判定（多种布局都覆盖，含 KernelSU/APatch 的常见痕迹）
        i.magisk = FileExists("/data/adb/magisk") || FileExists("/sbin/.magisk") ||
                   FileExists("/data/adb/ksu") || FileExists("/data/adb/ap") ||
                   !Prop("ro.magisk.version").empty();

        int enforce = -1;
        if (ReadIntFile("/sys/fs/selinux/enforce", &enforce))
            i.selinuxStrict = (enforce == 1);

        int rot = atoi(Prop("ro.sf.hwrotation").c_str());
        if (rot == 90 || rot == 180 || rot == 270)
            i.hwRotation = rot;

        char buf[128];
        snprintf(buf, sizeof(buf), "Android %s · API %d · %s",
                 i.release.c_str(), i.sdk,
                 i.abi.rfind("arm64", 0) == 0 ? "arm64" : (i.abi.rfind("armeabi", 0) == 0 ? "armv7" : i.abi.c_str()));
        g_short = buf;

        fprintf(stderr, "[*] 系统: %s  厂商=%s 型号=%s  Magisk=%d SELinux严格=%d hwRot=%d\n",
                g_short.c_str(), i.manufacturer.c_str(), i.model.c_str(),
                (int)i.magisk, (int)i.selinuxStrict, i.hwRotation);
    }

    const Info &Get()
    {
        if (!g_loaded)
            Load();
        return g_info;
    }

    const char *ShortDesc()
    {
        if (!g_loaded)
            Load();
        return g_short.c_str();
    }

    int RotationFallback()
    {
        if (!g_loaded)
            Load();
        return g_info.hwRotation;
    }
} // namespace sysinfo
