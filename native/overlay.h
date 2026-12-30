#pragma once
#include <shellapi.h>
#include <cmath>

struct Overlay {
    HWND hwnd{};
    HFONT font{};
    int width{},height{};
    UINT dpi{};
    NOTIFYICONDATAW icon{};
    static constexpr UINT tray = WM_APP+1;
    static constexpr COLORREF mint = RGB(82,217,154);
    int px(int v) const { return MulDiv(v,dpi,96); }

    static HICON waveform() {
        // 32-bit ARGB icon, scaled by Explorer for the current monitor.
        DWORD pixels[32*32]{};
        BYTE mask[32*4]{};
        const int half[] = {4,8,12,7,4};
        for (int y=0;y<32;y++) for (int x=0;x<32;x++) {
            int dx=2*x-31, dy=2*y-31;
            if (dx*dx+dy*dy > 31*31) {
                mask[y*4+x/8] |= (BYTE)(128>>(x%8));
                continue;
            }
            bool lit=false;
            for (int i=0;i<5;i++)
                if (abs(x-(6+i*5))<=1 && abs(dy)<half[i]*2) lit=true;
            pixels[y*32+x]=lit ? 0xff52d99a : 0xff10251d;
        }
        return CreateIcon(GetModuleHandleW(nullptr),32,32,1,32,mask,(BYTE*)pixels);
    }

    bool addIcon() {
        icon.cbSize = sizeof(icon);
        icon.hWnd = hwnd;
        icon.uID = 1;
        icon.uFlags = NIF_MESSAGE|NIF_ICON|NIF_TIP;
        icon.uCallbackMessage = tray;
        if (!icon.hIcon) icon.hIcon = waveform();
        wcscpy_s(icon.szTip,L"Vox • Диктовка");
        return icon.hIcon && Shell_NotifyIconW(NIM_ADD,&icon);
    }

    void position(const wchar_t *message=nullptr) {
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(),MONITOR_DEFAULTTOPRIMARY),&info);
        RECT area = info.rcWork;
        SetWindowPos(hwnd,HWND_TOPMOST,(area.left+area.right)/2,area.bottom-100,0,0,
                     SWP_NOSIZE|SWP_NOACTIVATE);
        dpi = GetDpiForWindow(hwnd);
        width = px(320); height = px(54);
        if (font) DeleteObject(font);
        font = CreateFontW(-px(15),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,
                           CLEARTYPE_QUALITY,0,L"Segoe UI");
        if (message) {
            HDC dc=GetDC(hwnd);
            auto old=SelectObject(dc,font);
            SIZE size{};
            if (GetTextExtentPoint32W(dc,message,(int)wcslen(message),&size))
                width=std::max(width,(int)size.cx+px(48));
            SelectObject(dc,old);
            ReleaseDC(hwnd,dc);
        }
        SetWindowRgn(hwnd,CreateRoundRectRgn(0,0,width+1,height+1,height,height),FALSE);
        SetWindowPos(hwnd,HWND_TOPMOST,(area.left+area.right-width)/2,area.bottom-height-px(24),
                     width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }

    void paint(const wchar_t *label, const int *peaks, bool busy) {
        PAINTSTRUCT ps;
        HDC screen = BeginPaint(hwnd,&ps);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen,width,height);
        auto old = SelectObject(dc,bitmap);
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SelectObject(dc,GetStockObject(DC_PEN));
        SetDCPenColor(dc,RGB(51,93,73));
        SetDCBrushColor(dc,RGB(14,22,19));
        RoundRect(dc,0,0,width,height,height,height);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,RGB(226,235,230));
        SelectObject(dc,font);
        SetDCBrushColor(dc,mint);
        if (peaks || busy) {
            if (peaks) Ellipse(dc,px(20),px(22),px(31),px(33));
            for(int i=0;i<16;i++) {
                int amplitude = peaks ? (int)(sqrt(peaks[i]/32768.0)*18) :
                    (int)(4+3*sin(i*0.65-GetTickCount64()*0.009));
                int h = 2+std::min(14,amplitude);
                int x = 202+i*6;
                RoundRect(dc,px(x),px(27-h),px(x+3),px(27+h),px(3),px(3));
            }
        }
        RECT rect{px(peaks?43:18),0,width-px(18),height};
        DrawTextW(dc,label,-1,&rect,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|
                  (peaks||busy ? DT_LEFT : DT_CENTER));
        BitBlt(screen,0,0,width,height,dc,0,0,SRCCOPY);
        SelectObject(dc,old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        EndPaint(hwnd,&ps);
    }

    void close() {
        Shell_NotifyIconW(NIM_DELETE,&icon);
        if (icon.hIcon) DestroyIcon(icon.hIcon);
        if (font) DeleteObject(font);
        DestroyWindow(hwnd);
    }
};
