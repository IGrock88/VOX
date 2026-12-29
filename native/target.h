#pragma once
#include <uiautomation.h>
#include <wrl/client.h>
#include <vector>
#include <string>
using Microsoft::WRL::ComPtr;

struct Target {
    HWND window = nullptr;
    HWND focus = nullptr;
    std::vector<int> id;

    bool matches(const Target &other) const {
        return window && window == other.window && focus == other.focus &&
               !id.empty() && id == other.id;
    }
};

static bool editable(IUIAutomationElement *element) {
    BOOL enabled, secret;
    CONTROLTYPEID type;
    if (FAILED(element->get_CurrentIsEnabled(&enabled)) || !enabled ||

        FAILED(element->get_CurrentIsPassword(&secret)) || secret ||
        FAILED(element->get_CurrentControlType(&type)) ||
        (type != UIA_EditControlTypeId && type != UIA_DocumentControlTypeId)) return false;

    ComPtr<IUIAutomationValuePattern> value;
    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value) {
        BOOL readOnly;
        return SUCCEEDED(value->get_CurrentIsReadOnly(&readOnly)) && !readOnly;
    }
    // RichEdit and some document editors only implement TextPattern.
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationTextRangeArray> selection;
    ComPtr<IUIAutomationTextRange> range;
    int count;
    if (FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) || !text ||
        FAILED(text->GetSelection(&selection)) || !selection ||
        FAILED(selection->get_Length(&count)) || count != 1 ||
        FAILED(selection->GetElement(0, &range)) || !range) return false;
    VARIANT attribute{};
    bool ok = SUCCEEDED(range->GetAttributeValue(UIA_IsReadOnlyAttributeId, &attribute)) &&
              attribute.vt == VT_BOOL && attribute.boolVal == VARIANT_FALSE;
    VariantClear(&attribute);
    return ok;
}

static HWND currentFocus(HWND window) {
    GUITHREADINFO info{sizeof(info)};
    DWORD thread = GetWindowThreadProcessId(window, nullptr);
    return thread && GetGUIThreadInfo(thread, &info) ? info.hwndFocus : nullptr;
}

static Target snapshot(IUIAutomation *uia) {
    Target t;
    t.window = GetForegroundWindow();
    if (!uia || !t.window || !(t.focus = currentFocus(t.window))) return {};
    ComPtr<IUIAutomationElement> element;
    BOOL focused;
    if (FAILED(uia->GetFocusedElement(&element)) || !element ||
        FAILED(element->get_CurrentHasKeyboardFocus(&focused)) || !focused || !editable(element.Get())) return {};
    SAFEARRAY *ids = nullptr;
    if (FAILED(element->GetRuntimeId(&ids)) || !ids) return {};
    LONG first, last;
    if (SafeArrayGetDim(ids) == 1 && SUCCEEDED(SafeArrayGetLBound(ids,1,&first)) &&
        SUCCEEDED(SafeArrayGetUBound(ids,1,&last)) && first == 0 && last >= 0 && last < 128) {
        for (LONG i = 0; i <= last; ++i) {
            int item;
            if (FAILED(SafeArrayGetElement(ids,&i,&item))) { t.id.clear(); break; }
            t.id.push_back(item);
        }
    }
    SafeArrayDestroy(ids);
    if (t.window != GetForegroundWindow() || currentFocus(t.window) != t.focus) return {};
    return t;
}

static bool modifiersDown() {
    for (int key : {VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})
        if (GetAsyncKeyState(key) & 0x8000) return true;
    return false;
}

static bool insertText(IUIAutomation *uia, const Target &origin, const std::wstring &text) {
    if (origin.id.empty() || text.empty() || text.size() > 32000) return false;
    std::vector<INPUT> events;
    events.reserve(text.size()*2);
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
    if (!origin.matches(snapshot(uia)) || modifiersDown() ||
        GetForegroundWindow() != origin.window || currentFocus(origin.window) != origin.focus) return false;
    wchar_t cls[64]{};
    GetClassNameW(origin.focus,cls,64);
    if (!_wcsicmp(cls,L"Edit") || !_wcsicmp(cls,L"RichEditD2DPT") || !_wcsicmp(cls,L"RichEdit50W")) {
        if (GetWindowLongW(origin.focus,GWL_STYLE) & (ES_PASSWORD|ES_READONLY)) return false;
        DWORD_PTR ignored;
        return SendMessageTimeoutW(origin.focus,EM_REPLACESEL,TRUE,(LPARAM)text.c_str(),
                                   SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,500,&ignored)!=0;
    }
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
