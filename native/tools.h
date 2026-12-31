#pragma once
#include <cmath>
#include <string>
#include <vector>

// Process each 20 ms frame once, regardless of WinMM polling jitter.
struct PauseDetector {
    size_t offset=0;
    unsigned voiced=0,quiet=0;
    bool started=false;
    bool finished(const std::vector<short>& pcm,unsigned pauseMs) {
        if (!pauseMs) return false;
        while (offset+320<=pcm.size()) {
            double energy=0;
            for(int i=0;i<320;++i) {
                double s=pcm[offset++];
                energy+=s*s;
            }
            double level=std::sqrt(energy/320);
            if (level >= (started?180:360)) {
                quiet=0;
                if (++voiced>=6) started=true;
            } else if (!started) voiced=0;
            else if (++quiet*20>=pauseMs) return true;
        }
        return false;
    }
};

static std::wstring toolSetting(const wchar_t* name){
    wchar_t value[8192]{};
    DWORD n=GetEnvironmentVariableW(name,value,8192);
    return n<8192?std::wstring(value,n):L"";
}

static std::wstring activeExe(){
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return {};
    wchar_t path[1024]{};
    DWORD size=1024;
    bool ok=QueryFullProcessImageNameW(process,0,path,&size)!=0;
    CloseHandle(process);
    if (!ok) return {};
    const wchar_t* slash=wcsrchr(path,L'\\');
    return slash?slash+1:path;
}

static std::string utf8Setting(const std::wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
    std::string out(n,0);
    if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),out.data(),n,nullptr,nullptr);
    return out;
}

static std::string termsFor(const std::wstring& rules,const std::wstring& exe){
    std::wstring result;
    for(size_t start=0;start<rules.size();){
        size_t end=rules.find(L'\n',start);
        auto line=rules.substr(start,end-start);
        auto sep=line.find(L'=');
        if(sep==std::wstring::npos)result+=line+L" ";
        else if(sep && !_wcsicmp(line.substr(0,sep).c_str(),exe.c_str()))
            result+=line.substr(sep+1)+L" ";
        if(end==std::wstring::npos)break;
        start=end+1;
    }
    return utf8Setting(result);
}
