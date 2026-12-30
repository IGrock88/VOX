// Optional visual check: displays two sample notices without audio or external input.
#include "fixture.cpp"
#include <cassert>
#include <cstdio>
extern "C" { unsigned vox_parent=0,vox_hold=0,vox_device=WAVE_MAPPER; }
int main(){
    _set_error_mode(_OUT_TO_STDERR);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"VoxNoticeQA";
    assert(RegisterClassW(&wc));
    HWND w=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        wc.lpszClassName,L"Vox QA",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
    assert(w && SetLayeredWindowAttributes(w,0,249,LWA_ALPHA));
    app.panel.hwnd=w;
    app.last=L"QA";
    app.phase=Phase::recording;
    app.resultNotice('H');
    assert(!IsWindowVisible(w));
    app.phase=Phase::idle;
    for(char code:{'H','N'}){
        app.resultNotice(code);
        assert(IsWindowVisible(w) && GetForegroundWindow()!=w);
        assert((app.notice.find(L"истории")!=std::wstring::npos)==(code=='H'));
        auto start=GetTickCount64();
        UpdateWindow(w);
        auto dc=GetDC(w);
        auto old=SelectObject(dc,app.panel.font);
        SIZE size{};
        GetTextExtentPoint32W(dc,app.notice.c_str(),(int)app.notice.size(),&size);
        SelectObject(dc,old);
        ReleaseDC(w,dc);
        assert(size.cx<=app.panel.width-app.panel.px(36));
        while(IsWindowVisible(w) && GetTickCount64()-start<2400){
            Sleep(15);
            app.tick();
        }
        auto duration=GetTickCount64()-start;
        printf("notice=%c width=%d text=%ld duration=%llu ms\n",code,app.panel.width,size.cx,duration);
        assert(!IsWindowVisible(w) && duration>=1950 && duration<2250);
    }
    app.panel.close();
}
