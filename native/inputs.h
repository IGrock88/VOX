#pragma once
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmddk.h>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace Inputs {
using Microsoft::WRL::ComPtr;

inline std::wstring endpoint(UINT i) {
    DWORD bytes=0;
    HWAVEIN id=reinterpret_cast<HWAVEIN>((UINT_PTR)i);
    if (waveInMessage(id,DRV_QUERYFUNCTIONINSTANCEIDSIZE,(DWORD_PTR)&bytes,0) ||
        !bytes || bytes>65536) return {};
    std::vector<wchar_t> name(bytes/sizeof(wchar_t)+1);
    if (waveInMessage(id,DRV_QUERYFUNCTIONINSTANCEID,(DWORD_PTR)name.data(),bytes)) return {};
    return name.data();
}

inline std::wstring defaultId(IMMDeviceEnumerator *devices) {
    ComPtr<IMMDevice> current;
    LPWSTR id=nullptr;
    if (FAILED(devices->GetDefaultAudioEndpoint(eCapture,eConsole,&current)) ||
        FAILED(current->GetId(&id))) return {};
    std::wstring value(id);
    CoTaskMemFree(id);
    return value;
}

// Resolve the stable device ID again immediately before opening the microphone.
// Windows may reorder numerical waveIn indexes when a USB device is unplugged.
inline UINT selected() {
    wchar_t name[1024]{};
    auto n=GetEnvironmentVariableW(L"VOX_INPUT_ID",name,1024);
    if (!n) {
        ComPtr<IMMDeviceEnumerator> devices;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))))
            return WAVE_MAPPER;
        auto preferred=defaultId(devices.Get());
        if (!preferred.empty()) for (UINT i=0;i<waveInGetNumDevs();i++)
            if (endpoint(i)==preferred) return i;
        return WAVE_MAPPER;
    }
    if (n<1024) {
        for (UINT i=0;i<waveInGetNumDevs();i++)
            if (endpoint(i)==name) return i;
    }
    return UINT_MAX-1; // Never silently switch to a different microphone.
}

inline int enumerate() {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> list;
    UINT count=0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(eCapture,DEVICE_STATE_ACTIVE|DEVICE_STATE_DISABLED|DEVICE_STATE_UNPLUGGED,&list)) ||
        FAILED(list->GetCount(&count))) return 1;
    auto preferred=defaultId(devices.Get());
    const PROPERTYKEY friendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
    for (UINT i=0;i<count;i++) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> props;
        DWORD state=0;
        LPWSTR raw=nullptr;
        if (FAILED(list->Item(i,&device)) || FAILED(device->GetState(&state)) ||
            FAILED(device->OpenPropertyStore(STGM_READ,&props)) || FAILED(device->GetId(&raw))) continue;
        std::wstring id(raw);
        CoTaskMemFree(raw);
        PROPVARIANT v{};
        if (SUCCEEDED(props->GetValue(friendly,&v)) && v.vt==VT_LPWSTR) {
            std::wstring text=v.pwszVal;
            for (auto &c : text) if(c<32) c=L' ';
            bool available=false;
            if (state==DEVICE_STATE_ACTIVE) for (UINT k=0;k<waveInGetNumDevs();k++)
                if (endpoint(k)==id) {available=true;break;}
            std::wstring line=(available ? (id==preferred?L"2\t":L"1\t"):L"0\t")+id+L"\t"+text+L"\n";
            std::string bytes(line.size()*4,0);
            int size=WideCharToMultiByte(CP_UTF8,0,line.data(),(int)line.size(),bytes.data(),(int)bytes.size(),nullptr,nullptr);
            DWORD written;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),bytes.data(),size,&written,nullptr);
        }
        PropVariantClear(&v);
    }
    return 0;
}
}

extern "C" int vox_inputs() {
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 1;
    int result=Inputs::enumerate();
    CoUninitialize();
    return result;
}
