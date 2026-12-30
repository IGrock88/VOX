#pragma once
#include <vector>
#include <string>

// Never replay a modifier key-down from a snapshot. A physical release can
// arrive between GetAsyncKeyState and SendInput, leaving a replayed key stuck.
static void releaseModifiers(std::vector<INPUT>& events) {
    INPUT prefix[10]{};
    int count=0;
    for (WORD key : {VK_LMENU,VK_RMENU,VK_LWIN,VK_RWIN,VK_LSHIFT,VK_RSHIFT,VK_LCONTROL,VK_RCONTROL}) {
        if (!(GetAsyncKeyState(key)&0x8000)) continue;
        if (!count && (key==VK_LMENU || key==VK_RMENU || key==VK_LWIN || key==VK_RWIN)) {
            // Mask a standalone Alt/Win tap before releasing it (unassigned VK).
            prefix[0].type=prefix[1].type=INPUT_KEYBOARD;
            prefix[0].ki.wVk=prefix[1].ki.wVk=0xE8;
            prefix[1].ki.dwFlags=KEYEVENTF_KEYUP;
            count=2;
        }
        auto& e=prefix[count++];
        e.type=INPUT_KEYBOARD;
        e.ki.wVk=key;
        e.ki.wScan=(WORD)MapVirtualKeyW(key,MAPVK_VK_TO_VSC);
        e.ki.dwFlags=KEYEVENTF_KEYUP;
        if (key==VK_RCONTROL || key==VK_RMENU || key==VK_LWIN || key==VK_RWIN)
            e.ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
    }
    events.insert(events.begin(),prefix,prefix+count);
}

static std::vector<INPUT> pasteKeys() {
    std::vector<INPUT> events(4);
    for (int i=0;i<4;++i) {
        events[i].type=INPUT_KEYBOARD;
        auto& k=events[i].ki;
        k.wVk=(i==0 || i==3) ? VK_LCONTROL : 'V';
        k.wScan=(WORD)MapVirtualKeyW(k.wVk,MAPVK_VK_TO_VSC);
        if (i>=2) k.dwFlags=KEYEVENTF_KEYUP;
    }
    releaseModifiers(events);
    return events;
}

static bool insertText(const std::wstring &text) {
    if (text.empty() || text.size() > 32000) return false;
    std::vector<INPUT> events;
    events.reserve(text.size()*2+10);
    for (wchar_t c : text) {
        if (c < 32 || c == 127) return false;
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wScan = c;
        input.ki.dwFlags = KEYEVENTF_UNICODE;
        events.push_back(input);
        input.ki.dwFlags |= KEYEVENTF_KEYUP;
        events.push_back(input);
    }
    releaseModifiers(events);
    if (!GetForegroundWindow()) return false;
    return SendInput((UINT)events.size(), events.data(), sizeof(INPUT)) == events.size();
}

static bool copyText(HWND owner, const std::wstring &text) {
    if (text.empty()) return false;
    SIZE_T bytes = (text.size()+1)*sizeof(wchar_t);
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!block) return false;
    void *data = GlobalLock(block);
    if (!data) { GlobalFree(block); return false; }
    memcpy(data,text.c_str(),bytes);
    GlobalUnlock(block);
    bool ok = false;
    if (OpenClipboard(owner)) {
        ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block);
        CloseClipboard();
    }
    if (!ok) GlobalFree(block);
    return ok;
}
