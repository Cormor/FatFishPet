#include "core/common.h"
#include "core/pak_loader.h"
#include "renderer/d3d_engine.h"
#include "win/pet_window.h"

#include <objbase.h>
#include <shellapi.h>
#include <windows.h>
#include <string>

#pragma comment(lib, "shell32.lib")

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 3 && wcscmp(argv[1], L"--verify-resize") == 0) {
        std::wstring outReport = argv[2];
        int rc = ff::PetApplication::runResizeVerification(hInstance, outReport);
        LocalFree(argv);
        CoUninitialize();
        return rc;
    }
    if (argv && argc >= 3 && wcscmp(argv[1], L"--verify-render") == 0) {
        std::wstring outDir = argv[2];
        std::wstring repoRoot = ff::GetRepoRootDirectory();
        ff::PakArchive pak;
        std::string err;
        int rc = 0;
        if (!pak.load(repoRoot + L"\\assets\\fatfish.pak", err)) {
            rc = 2;
        } else if (argc >= 4) {
            std::string clipId = ff::WideToUtf8(argv[3]);
            int kOverride = (argc >= 5) ? _wtoi(argv[4]) : -1;
            if (!ff::D3DEngine::renderClipSamplesToDisk(pak, clipId, outDir, 640, 360, err, kOverride)) rc = 3;
        } else {
            const char* keyClips[] = {
                "待机呼吸休闲", "放烟花", "深度思考碎碎念", "是啊，吃什么",
                "写福字", "吃Token", "睡觉-循环", "被鼠标拖拽悬空反馈", "余额-金袋叮当", "吃白饭"
            };
            for (const char* cid : keyClips) {
                if (!ff::D3DEngine::renderClipSamplesToDisk(pak, cid, outDir, 640, 360, err)) {
                    rc = 4;
                    break;
                }
            }
        }
        LocalFree(argv);
        CoUninitialize();
        return rc;
    }
    if (argv) LocalFree(argv);

    bool openSettings = false;
    if (lpCmdLine && wcsstr(lpCmdLine, L"--settings") != nullptr) {
        openSettings = true;
    }

    int rc = 0;
    {
        ff::PetApplication app;
        rc = app.run(hInstance, openSettings);
    }

    CoUninitialize();
    return rc;
}
