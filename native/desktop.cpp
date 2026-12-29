#define NOMINMAX

#define UNICODE
#include <windows.h>
#include <algorithm>
#include "target.h"
#include "microphone.h"
#include "overlay.h"

// One UI thread owns all HWNDs, COM objects and WinMM buffers. Blood runs
// inference on the caller thread. No new capture until that result is consumed.
enum class Phase { idle, recording, decoding, settling, cancelled };
enum { Toggle = 1, Cancel, Copy, Quit };

struct Result { const char *bytes; size_t size; int error; };

struct Session {
    Overlay panel;
    Microphone mic;
    ComPtr<IUIAutomation> uia;
    Target origin;
    std::wstring last, notice;
    Phase phase = Phase::idle;
    ULONGLONG until{};
    HANDLE ready{}, audio{}, decoded{}, thread{};
    std::string completed;
    int decodeError{};
    unsigned requested{}, fallback{};
    int registration{};
    bool quit{};

    void idle(const wchar_t *message = L"") {
        UnregisterHotKey(panel.hwnd,Cancel);
        phase = Phase::idle;
        origin = {};
        notice = message;
        until = GetTickCount64()+3300;
        if (notice.empty()) ShowWindow(panel.hwnd,SW_HIDE);
        else { panel.position(); InvalidateRect(panel.hwnd,nullptr,FALSE); }
    }

    void cancel() {
        if (phase == Phase::idle) return;
        last.clear();
        if (phase == Phase::recording) mic.stop(false);
        if (phase == Phase::decoding || phase == Phase::cancelled) {
            phase = Phase::cancelled;
            ShowWindow(panel.hwnd,SW_HIDE);
            UnregisterHotKey(panel.hwnd,Cancel);
        } else idle();
    }

    void toggle() {
        if (phase == Phase::recording) {
            if (!mic.stop(true)) return idle(L"Ошибка микрофона");
            phase = Phase::decoding;
            SetEvent(audio);
        } else if (phase == Phase::idle) {
            if (!RegisterHotKey(panel.hwnd,Cancel,MOD_NOREPEAT,VK_ESCAPE))
                return idle(L"Клавиша Esc занята");
            last.clear();
            origin = snapshot(uia.Get());
            if (!mic.start()) return idle(L"Микрофон недоступен");
            phase = Phase::recording;
            panel.position();
        }
        InvalidateRect(panel.hwnd,nullptr,FALSE);
    }

    void receive(const Result &result) {
        if (phase == Phase::cancelled) return idle();
        if (phase != Phase::decoding) return;
        if (result.error) return idle(L"Ошибка распознавания");
        if (!result.size) return idle(L"Речь не обнаружена");
        int n = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,result.bytes,(int)result.size,nullptr,0);
        if (!n) return idle(L"Ошибка текста");
        last.resize(n);
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,result.bytes,(int)result.size,last.data(),n);
        phase = Phase::settling;
        until = GetTickCount64()+900;
    }

    void tick() {
        if (decoded && WaitForSingleObject(decoded,0)==WAIT_OBJECT_0) {
            receive({completed.data(),completed.size(),decodeError});
            completed.clear();
            return;
        }
        auto now = GetTickCount64();
        if (phase == Phase::idle) {
            if (until && now>=until) { ShowWindow(panel.hwnd,SW_HIDE); until=0; }
            return;
        }
        if (phase == Phase::cancelled) return;
        if (origin.window && (origin.window != GetForegroundWindow() ||
            currentFocus(origin.window) != origin.focus)) origin = {};
        if (phase == Phase::recording) {
            if (!mic.collect(true) || GetTickCount64()-mic.lastData > 2000) {
                mic.stop(false);
                return idle(L"Микрофон недоступен");
            }
            if (mic.pcm.size() >= Microphone::capacity) toggle();
        }
        if (phase == Phase::settling) {
            if (modifiersDown() && now < until) return;
            bool sent = insertText(uia.Get(),origin,last);
            return idle(sent ? L"" : L"Vox в трее → Скопировать");
        }
        InvalidateRect(panel.hwnd,nullptr,FALSE);
    }

    void paint() {
        if (phase == Phase::recording) {
            unsigned seconds = (unsigned)mic.pcm.size()/16000;
            wchar_t label[40];
            swprintf_s(label,L"Запись    %02u:%02u",seconds/60,seconds%60);
            panel.paint(label,mic.peaks,false);
        } else if (phase == Phase::idle) panel.paint(notice.c_str(),nullptr,false);
        else panel.paint(L"Распознавание…",nullptr,true);
    }

    void menu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu,MF_STRING | (last.empty() || phase!=Phase::idle ? MF_GRAYED:0),
                    Copy,L"Скопировать текст");
        AppendMenuW(menu,MF_STRING,Quit,L"Выйти из Vox");
        POINT p; GetCursorPos(&p);
        SetForegroundWindow(panel.hwnd);
        auto command = TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,panel.hwnd,nullptr);
        DestroyMenu(menu);
        PostMessageW(panel.hwnd,WM_NULL,0,0);
        if (command==Quit) quit=true;
        if (command==Copy && phase==Phase::idle)
            idle(copyText(panel.hwnd,last) ? L"Текст скопирован" : L"Буфер обмена занят");
    }

    bool bind(unsigned key) {
        return key && RegisterHotKey(panel.hwnd,Toggle,MOD_NOREPEAT|(key>>8),key&255);
    }
};
static Session app;

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    static const UINT explorerRestart = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg==explorerRestart && app.registration) { app.panel.addIcon(); return 0; }
    switch(msg) {
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_ERASEBKGND: return 1;
        case WM_HOTKEY:
            if (wp==Toggle) app.toggle();
            if (wp==Cancel) app.cancel();
            return 0;
        case WM_TIMER: app.tick(); return 0;
        case WM_PAINT: app.paint(); return 0;

        case Overlay::tray:
            if (lp==WM_RBUTTONUP || lp==WM_LBUTTONUP) app.menu();
            return 0;
        case WM_CLOSE: app.quit=true; return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}

static DWORD WINAPI uiThread(void*) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if (SUCCEEDED(com)) CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&app.uia));
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"VoxIndicator";
    RegisterClassW(&wc);
    HWND w=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        wc.lpszClassName,L"Vox",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
    app.panel.hwnd=w;
    if (w && SetLayeredWindowAttributes(w,0,249,LWA_ALPHA) && SetTimer(w,1,30,nullptr)) {
        app.registration=app.bind(app.requested)?1:app.bind(app.fallback)?2:0;
        if (app.registration && !app.panel.addIcon()) app.registration=0;
    }
    SetEvent(app.ready);
    MSG msg;
    while (app.registration && !app.quit && GetMessageW(&msg,nullptr,0,0)>0) {
        DispatchMessageW(&msg);
    }
    app.mic.stop(false);
    if (w) {
        UnregisterHotKey(w,Toggle);
        UnregisterHotKey(w,Cancel);
        KillTimer(w,1);
        app.panel.close();
    }
    app.uia.Reset();
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

extern "C" void vox_shutdown() {
    if (app.thread) {
        WaitForSingleObject(app.thread,INFINITE);
        CloseHandle(app.thread);
    }
    if (app.ready) CloseHandle(app.ready);
    if (app.audio) CloseHandle(app.audio);
    if (app.decoded) CloseHandle(app.decoded);
}

extern "C" int vox_start(unsigned requested,unsigned fallback) {
    app.requested=requested;
    app.fallback=fallback;
    app.ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.audio=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.decoded=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (app.ready && app.audio && app.decoded) app.thread=CreateThread(nullptr,0,uiThread,nullptr,0,nullptr);
    if (app.thread) WaitForSingleObject(app.ready,INFINITE);
    if (!app.registration) vox_shutdown();
    return app.registration;
}

extern "C" int vox_wait(unsigned char *out,size_t capacity) {
    HANDLE handles[]={app.thread,app.audio};
    if (WaitForMultipleObjects(2,handles,FALSE,INFINITE)!=WAIT_OBJECT_0+1) return -1;
    size_t bytes=app.mic.pcm.size()*2;
    if (bytes>capacity) { PostMessageW(app.panel.hwnd,WM_CLOSE,0,0); return -1; }
    if (bytes) memcpy(out,app.mic.pcm.data(),bytes);
    return (int)bytes;
}

extern "C" void vox_deliver(const char *text,size_t size,int status) {
    app.completed.assign(size ? text : "",size);
    app.decodeError=status;
    SetEvent(app.decoded);
}
