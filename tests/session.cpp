// Exercises the production session without opening a microphone or injecting text.
#include "../native/desktop.cpp"
#include <cassert>
#include <cstdio>
int main() {
    _set_error_mode(_OUT_TO_STDERR);
    HWND w=CreateWindowW(L"STATIC",L"Vox QA",WS_POPUP,0,0,0,0,nullptr,nullptr,nullptr,nullptr);
    assert(w);
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ComPtr<IUIAutomation> service;
    assert(SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&service))));
    for (DWORD style : {0L,ES_READONLY,ES_PASSWORD}) {
        HWND field=CreateWindowW(L"EDIT",L"",WS_CHILD|style,0,0,90,20,w,nullptr,nullptr,nullptr);
        ComPtr<IUIAutomationElement> element;
        assert(field && SUCCEEDED(service->ElementFromHandle(field,&element)) && element);
        assert(editable(element.Get()) == (style==0));
        DestroyWindow(field);
    }
    service.Reset();
    CoUninitialize();
    app.panel.hwnd=w;
    // Reserve Ctrl+Shift+F23 and verify fallback registration without input.
    constexpr unsigned busy = (MOD_CONTROL | MOD_SHIFT)*256 + VK_F23;
    constexpr unsigned spare = (MOD_CONTROL | MOD_SHIFT)*256 + VK_F24;
    assert(RegisterHotKey(w,99,MOD_CONTROL|MOD_SHIFT,VK_F23));
    assert(!app.bind(busy));
    assert(app.bind(spare));
    UnregisterHotKey(w,Toggle);
    UnregisterHotKey(w,99);
    Target original{w,w,{1,2,3}};
    Target other{w,w,{1,2,4}};
    assert(original.matches(original));
    assert(!original.matches(other));
    assert(!Target{}.matches(Target{}));
    app.decoded=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    app.phase=Phase::decoding;
    app.cancel();
    vox_deliver("late",4,0);
    app.tick();
    assert(app.phase==Phase::idle && app.last.empty());
    app.phase=Phase::decoding;
    vox_deliver("",0,0);
    app.tick();
    assert(app.notice==L"Речь не обнаружена");
    app.phase=Phase::decoding;
    vox_deliver("",0,1);
    app.tick();
    assert(app.notice==L"Ошибка распознавания");
    app.phase=Phase::decoding;
    vox_deliver("Vox",3,0);
    app.tick();
    assert(app.phase==Phase::settling);
    app.cancel();
    assert(app.phase==Phase::idle && app.last.empty());
    app.phase=Phase::decoding;
    vox_deliver("Vox",3,0);
    app.tick();
    app.until=0;
    app.tick();
    assert(app.phase==Phase::idle && app.last==L"Vox");
    assert((GetForegroundWindow()!=w));
    app.panel.close();
    CloseHandle(app.decoded);
    puts("OK: password, read-only, conflict, same-window change, cancel, stale response, silence, error, missing target, no activation");
}
