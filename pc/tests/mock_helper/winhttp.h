// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
#pragma once
// No sockets. Simulate the helper's startup, a lost reply and a confirmed stop.
#include <string>
#include <cstring>
using HINTERNET=void*;using INTERNET_PORT=uint16_t;
constexpr auto WINHTTP_NO_PROXY_NAME=nullptr,WINHTTP_NO_PROXY_BYPASS=nullptr,WINHTTP_NO_REFERER=nullptr,
    WINHTTP_DEFAULT_ACCEPT_TYPES=nullptr,WINHTTP_NO_ADDITIONAL_HEADERS=nullptr,WINHTTP_NO_REQUEST_DATA=nullptr,
    WINHTTP_HEADER_NAME_BY_INDEX=nullptr,WINHTTP_NO_HEADER_INDEX=nullptr;
constexpr DWORD WINHTTP_ACCESS_TYPE_NO_PROXY=0,WINHTTP_QUERY_STATUS_CODE=0,WINHTTP_QUERY_FLAG_NUMBER=0;
inline std::wstring resource;
inline std::string reply,listReply;
inline std::atomic<int> asks{0},probes{0},stops{0};
inline int expectedGroup=3;
inline HINTERNET WinHttpOpen(...){return &reply;}
inline void WinHttpSetTimeouts(...){}
inline HINTERNET WinHttpConnect(HINTERNET,const wchar_t*,INTERNET_PORT port,int){assert(port==9180);return &reply;}
inline HINTERNET WinHttpOpenRequest(HINTERNET,const wchar_t*,const wchar_t* path,...){resource=path;return &reply;}
inline bool WinHttpSendRequest(HINTERNET,const wchar_t*,DWORD,void* data,DWORD size,DWORD,int){
    if(resource==L"/api/token")reply=R"({"token":"fixture"})";
    else if(resource==L"/api/cheats/list")reply=listReply;
    else{
        assert(resource==L"/api/cheats/heartbeat");
        std::string body(static_cast<char*>(data),size),state;
        if(body.find("\"alive\":0")!=std::string::npos){
            assert(body.find("\"group\"")==std::string::npos);
            if(++stops==1)return false;
            state=stops==2?"refused":"off";
        }else if(expectedGroup==1){
            assert(body.find("\"group\"")==std::string::npos);
            assert(body.find("\"pieces\":8")!=std::string::npos&&record=='1');
            state=++probes==1?"no_game":probes==2?"waiting":"on";
            if(state=="on")++asks;
        }else if(body.find("\"group\"")==std::string::npos){
            assert(body.find("\"pieces\":0")!=std::string::npos);
            state=++probes==1?"no_game":probes==2?"waiting":"on";
        }else{
            assert(body.find("\"group\":"+std::to_string(expectedGroup))!=std::string::npos);
            assert(body.find("\"pieces\":8")!=std::string::npos&&record=='1');
            ++asks;state="on";
        }
        reply="{\"ok\":true,\"state\":\""+state+"\",\"value\":"+(stops==0||stops==3?"8}":"0}");
    }
    return true;
}
inline bool WinHttpReceiveResponse(...){return true;}
inline void WinHttpQueryHeaders(HINTERNET,DWORD,void*,DWORD* code,DWORD*,void*){*code=200;}
inline bool WinHttpReadData(HINTERNET,char* p,DWORD len,DWORD* got){
    *got=DWORD(std::min<size_t>(len,reply.size()));std::memcpy(p,reply.data(),*got);reply.erase(0,*got);return true;
}
inline void WinHttpCloseHandle(HINTERNET){}
