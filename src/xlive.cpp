// GFWL Fatality - local-profile xlive.dll shim for Mortal Kombat Arcade Kollection.
// Copyright (C) 2026 AnicetusCer.
// SPDX-License-Identifier: LGPL-2.1-only
// Licensed under the GNU Lesser General Public License v2.1 only. See LICENSE.
//
// This implementation was developed with reference to the XLiveLessNess/XLLN
// and archived xliveless export surfaces and GFWL behavior. See NOTICE.md for
// attribution.

#include <winsock2.h>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
constexpr DWORD kOk = 0;
constexpr DWORD kErrorNotLoggedOn = 1;
constexpr DWORD kErrorNotReady = 21;
constexpr DWORD kNoMoreFiles = 18;
constexpr DWORD kInsufficientBuffer = 122;
constexpr DWORD kInvalidParameter = 87;
constexpr DWORD kErrorNoSuchUser = 1317;
constexpr DWORD kWinErrorNotLoggedOn = 1245;
constexpr HRESULT kInvalidArg = 0x80070057;
constexpr HRESULT kNotInitialized = 0x80004005;
constexpr DWORD kLocalUserIndex = 0;
constexpr DWORD kLocalXuidLow = 0x10001000;
constexpr DWORD kLocalXuidHigh = 0x00000000;
constexpr const char *kLocalProfileName = "Player1";
constexpr DWORD kSigninStateNotSignedIn = 0;
constexpr DWORD kSigninStateSignedInLocally = 1;
constexpr DWORD kSigninStateSignedInToLive = 2;
constexpr DWORD kSigninInfoFlagLiveEnabled = 0;
constexpr DWORD kInvalidXuidLow = 0xFFFFFFFF;
constexpr DWORD kInvalidXuidHigh = 0xFFFFFFFF;
constexpr DWORD kXNotifySystem = 0x00000001;
constexpr DWORD kXNotifyLive = 0x00000002;
constexpr DWORD kXNotifyAll = 0x000000EF;
constexpr DWORD kXnSysUi = 0x00000009;
constexpr DWORD kXnSysSigninChanged = 0x0000000A;

CRITICAL_SECTION g_logLock;
bool g_logLockReady = false;
FILE *g_log = nullptr;
bool g_signedIn = false;
bool g_loggedLiveInput = false;
bool g_loggedPreTranslate = false;
bool g_postedEnterPulse = false;
bool g_startedTitleEnterGuidePulse = false;
HANDLE g_notifyListener = nullptr;
bool g_consumedFirstTitleEnter = false;
bool g_pendingUiOpenNotification = false;
bool g_pendingUiCloseNotification = false;
bool g_pendingSigninNotification = false;
bool g_guideUiOpen = false;
int g_guideSigninFramesRemaining = 0;
int g_renderLogCount = 0;
HWND g_deferredEnterHwnd = nullptr;
LPARAM g_deferredEnterLParam = 0;
bool g_replayEnterAfterSignin = false;
HMODULE g_realXlive = nullptr;
PVOID g_vectoredFilter = nullptr;

void logf(const char *format, ...);
void pulseGameWindowEnter(HWND hwnd, LPARAM originalLParam);

int handleAccessViolationOnly(unsigned int exceptionCode) {
    return exceptionCode == EXCEPTION_ACCESS_VIOLATION
        ? EXCEPTION_EXECUTE_HANDLER
        : EXCEPTION_CONTINUE_SEARCH;
}

void logAddressOwner(const char *label, ULONG_PTR address) {
    HMODULE module = nullptr;
    char path[MAX_PATH]{};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &module) &&
        GetModuleFileNameA(module, path, sizeof(path))) {
        logf("%s=%p module=%p %s\n", label, reinterpret_cast<void *>(address), module, path);
        return;
    }
    logf("%s=%p module=<unknown>\n", label, reinterpret_cast<void *>(address));
}

FARPROC realProc(WORD ordinal) {
    if (!g_realXlive) {
        g_realXlive = LoadLibraryA("C:\\Windows\\SysWOW64\\xlive.dll");
        logf("Load real xlive.dll -> %p\n", g_realXlive);
    }
    return g_realXlive ? GetProcAddress(g_realXlive, MAKEINTRESOURCEA(ordinal)) : nullptr;
}

template <typename Fn>
Fn realFn(WORD ordinal) {
    return reinterpret_cast<Fn>(realProc(ordinal));
}

LONG WINAPI dumpUnhandledException(EXCEPTION_POINTERS *exceptionInfo) {
    if (!exceptionInfo || !exceptionInfo->ExceptionRecord ||
        exceptionInfo->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    const auto faultAddress = reinterpret_cast<ULONG_PTR>(exceptionInfo->ExceptionRecord->ExceptionAddress);
    const auto gameBase = reinterpret_cast<ULONG_PTR>(GetModuleHandleA("MKHDGame.exe"));
    if (!gameBase || faultAddress != gameBase + 0x000E8EE3) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

#if defined(_M_IX86)
    auto *ctx = exceptionInfo->ContextRecord;
    if (ctx && ctx->Ebx == 1 && ctx->Ebp) {
        const auto restored = *reinterpret_cast<DWORD *>(ctx->Ebp + 8);
        logf("compat fault ctx eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx eip=%08lx restored=%08lx arg2=%08lx\n",
             ctx->Eax, ctx->Ebx, ctx->Ecx, ctx->Edx, ctx->Esi, ctx->Edi, ctx->Ebp, ctx->Esp,
             ctx->Eip, restored, *reinterpret_cast<DWORD *>(ctx->Ebp + 12));
        logAddressOwner("compat fault eax", ctx->Eax);
        logAddressOwner("compat fault edi", ctx->Edi);
        if (ctx->Edi > 0x10000) {
            __try {
                const auto vtable = *reinterpret_cast<DWORD *>(ctx->Edi);
                const auto method12c = *reinterpret_cast<DWORD *>(vtable + 0x12C);
                logf("compat callback object=%08lx vtable=%08lx method+12c=%08lx\n",
                     ctx->Edi, vtable, method12c);
                logAddressOwner("compat callback method+12c", method12c);
            } __except (handleAccessViolationOnly(GetExceptionCode())) {
                logf("compat callback object unreadable edi=%08lx\n", ctx->Edi);
            }
        }
        if (restored > 0x10000) {
            __try {
                const auto field78 = *reinterpret_cast<DWORD *>(restored + 0x78);
                const auto fieldA4 = *reinterpret_cast<WORD *>(restored + 0xA4);
                const auto fieldA8 = *reinterpret_cast<DWORD *>(restored + 0xA8);
                const auto fieldAC = *reinterpret_cast<DWORD *>(restored + 0xAC);
                logf("compat object fields obj=%08lx +78=%08lx +a4=%04x +a8=%08lx +ac=%08lx\n",
                     restored, field78, fieldA4, fieldA8, fieldAC);
                logAddressOwner("compat object callback", fieldAC);
            } __except (handleAccessViolationOnly(GetExceptionCode())) {
                logf("compat object fields unreadable obj=%08lx\n", restored);
            }
        }
        if (restored > 0x10000) {
            logf("compat restored ebx=%08lx from [ebp+8] at game+000e8ee3\n", restored);
            ctx->Ebx = restored;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
#endif

    return EXCEPTION_CONTINUE_SEARCH;
}

ULONG __stdcall dummyAddRef(void *) {
    return 1;
}

ULONG __stdcall dummyRelease(void *) {
    return 1;
}

HRESULT __stdcall dummyVoiceLock(void *, DWORD lockType) {
    logf("XHVEngine::Lock %lu\n", lockType);
    return S_OK;
}

HRESULT __stdcall dummyVoiceLocalModes(void *, DWORD userIndex, const DWORD *, DWORD count) {
    logf("XHVEngine::LocalModes user=%lu count=%lu\n", userIndex, count);
    return S_OK;
}

HRESULT __stdcall dummyVoiceRemoteModes(void *, ULONGLONG xuid, const DWORD *, DWORD count) {
    logf("XHVEngine::RemoteModes xuid=%016llx count=%lu\n", xuid, count);
    return S_OK;
}

HRESULT __stdcall dummyVoiceSetMaxDecodePackets(void *, DWORD maxDecodePackets) {
    logf("XHVEngine::SetMaxDecodePackets %lu\n", maxDecodePackets);
    return S_OK;
}

HRESULT __stdcall dummyVoiceRegisterLocalTalker(void *, DWORD userIndex) {
    logf("XHVEngine::RegisterLocalTalker %lu\n", userIndex);
    return S_OK;
}

HRESULT __stdcall dummyVoiceUnregisterLocalTalker(void *, DWORD userIndex) {
    logf("XHVEngine::UnregisterLocalTalker %lu\n", userIndex);
    return S_OK;
}

HRESULT __stdcall dummyVoiceRegisterRemoteTalker(void *, ULONGLONG xuid, void *, void *, void *) {
    logf("XHVEngine::RegisterRemoteTalker %016llx\n", xuid);
    return S_OK;
}

HRESULT __stdcall dummyVoiceUnregisterRemoteTalker(void *, ULONGLONG xuid) {
    logf("XHVEngine::UnregisterRemoteTalker %016llx\n", xuid);
    return S_OK;
}

HRESULT __stdcall dummyVoiceGetRemoteTalkers(void *, DWORD *remoteTalkerCount, ULONGLONG *) {
    logf("XHVEngine::GetRemoteTalkers\n");
    if (remoteTalkerCount) {
        *remoteTalkerCount = 0;
    }
    return S_OK;
}

BOOL __stdcall dummyVoiceIsHeadsetPresent(void *, DWORD userIndex) {
    logf("XHVEngine::IsHeadsetPresent %lu\n", userIndex);
    return FALSE;
}

BOOL __stdcall dummyVoiceIsLocalTalking(void *, DWORD userIndex) {
    logf("XHVEngine::IsLocalTalking %lu\n", userIndex);
    return FALSE;
}

BOOL __stdcall dummyVoiceIsRemoteTalking(void *, ULONGLONG xuid) {
    logf("XHVEngine::IsRemoteTalking %016llx\n", xuid);
    return FALSE;
}

DWORD __stdcall dummyVoiceGetDataReadyFlags(void *) {
    logf("XHVEngine::GetDataReadyFlags\n");
    return 0;
}

HRESULT __stdcall dummyVoiceGetLocalChatData(void *, DWORD userIndex, BYTE *, DWORD *chatDataSize, DWORD *packetCount) {
    logf("XHVEngine::GetLocalChatData user=%lu\n", userIndex);
    if (chatDataSize) {
        *chatDataSize = 0;
    }
    if (packetCount) {
        *packetCount = 0;
    }
    return S_OK;
}

HRESULT __stdcall dummyVoiceSetPlaybackPriority(void *, ULONGLONG xuid, DWORD userIndex, DWORD priority) {
    logf("XHVEngine::SetPlaybackPriority xuid=%016llx user=%lu priority=%lu\n", xuid, userIndex, priority);
    return S_OK;
}

HRESULT __stdcall dummyVoiceSubmitIncomingChatData(void *, ULONGLONG xuid, const BYTE *, DWORD *chatDataSize) {
    logf("XHVEngine::SubmitIncomingChatData xuid=%016llx\n", xuid);
    if (chatDataSize) {
        *chatDataSize = 0;
    }
    return S_OK;
}

void *g_dummyVoiceVtable[] = {
    reinterpret_cast<void *>(dummyAddRef),
    reinterpret_cast<void *>(dummyRelease),
    reinterpret_cast<void *>(dummyVoiceLock),
    reinterpret_cast<void *>(dummyVoiceLocalModes),
    reinterpret_cast<void *>(dummyVoiceLocalModes),
    reinterpret_cast<void *>(dummyVoiceRemoteModes),
    reinterpret_cast<void *>(dummyVoiceRemoteModes),
    reinterpret_cast<void *>(dummyVoiceSetMaxDecodePackets),
    reinterpret_cast<void *>(dummyVoiceRegisterLocalTalker),
    reinterpret_cast<void *>(dummyVoiceUnregisterLocalTalker),
    reinterpret_cast<void *>(dummyVoiceRegisterRemoteTalker),
    reinterpret_cast<void *>(dummyVoiceUnregisterRemoteTalker),
    reinterpret_cast<void *>(dummyVoiceGetRemoteTalkers),
    reinterpret_cast<void *>(dummyVoiceIsHeadsetPresent),
    reinterpret_cast<void *>(dummyVoiceIsLocalTalking),
    reinterpret_cast<void *>(dummyVoiceIsRemoteTalking),
    reinterpret_cast<void *>(dummyVoiceGetDataReadyFlags),
    reinterpret_cast<void *>(dummyVoiceGetLocalChatData),
    reinterpret_cast<void *>(dummyVoiceSetPlaybackPriority),
    reinterpret_cast<void *>(dummyVoiceSubmitIncomingChatData),
};

void *g_dummyVoiceEngine = g_dummyVoiceVtable;

void completeLocalSignin(const char *source) {
    logf("%s -> local profile selected\n", source);
    g_signedIn = true;
    g_pendingSigninNotification = true;
    if (g_notifyListener) {
        SetEvent(g_notifyListener);
    }
}

void queueUiNotification(bool open) {
    if (open) {
        g_pendingUiOpenNotification = true;
    } else {
        g_pendingUiCloseNotification = true;
    }
    if (g_notifyListener) {
        SetEvent(g_notifyListener);
    }
}

void startGuideSigninFlow(const char *source) {
    if (g_guideUiOpen) {
        return;
    }
    logf("%s -> faux guide opened\n", source);
    g_guideUiOpen = true;
    g_guideSigninFramesRemaining = 90;
    queueUiNotification(true);
}

void startGuideUiPulse(const char *source) {
    if (g_guideUiOpen) {
        return;
    }
    logf("%s -> faux guide opened\n", source);
    g_guideUiOpen = true;
    g_guideSigninFramesRemaining = 60;
    queueUiNotification(true);
}

void pumpGuideSigninFlow() {
    if (!g_guideUiOpen) {
        return;
    }
    if (g_guideSigninFramesRemaining > 0) {
        --g_guideSigninFramesRemaining;
        if (g_guideSigninFramesRemaining == 60 || g_guideSigninFramesRemaining == 30) {
            logf("faux guide waiting frames=%d\n", g_guideSigninFramesRemaining);
        }
        return;
    }

    if (!g_signedIn) {
        completeLocalSignin("faux guide");
    } else {
        g_pendingSigninNotification = true;
        if (g_notifyListener) {
            SetEvent(g_notifyListener);
        }
    }
    g_guideUiOpen = false;
    queueUiNotification(false);
    logf("faux guide closed\n");
    if (g_replayEnterAfterSignin) {
        g_replayEnterAfterSignin = false;
        pulseGameWindowEnter(g_deferredEnterHwnd, g_deferredEnterLParam);
    }
}

void pulseGameWindowEnter(HWND hwnd, LPARAM originalLParam) {
    if (!hwnd || g_postedEnterPulse) {
        return;
    }

    g_postedEnterPulse = true;
    logf("pulse game window enter hwnd=%p\n", hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);

    const LPARAM keyDownLParam = originalLParam ? originalLParam : 0x001C0001;
    const LPARAM keyUpLParam = keyDownLParam | 0xC0000000;
    PostMessageA(hwnd, WM_KEYDOWN, VK_RETURN, keyDownLParam);
    PostMessageA(hwnd, WM_KEYUP, VK_RETURN, keyUpLParam);
}

void logf(const char *format, ...) {
    if (!g_log) {
        return;
    }

    if (g_logLockReady) {
        EnterCriticalSection(&g_logLock);
    }

    SYSTEMTIME t{};
    GetLocalTime(&t);
    std::fprintf(g_log, "%02u/%02u/%04u %02u:%02u:%02u.%03u ",
                 t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);

    va_list args;
    va_start(args, format);
    std::vfprintf(g_log, format, args);
    va_end(args);
    std::fflush(g_log);

    if (g_logLockReady) {
        LeaveCriticalSection(&g_logLock);
    }
}

void logBytes(const char *label, const void *data, size_t size) {
    if (!data) {
        logf("%s=null\n", label);
        return;
    }
    const auto bytes = static_cast<const unsigned char *>(data);
    char line[160]{};
    char *out = line;
    size_t remaining = sizeof(line);
    for (size_t i = 0; i < size && remaining > 4; ++i) {
        int written = std::snprintf(out, remaining, "%02X ", bytes[i]);
        if (written <= 0 || static_cast<size_t>(written) >= remaining) {
            break;
        }
        out += written;
        remaining -= static_cast<size_t>(written);
    }
    logf("%s=%p %s\n", label, data, line);
}

DWORD localXuid64Low() {
    return kLocalXuidLow;
}

DWORD localXuid64High() {
    return kLocalXuidHigh;
}

template <typename T>
void zeroOut(T *value) {
    if (value) {
        std::memset(value, 0, sizeof(T));
    }
}

void copyLocalProfileName(char *buffer, size_t bufferLen) {
    if (!buffer || bufferLen == 0) {
        return;
    }

    std::snprintf(buffer, bufferLen, "%s", kLocalProfileName);
}

struct XUSER_SIGNIN_INFO_LOCAL {
    DWORD xuidL;
    DWORD xuidH;
    DWORD dwInfoFlags;
    DWORD UserSigninState;
    DWORD dwGuestNumber;
    DWORD dwSponsorUserIndex;
    CHAR szUserName[16];
};

struct XHV_INIT_PARAMS_LOCAL {
    DWORD dwMaxLocalTalkers;
    DWORD dwMaxRemoteTalkers;
    DWORD dwNumLocalTalkerEnabledModes;
    DWORD *localTalkerEnabledModes;
    DWORD dwNumRemoteTalkerEnabledModes;
    DWORD *remoteTalkerEnabledModes;
    HWND hwndFocus;
    BOOL bCustomVADProvided;
    void *pfnMicrophoneRawDataReady;
    void *pfnVoiceDataReceived;
    void *pfnPlayerMuteStateChanged;
};

struct XLIVE_INPUT_INFO_LOCAL {
    UINT cbSize;
    HWND hWnd;
    UINT uMsg;
    WPARAM wParam;
    LPARAM lParam;
    BOOL fHandled;
    LRESULT lRet;
};
}

extern "C" int __stdcall XWSAStartup(WORD, LPWSADATA data) {
    logf("XWSAStartup\n");
    if (data) {
        std::memset(data, 0, sizeof(WSADATA));
        data->wVersion = 2;
        data->wHighVersion = 2;
    }
    return kOk;
}

extern "C" int __stdcall XLiveInitializeEx(void *initInfo, DWORD version);

extern "C" void __stdcall XWSACleanup() { logf("XWSACleanup\n"); }
extern "C" SOCKET __stdcall XCreateSocket(int, int, int) { logf("XCreateSocket\n"); return INVALID_SOCKET; }
extern "C" int __stdcall XSockeClose(SOCKET) { logf("XSockeClose\n"); return kOk; }
extern "C" int __stdcall XSocketShutdown(SOCKET, int) { logf("XSocketShutdown\n"); return kOk; }
extern "C" int __stdcall XSocketIOCTLSocket(SOCKET, long, long *) { logf("XSocketIOCTLSocket\n"); return kOk; }
extern "C" int __stdcall XSocketSetSockOpt(SOCKET, DWORD, DWORD, DWORD, DWORD) { logf("XSocketSetSockOpt\n"); return kOk; }
extern "C" int __stdcall XSocketGetSockOpt(SOCKET, DWORD, DWORD, char *optval, int *optlen) {
    logf("XSocketGetSockOpt\n");
    if (optval && optlen && *optlen > 0) {
        std::memset(optval, 0, static_cast<size_t>(*optlen));
    }
    return kOk;
}
extern "C" int __stdcall XSocketGetSockName(SOCKET, sockaddr_in *name, int *namelen) {
    logf("XSocketGetSockName\n");
    if (name && namelen && *namelen >= static_cast<int>(sizeof(sockaddr_in))) {
        std::memset(name, 0, sizeof(sockaddr_in));
        name->sin_addr.S_un.S_addr = 0x0100007F;
    }
    return kOk;
}
extern "C" SOCKET __stdcall XSocketBind(SOCKET, sockaddr_in *, int *) { logf("XSocketBind\n"); return INVALID_SOCKET; }
extern "C" int __stdcall XSocketConnect(SOCKET, sockaddr_in *, int *) { logf("XSocketConnect\n"); return kOk; }
extern "C" int __stdcall XSocketListen(SOCKET, int) { logf("XSocketListen\n"); return kOk; }
extern "C" SOCKET __stdcall XSocketAccept(SOCKET, sockaddr_in *, int *) { logf("XSocketAccept\n"); return INVALID_SOCKET; }
extern "C" int __stdcall XSocketSelect(int, fd_set *, fd_set *, fd_set *, const timeval *) { logf("XSocketSelect\n"); return kOk; }
extern "C" int __stdcall XSocketRecv(SOCKET, char *, int, int) { return 0; }
extern "C" int __stdcall XSocketRecvFrom(SOCKET, char *, int, int, sockaddr_in *, int) { return 0; }
extern "C" int __stdcall XSocketSend(SOCKET, char *, int len, int) { return len; }
extern "C" int __stdcall XSocketSendTo(SOCKET, char *, int len, int, sockaddr_in *, int) { return len; }
extern "C" int __stdcall XWSAGetLastError() { return WSAENETDOWN; }
extern "C" WORD __stdcall XSocketNTOHS(WORD n) { return static_cast<WORD>(((n & 0xFF00) >> 8) | ((n & 0xFF) << 8)); }

extern "C" int __stdcall XNetStartup(void *params) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(void *);
    if (auto fn = realFn<Fn>(51)) {
        const int result = fn(params);
        logf("XNetStartup real -> %d\n", result);
        if (result == 0) {
            return result;
        }
    }
#endif
    logf("XNetStartup params=%p\n", params);
    logBytes("XNetStartup bytes", params, 32);
    return kOk;
}
extern "C" int __stdcall XNetCleanup() { logf("XNetCleanup\n"); return kOk; }
extern "C" int __stdcall XNetRandom(BYTE *bytes, DWORD count) {
    logf("XNetRandom %lu\n", count);
    for (DWORD i = 0; bytes && i < count; ++i) {
        bytes[i] = static_cast<BYTE>(std::rand());
    }
    return kOk;
}
extern "C" int __stdcall XNetRegisterKey(DWORD, DWORD) { return kOk; }
extern "C" int __stdcall XNetUnregisterKey(DWORD) { return kOk; }
extern "C" int __stdcall XNetXnAddrToInAddr(DWORD, DWORD, DWORD *addr) { if (addr) *addr = 0; return kOk; }
extern "C" DWORD __stdcall XNetServerToInAddr(DWORD, DWORD, DWORD) { return 0; }
extern "C" int __stdcall XNetUnregisterInAddr(DWORD) { return kOk; }
extern "C" int __stdcall XNetConnect(DWORD) { return kOk; }
extern "C" int __stdcall XNetGetConnectStatus(DWORD) { return kOk; }
extern "C" int __stdcall XNetDnsLookup(const char *, DWORD, void **dns) { if (dns) *dns = nullptr; return 1; }
extern "C" int __stdcall XNetDnsRelease(void *) { return kOk; }
extern "C" DWORD __stdcall XNetQosListen(DWORD, DWORD, DWORD, DWORD, DWORD) { return kOk; }
extern "C" DWORD __stdcall XNetQosLookup(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) { return kOk; }
extern "C" DWORD __stdcall XNetQosRelease(DWORD) { return kOk; }
extern "C" DWORD __stdcall XNetGetTitleXnAddr(DWORD *addr) { if (addr) *addr = 0x0100007F; return 4; }
extern "C" DWORD __stdcall XNetGetEthernetLinkStatus() { return 1; }
extern "C" DWORD __stdcall XNetQosGetListenStats(DWORD, DWORD) { return kOk; }
extern "C" DWORD __stdcall XNetGetOpt(DWORD optionId, void *value, DWORD *valueSize) {
    logf("XNetGetOpt option=%lu value=%p size=%p\n", optionId, value, valueSize);
    if (value && valueSize) {
        std::memset(value, 0, *valueSize);
    }
    return kOk;
}
extern "C" DWORD __stdcall XNetSetOpt(DWORD optionId, const void *value, DWORD valueSize) {
    logf("XNetSetOpt option=%lu value=%p size=%lu\n", optionId, value, valueSize);
    return kOk;
}
extern "C" DWORD __stdcall XNetGetSystemLinkPort() { logf("XNetGetSystemLinkPort\n"); return 14000; }
extern "C" DWORD __stdcall XNetSetSystemLinkPort(DWORD port) { logf("XNetSetSystemLinkPort %lu\n", port); return kOk; }

extern "C" int __stdcall XNotifyGetNext(HANDLE listener, DWORD filter, DWORD *id, void *param) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(HANDLE, DWORD, DWORD *, void *);
    if (auto fn = realFn<Fn>(651)) {
        const int result = fn(listener, filter, id, param);
        logf("XNotifyGetNext real -> %d id=%lu\n", result, id ? *id : 0);
        return result;
    }
#endif
    logf("XNotifyGetNext listener=%p filter=%lu\n", listener, filter);
    if (!listener || !id) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *id = 0;
    if (g_pendingUiOpenNotification && (filter == 0 || filter == kXnSysUi)) {
        g_pendingUiOpenNotification = false;
        *id = kXnSysUi;
        if (param) {
            *static_cast<BOOL *>(param) = TRUE;
        }
        logf("XNotifyGetNext -> XN_SYS_UI value=1\n");
        return TRUE;
    }
    if (g_pendingUiCloseNotification && (filter == 0 || filter == kXnSysUi)) {
        g_pendingUiCloseNotification = false;
        *id = kXnSysUi;
        if (param) {
            *static_cast<BOOL *>(param) = FALSE;
        }
        logf("XNotifyGetNext -> XN_SYS_UI value=0\n");
        return TRUE;
    }
    if (g_pendingSigninNotification && (filter == 0 || filter == kXnSysSigninChanged)) {
        g_pendingSigninNotification = false;
        *id = kXnSysSigninChanged;
        if (param) {
            *static_cast<DWORD *>(param) = 1;
        }
        logf("XNotifyGetNext -> XN_SYS_SIGNINCHANGED value=1\n");
        return TRUE;
    }
    ResetEvent(listener);
    if (param) std::memset(param, 0, sizeof(DWORD));
    return FALSE;
}
extern "C" void __stdcall XNotifyPositionUI(DWORD position) {
#ifdef GFWL_PROXY_EARLY
    using Fn = void(__stdcall *)(DWORD);
    if (auto fn = realFn<Fn>(652)) {
        fn(position);
        logf("XNotifyPositionUI real %lu\n", position);
        return;
    }
#endif
    logf("XNotifyPositionUI %lu\n", position);
}
extern "C" DWORD __stdcall XGetOverlappedExtendedError(void *) { return kOk; }
extern "C" DWORD __stdcall XGetOverlappedResult(void *, DWORD *result, DWORD) { if (result) *result = 0; return kOk; }

extern "C" HRESULT __stdcall XLiveInput(XLIVE_INPUT_INFO_LOCAL *inputInfo) {
#ifdef GFWL_PROXY_EARLY
    using Fn = HRESULT(__stdcall *)(XLIVE_INPUT_INFO_LOCAL *);
    if (auto fn = realFn<Fn>(5001)) {
        const HRESULT result = fn(inputInfo);
        if (inputInfo && (inputInfo->uMsg == WM_KEYDOWN || inputInfo->uMsg == WM_SYSKEYDOWN) &&
            inputInfo->wParam == VK_RETURN) {
            logf("XLiveInput real enter -> %08lx handled=%d ret=%ld\n",
                 static_cast<DWORD>(result), inputInfo->fHandled ? 1 : 0, static_cast<long>(inputInfo->lRet));
        } else if (!g_loggedLiveInput) {
            logf("XLiveInput real inputInfo=%p -> %08lx\n", inputInfo, static_cast<DWORD>(result));
            g_loggedLiveInput = true;
        }
        return result;
    }
#endif
    if (!g_loggedLiveInput) {
        logf("XLiveInput inputInfo=%p\n", inputInfo);
        g_loggedLiveInput = true;
    }
    if (inputInfo) {
        inputInfo->fHandled = FALSE;
        inputInfo->lRet = 1;
        if ((inputInfo->uMsg == WM_KEYDOWN || inputInfo->uMsg == WM_SYSKEYDOWN) &&
            inputInfo->wParam == VK_RETURN) {
            logf("XLiveInput enter signedIn=%d hwnd=%p msg=%u\n",
                 g_signedIn ? 1 : 0, inputInfo->hWnd, inputInfo->uMsg);
        }
    }
    return 1;
}
extern "C" int __stdcall XLiveInitialize(void *initInfo) {
    logf("XLiveInitialize initInfo=%p\n", initInfo);
    return XLiveInitializeEx(initInfo, 0);
}
extern "C" int __stdcall XLiveRender() {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)();
    if (auto fn = realFn<Fn>(5002)) {
        const int result = fn();
        if (g_renderLogCount < 5) {
            logf("XLiveRender real -> %d\n", result);
            ++g_renderLogCount;
        }
        return result;
    }
#endif
    if (g_renderLogCount < 5) {
        logf("XLiveRender\n");
        ++g_renderLogCount;
    }
    return kOk;
}
extern "C" int __stdcall XLiveUninitialize() {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)();
    if (auto fn = realFn<Fn>(5003)) {
        const int result = fn();
        logf("XLiveUninitialize real -> %d\n", result);
        return result;
    }
#endif
    logf("XLiveUninitialize\n");
    return kOk;
}
extern "C" HRESULT __stdcall XLiveOnDestroyDevice() { return S_OK; }
extern "C" HRESULT __stdcall XLiveOnCreateDevice(DWORD device, DWORD params) {
    logf("XLiveOnCreateDevice %08lx %08lx\n", device, params);
    return S_OK;
}
extern "C" int __stdcall XLiveOnResetDevice(DWORD device) { logf("XLiveOnResetDevice %08lx\n", device); return kOk; }
extern "C" int __stdcall XHVCreateEngine(XHV_INIT_PARAMS_LOCAL *initParams, HANDLE *workerThreadHandle, void **engine) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(XHV_INIT_PARAMS_LOCAL *, HANDLE *, void **);
    if (auto fn = realFn<Fn>(5008)) {
        const int result = fn(initParams, workerThreadHandle, engine);
        logf("XHVCreateEngine real -> %d engine=%p\n", result, engine ? *engine : nullptr);
        if (result == kOk && engine && *engine) {
            return result;
        }
    }
#endif
    if (engine) {
        *engine = nullptr;
    }
    logf("XHVCreateEngine initParams=%p workerThreadHandle=%p result=%p\n", initParams, workerThreadHandle, engine);
    logBytes("XHVCreateEngine bytes", initParams, 44);
    if (!initParams || !engine || workerThreadHandle) {
        logf("XHVCreateEngine -> %08lx\n", kInvalidArg);
        return kInvalidArg;
    }
    *engine = &g_dummyVoiceEngine;
    logf("XHVCreateEngine -> %08lx engine=%p\n", kOk, *engine);
    return kOk;
}
extern "C" DWORD __stdcall XLiveSetSponsorToken(LPCWSTR token, DWORD titleId) {
    (void)token;
#ifdef GFWL_PROXY_EARLY
    using Fn = DWORD(__stdcall *)(LPCWSTR, DWORD);
    if (auto fn = realFn<Fn>(5026)) {
        const DWORD result = fn(token, titleId);
        logf("XLiveSetSponsorToken real 0x%08lx -> %lu\n", titleId, result);
        return result;
    }
#endif
    logf("XLiveSetSponsorToken 0x%08lx\n", titleId);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveRegisterDataSection(LPCWSTR sectionName, BYTE *sectionData, DWORD sectionSize) {
    logf("XLiveRegisterDataSection name=%p data=%p size=%lu\n", sectionName, sectionData, sectionSize);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveUnregisterDataSection(LPCWSTR sectionName) {
    logf("XLiveUnregisterDataSection name=%p\n", sectionName);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveUpdateHashes(DWORD a, DWORD b) {
    logf("XLiveUpdateHashes %lu %lu\n", a, b);
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferAllocate(DWORD size, void **buffer) {
    logf("XLivePBufferAllocate size=%lu buffer=%p\n", size, buffer);
    if (!buffer) return kInvalidArg;
    *buffer = std::calloc(1, size ? size : 1);
    return *buffer ? S_OK : E_OUTOFMEMORY;
}
extern "C" HRESULT __stdcall XLivePBufferFree(void *buffer) {
    logf("XLivePBufferFree %p\n", buffer);
    std::free(buffer);
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferGetByte(void *buffer, DWORD offset, BYTE *value) {
    if (!buffer || !value) return kInvalidArg;
    *value = *(static_cast<BYTE *>(buffer) + offset);
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferSetByte(void *buffer, DWORD offset, BYTE value) {
    if (!buffer) return kInvalidArg;
    *(static_cast<BYTE *>(buffer) + offset) = value;
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferGetDWORD(void *buffer, DWORD offset, DWORD *value) {
    if (!buffer || !value) return kInvalidArg;
    std::memcpy(value, static_cast<BYTE *>(buffer) + offset, sizeof(*value));
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferSetDWORD(void *buffer, DWORD offset, DWORD value) {
    if (!buffer) return kInvalidArg;
    std::memcpy(static_cast<BYTE *>(buffer) + offset, &value, sizeof(value));
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferGetByteArray(void *buffer, DWORD offset, BYTE *out, DWORD size) {
    if (!buffer || (!out && size)) return kInvalidArg;
    if (out && size) std::memcpy(out, static_cast<BYTE *>(buffer) + offset, size);
    return S_OK;
}
extern "C" HRESULT __stdcall XLivePBufferSetByteArray(void *buffer, DWORD offset, const BYTE *data, DWORD size) {
    if (!buffer || (!data && size)) return kInvalidArg;
    if (data && size) std::memcpy(static_cast<BYTE *>(buffer) + offset, data, size);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveGetUpdateInformation(void *) { logf("XLiveGetUpdateInformation\n"); return kNotInitialized; }
extern "C" HRESULT __stdcall XLiveUpdateSystem(LPCWSTR) { logf("XLiveUpdateSystem\n"); return S_OK; }
extern "C" HRESULT __stdcall XLiveGetLiveIdError(HRESULT *auth, HRESULT *request, LPWSTR url, DWORD *urlSize) {
    if (auth) *auth = S_OK;
    if (request) *request = S_OK;
    if (urlSize) *urlSize = 0;
    if (url) *url = 0;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveUninstallTitle(DWORD titleId) { logf("XLiveUninstallTitle %lu\n", titleId); return S_OK; }
extern "C" DWORD __stdcall XLiveLoadLibraryEx(LPCWSTR path, HINSTANCE *module, DWORD flags) {
    logf("XLiveLoadLibraryEx path=%p flags=%lu\n", path, flags);
    if (!module) return kInvalidParameter;
    *module = LoadLibraryW(path);
    return *module ? kOk : GetLastError();
}
extern "C" DWORD __stdcall XLiveFreeLibrary(HINSTANCE module) {
    logf("XLiveFreeLibrary %p\n", module);
    return FreeLibrary(module) ? kOk : GetLastError();
}
extern "C" BOOL __stdcall XLivePreTranslateMessage(const MSG *msg) {
#ifdef GFWL_PROXY_EARLY
    using Fn = BOOL(__stdcall *)(const MSG *);
    if (auto fn = realFn<Fn>(5030)) {
        const BOOL result = fn(msg);
        if (!g_loggedPreTranslate) {
            logf("XLivePreTranslateMessage real first msg=%p -> %d\n", msg, result ? 1 : 0);
            g_loggedPreTranslate = true;
        }
        if (msg && (msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN ||
                    msg->message == WM_KEYUP || msg->message == WM_SYSKEYUP) &&
            msg->wParam == VK_RETURN) {
            logf("XLivePreTranslateMessage real enter hwnd=%p msg=%u -> %d\n",
                 msg->hwnd, msg->message, result ? 1 : 0);
        }
        return result;
    }
#endif
    if (!g_loggedPreTranslate) {
        logf("XLivePreTranslateMessage first msg=%p\n", msg);
        g_loggedPreTranslate = true;
    }
    if (msg && (msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN ||
                msg->message == WM_KEYUP || msg->message == WM_SYSKEYUP) &&
        msg->wParam == VK_RETURN) {
        logf("XLivePreTranslateMessage enter hwnd=%p msg=%u\n", msg->hwnd, msg->message);
    }
    return FALSE;
}
extern "C" int __stdcall XLiveSetDebugLevel(DWORD level, DWORD *oldLevel) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(DWORD, DWORD *);
    if (auto fn = realFn<Fn>(5031)) {
        const int result = fn(level, oldLevel);
        logf("XLiveSetDebugLevel real %lu -> %d old=%lu\n", level, result, oldLevel ? *oldLevel : 0);
        return result;
    }
#endif
    logf("XLiveSetDebugLevel %lu\n", level);
    if (oldLevel) *oldLevel = 0;
    return kOk;
}
extern "C" HRESULT __stdcall XLiveVerifyArcadeLicense(DWORD *result) {
    logf("XLiveVerifyArcadeLicense\n");
    if (result) *result = 1;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveProtectData(const BYTE *data, DWORD dataSize, BYTE *out, DWORD *outSize, HANDLE) {
    if (outSize && (!out || *outSize < dataSize)) {
        *outSize = dataSize;
        return HRESULT_FROM_WIN32(kInsufficientBuffer);
    }
    if (out && data && dataSize) std::memcpy(out, data, dataSize);
    if (outSize) *outSize = dataSize;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveUnprotectData(const BYTE *data, DWORD dataSize, BYTE *out, DWORD *outSize, HANDLE handle) {
    return XLiveProtectData(data, dataSize, out, outSize, handle);
}
extern "C" HRESULT __stdcall XLiveCreateProtectedDataContext(DWORD, HANDLE *handle) {
    if (handle) *handle = reinterpret_cast<HANDLE>(1);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveQueryProtectedDataInformation(HANDLE, DWORD *size) {
    if (size) *size = 0;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveCloseProtectedDataContext(HANDLE) { return S_OK; }
extern "C" HRESULT __stdcall XLiveVerifyDataFile(LPCWSTR) { return S_OK; }
extern "C" int __stdcall XLiveInitializeEx(void *initInfo, DWORD version) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(void *, DWORD);
    if (auto fn = realFn<Fn>(5297)) {
        const int result = fn(initInfo, version);
        logf("XLiveInitializeEx real version=%lu -> %d\n", version, result);
        if (result == kOk) {
            return result;
        }
    }
#endif
    logf("XLiveInitializeEx initInfo=%p version=%lu\n", initInfo, version);
    logBytes("XLiveInitializeEx bytes", initInfo, 64);
    if (!initInfo) {
        return kInvalidArg;
    }
    return kOk;
}

extern "C" int __stdcall XShowMessagesUI(DWORD) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XShowGameInviteUI(DWORD, void *, DWORD, LPCWSTR) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XShowMessageComposeUI(DWORD, void *, DWORD, void *) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XShowFriendRequestUI(DWORD, DWORD, DWORD) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XShowCustomPlayerListUI(DWORD, DWORD, DWORD, DWORD, DWORD) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XShowPlayerReviewUI(DWORD, DWORD, DWORD) { return kOk; }
extern "C" int __stdcall XShowGuideUI(DWORD) { return kOk; }
extern "C" int __stdcall XShowKeyboardUI(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) { return kOk; }
extern "C" int __stdcall XShowAchievementsUI(DWORD) { return kOk; }
extern "C" int __stdcall XShowArcadeUI(DWORD) { return kOk; }
extern "C" int __stdcall XCloseHandle(DWORD handle) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(DWORD);
    if (auto fn = realFn<Fn>(5251)) {
        const int result = fn(handle);
        logf("XCloseHandle real %08lx -> %d\n", handle, result);
        return result;
    }
#endif
    if (handle && handle != 1 && handle != reinterpret_cast<DWORD>(INVALID_HANDLE_VALUE)) {
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    }
    return kOk;
}
extern "C" int __stdcall XShowGamerCardUI(DWORD, DWORD, DWORD) { return kOk; }
extern "C" int __stdcall XCancelOverlapped(void *) { return kOk; }
extern "C" int __stdcall XEnumerateBack(HANDLE, void *, DWORD, DWORD *count, void *) { if (count) *count = 0; return kNoMoreFiles; }
extern "C" int __stdcall XEnumerate(HANDLE, void *, DWORD, DWORD *count, void *) { if (count) *count = 0; return kNoMoreFiles; }
extern "C" HRESULT __stdcall XLiveManageCredentials(LPCWSTR, LPCWSTR, DWORD, void *) { return S_OK; }
extern "C" HRESULT __stdcall XLiveSignout(DWORD, void *) {
    logf("XLiveSignout\n");
    g_signedIn = false;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveSignin(PWSTR, PWSTR, DWORD, void *) {
    completeLocalSignin("XLiveSignin");
    return S_OK;
}
extern "C" int __stdcall XShowSigninUI(DWORD users, DWORD flags) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(DWORD, DWORD);
    if (auto fn = realFn<Fn>(5260)) {
        const int result = fn(users, flags);
        logf("XShowSigninUI real users=%lu flags=%lu -> %d\n", users, flags, result);
        if (result == kOk) {
            completeLocalSignin("XShowSigninUI real");
            return result;
        }
    }
#endif
    logf("XShowSigninUI users=%lu flags=%lu\n", users, flags);
    completeLocalSignin("XShowSigninUI");
    return kOk;
}
extern "C" int __stdcall XUserGetXUID(DWORD userIndex, DWORD *xuidLow, DWORD *xuidHigh) {
    logf("XUserGetXUID user=%lu signedIn=%d\n", userIndex, g_signedIn ? 1 : 0);
    if (userIndex != kLocalUserIndex || !g_signedIn) return kErrorNotLoggedOn;
    if (xuidLow) *xuidLow = localXuid64Low();
    if (xuidHigh) *xuidHigh = localXuid64High();
    return kOk;
}
extern "C" DWORD __stdcall XShowMessageBoxUI(DWORD, LPCWSTR, LPCWSTR, DWORD, const LPCWSTR *, DWORD,
                                             DWORD, void *result, void *) {
    if (result) {
        std::memset(result, 0, 8);
    }
    return kOk;
}

extern "C" int __stdcall XUserGetSigninState(DWORD userIndex) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(DWORD);
    if (auto fn = realFn<Fn>(5262)) {
        const int result = fn(userIndex);
        logf("XUserGetSigninState real %lu -> %d\n", userIndex, result);
        if (result != kSigninStateNotSignedIn) {
            return result;
        }
    }
#endif
    const DWORD state = (userIndex == kLocalUserIndex && g_signedIn)
        ? kSigninStateSignedInLocally
        : kSigninStateNotSignedIn;
    logf("XUserGetSigninState %lu -> %lu\n", userIndex, state);
    return state;
}
extern "C" int __stdcall XUserGetName(DWORD userIndex, char *buffer, DWORD bufferLen) {
    logf("XUserGetName %lu\n", userIndex);
    if (!buffer || bufferLen < std::strlen(kLocalProfileName) + 1) {
        return kInsufficientBuffer;
    }
    copyLocalProfileName(buffer, bufferLen);
    return kOk;
}
extern "C" int __stdcall XUserAreUsersFriends(DWORD, DWORD *, DWORD, DWORD *result, void *) { if (result) *result = 0; return kErrorNotLoggedOn; }
extern "C" int __stdcall XUserCheckPrivilege(DWORD userIndex, DWORD privilege, BOOL *value) {
    logf("XUserCheckPrivilege user=%lu privilege=%lu signedIn=%d\n",
         userIndex, privilege, g_signedIn ? 1 : 0);
    if (!value) {
        logf("XUserCheckPrivilege -> invalid parameter\n");
        return kInvalidParameter;
    }
    *value = FALSE;
    if (userIndex != kLocalUserIndex) {
        logf("XUserCheckPrivilege -> no such user\n");
        return kErrorNoSuchUser;
    }
    if (!g_signedIn) {
        logf("XUserCheckPrivilege -> not logged on\n");
        return kWinErrorNotLoggedOn;
    }
    *value = TRUE;
    logf("XUserCheckPrivilege -> ok value=1\n");
    return kOk;
}
extern "C" int __stdcall XUserGetSigninInfo(DWORD userIndex, DWORD flags, XUSER_SIGNIN_INFO_LOCAL *info) {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)(DWORD, DWORD, XUSER_SIGNIN_INFO_LOCAL *);
    if (auto fn = realFn<Fn>(5267)) {
        const int result = fn(userIndex, flags, info);
        logf("XUserGetSigninInfo real user=%lu flags=%lu -> %d", userIndex, flags, result);
        if (info) {
            logf(" out xuid=%08lx%08lx infoFlags=%lu state=%lu name=%s\n",
                 info->xuidH, info->xuidL, info->dwInfoFlags, info->UserSigninState, info->szUserName);
        } else {
            logf(" out=null\n");
        }
        if (result == kOk) {
            return result;
        }
    }
#endif
    logf("XUserGetSigninInfo user=%lu flags=%lu\n", userIndex, flags);
    if (!info) {
        return kErrorNotLoggedOn;
    }
    std::memset(info, 0, sizeof(*info));
    if (userIndex != kLocalUserIndex) {
        logf("XUserGetSigninInfo invalid user\n");
        return kErrorNotLoggedOn;
    }
    if (!g_signedIn) {
        logf("XUserGetSigninInfo not signed in\n");
        return kErrorNotReady;
    }
    info->xuidL = localXuid64Low();
    info->xuidH = localXuid64High();
    if (flags & 1) {
        info->xuidL = kInvalidXuidLow;
        info->xuidH = kInvalidXuidHigh;
    }
    info->dwInfoFlags = kSigninInfoFlagLiveEnabled;
    info->UserSigninState = kSigninStateSignedInLocally;
    copyLocalProfileName(info->szUserName, sizeof(info->szUserName));
    logf("XUserGetSigninInfo out xuid=%08lx%08lx infoFlags=%lu state=%lu name=%s\n",
         info->xuidH, info->xuidL, info->dwInfoFlags, info->UserSigninState, info->szUserName);
    return kOk;
}

extern "C" HANDLE __stdcall XNotifyCreateListener(ULONGLONG notificationArea) {
#ifdef GFWL_PROXY_EARLY
    using Fn = HANDLE(__stdcall *)(ULONGLONG);
    if (auto fn = realFn<Fn>(5270)) {
        HANDLE result = fn(notificationArea);
        logf("XNotifyCreateListener real %016llx -> %p\n", notificationArea, result);
        if (result) {
            return result;
        }
    }
#endif
    logf("XNotifyCreateListener %016llx\n", notificationArea);
    if (!g_notifyListener) {
        g_notifyListener = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    }
    if (g_notifyListener && g_signedIn && (notificationArea & (kXNotifySystem | kXNotifyAll))) {
        g_pendingSigninNotification = true;
        g_pendingUiCloseNotification = true;
        logf("XNotifyCreateListener queueing initial signed-in notifications\n");
        SetEvent(g_notifyListener);
    }
    if (g_notifyListener &&
        (g_pendingSigninNotification || g_pendingUiOpenNotification || g_pendingUiCloseNotification) &&
        (notificationArea & (kXNotifySystem | kXNotifyLive | kXNotifyAll))) {
        logf("XNotifyCreateListener signaling pending notifications uiOpen=%d uiClose=%d signin=%d\n",
             g_pendingUiOpenNotification ? 1 : 0,
             g_pendingUiCloseNotification ? 1 : 0,
             g_pendingSigninNotification ? 1 : 0);
        SetEvent(g_notifyListener);
    }
    return g_notifyListener;
}
extern "C" int __stdcall XShowPlayersUI(DWORD) { return kErrorNotLoggedOn; }
extern "C" int __stdcall XUserReadGamerPictureByKey(void *, BOOL, BYTE *, DWORD, DWORD, void *) { return kOk; }
extern "C" DWORD __stdcall XUserAwardGamerPicture(DWORD, DWORD, DWORD) { return kOk; }
extern "C" int __stdcall XShowFriendsUI(DWORD) { return kOk; }
extern "C" int __stdcall XUserReadGamerPicture(DWORD, BOOL, BYTE *, DWORD, DWORD, void *) { return kOk; }
extern "C" void __stdcall XUserSetProperty(DWORD userIndex, DWORD propertyId, DWORD valueSize, const void *value) {
    logf("XUserSetProperty user=%lu property=%lu size=%lu value=%p\n", userIndex, propertyId, valueSize, value);
}
extern "C" int __stdcall XUserSetContext(DWORD userIndex, DWORD contextId, DWORD contextValue) {
    logf("XUserSetContext user=%lu context=%lu value=%lu\n", userIndex, contextId, contextValue);
    return kOk;
}
extern "C" DWORD __stdcall XUserWriteAchievements(DWORD userIndex, DWORD count, DWORD achievements) {
    logf("XUserWriteAchievements user=%lu count=%lu achievements=%08lx\n", userIndex, count, achievements);
    return kOk;
}
extern "C" int __stdcall XUserReadAchievementPicture(DWORD, DWORD, DWORD, DWORD, DWORD) { return 1; }
extern "C" DWORD __stdcall XUserCreateAchievementEnumerator(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD *bytes, HANDLE *handle) {
    if (bytes) *bytes = 0;
    if (handle) *handle = INVALID_HANDLE_VALUE;
    return 1;
}
extern "C" DWORD __stdcall XUserReadStats(DWORD userIndex, DWORD xuidCount, DWORD xuids, DWORD specsCount, DWORD specs,
                                          DWORD *bytes, DWORD *results, void *overlapped) {
    logf("XUserReadStats user=%lu xuidCount=%lu xuids=%08lx specsCount=%lu specs=%08lx overlapped=%p\n",
         userIndex, xuidCount, xuids, specsCount, specs, overlapped);
    if (bytes) *bytes = 4;
    if (results) *results = 0;
    return kOk;
}
extern "C" DWORD __stdcall XUserCreateStatsEnumeratorByRank(DWORD, DWORD, DWORD, DWORD, void *, DWORD *bytes, HANDLE *handle) { if (bytes) *bytes = 0; if (handle) *handle = INVALID_HANDLE_VALUE; return 1; }
extern "C" DWORD __stdcall XUserCreateStatsEnumeratorByRating(DWORD, DWORD, DWORD, DWORD, void *, DWORD *bytes, HANDLE *handle) { if (bytes) *bytes = 0; if (handle) *handle = INVALID_HANDLE_VALUE; return 1; }
extern "C" DWORD __stdcall XUserCreateStatsEnumeratorByXuid(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD *bytes, HANDLE *handle) { if (bytes) *bytes = 0; if (handle) *handle = INVALID_HANDLE_VALUE; return 1; }
extern "C" int __stdcall XUserResetStatsView(DWORD, DWORD, void *) { return kOk; }
extern "C" int __stdcall XUserGetProperty(DWORD, DWORD *size, void *, void *) { if (size) *size = 0; return kOk; }
extern "C" int __stdcall XUserGetContext(DWORD, void *, void *) { return kOk; }
extern "C" float __stdcall XUserGetReputationStars(float rating) { return rating; }
extern "C" int __stdcall XUserResetStatsViewAllUsers(DWORD, void *) { return kOk; }
extern "C" int __stdcall XUserSetContextEx(DWORD userIndex, DWORD contextId, DWORD contextValue, void *overlapped) {
    logf("XUserSetContextEx user=%lu context=%lu value=%lu overlapped=%p\n",
         userIndex, contextId, contextValue, overlapped);
    return kOk;
}
extern "C" int __stdcall XUserSetPropertyEx(DWORD userIndex, DWORD propertyId, DWORD valueSize, void *value, void *overlapped) {
    logf("XUserSetPropertyEx user=%lu property=%lu size=%lu value=%p overlapped=%p\n",
         userIndex, propertyId, valueSize, value, overlapped);
    return kOk;
}
extern "C" HRESULT __stdcall XLiveGetLocalOnlinePort(WORD *port) {
    if (port) *port = XSocketNTOHS(14000);
    return S_OK;
}
extern "C" DWORD __stdcall XLiveGetGuideKey(void *inputKeystroke) {
    logf("XLiveGetGuideKey %p\n", inputKeystroke);
    if (inputKeystroke) {
        std::memset(inputKeystroke, 0, 16);
    }
    return kOk;
}
extern "C" DWORD __stdcall XShowGuideKeyRemapUI(DWORD userIndex) {
    logf("XShowGuideKeyRemapUI user=%lu\n", userIndex);
    return kOk;
}

extern "C" DWORD __stdcall XSessionCreate(DWORD flags, DWORD userIndex, DWORD publicSlots, DWORD privateSlots,
                                          DWORD sessionInfo, DWORD nonce, DWORD overlapped, DWORD handleOut) {
    logf("XSessionCreate flags=%lu user=%lu public=%lu private=%lu info=%08lx nonce=%08lx overlapped=%08lx handleOut=%08lx\n",
         flags, userIndex, publicSlots, privateSlots, sessionInfo, nonce, overlapped, handleOut);
    if (handleOut > 0x10000) {
        __try {
            *reinterpret_cast<HANDLE *>(handleOut) = reinterpret_cast<HANDLE>(1);
        } __except (handleAccessViolationOnly(GetExceptionCode())) {
            logf("XSessionCreate handleOut unreadable %08lx\n", handleOut);
        }
    }
    return kOk;
}
extern "C" DWORD __stdcall XStringVerify(DWORD userIndex, DWORD flags, DWORD strings, DWORD stringCount,
                                         DWORD results, WORD *result, DWORD overlapped) {
    logf("XStringVerify user=%lu flags=%lu strings=%08lx count=%lu results=%08lx overlapped=%08lx\n",
         userIndex, flags, strings, stringCount, results, overlapped);
    if (result) *result = 0;
    return kOk;
}
extern "C" DWORD __stdcall XStorageUploadFromMemory(DWORD userIndex, DWORD path, DWORD buffer, DWORD size, DWORD overlapped) {
    logf("XStorageUploadFromMemory user=%lu path=%08lx buffer=%08lx size=%lu overlapped=%08lx\n",
         userIndex, path, buffer, size, overlapped);
    return kOk;
}
extern "C" int __stdcall XStorageEnumerate(DWORD userIndex, DWORD path, DWORD start, DWORD count,
                                           DWORD bufferSize, DWORD buffer, DWORD overlapped) {
    logf("XStorageEnumerate user=%lu path=%08lx start=%lu count=%lu bufferSize=%lu buffer=%08lx overlapped=%08lx\n",
         userIndex, path, start, count, bufferSize, buffer, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XStorageUploadFromMemoryGetProgress(void *, DWORD *percent, DWORD *numLow, DWORD *denLow) {
    if (percent) *percent = 100;
    if (numLow) *numLow = 1;
    if (denLow) *denLow = 1;
    return kOk;
}
extern "C" DWORD __stdcall XStorageDownloadToMemoryGetProgress(void *, DWORD *percent, DWORD *numLow, DWORD *denLow) {
    return XStorageUploadFromMemoryGetProgress(nullptr, percent, numLow, denLow);
}
extern "C" DWORD __stdcall XStorageDelete(DWORD userIndex, LPCWSTR path, void *overlapped) {
    logf("XStorageDelete user=%lu path=%p overlapped=%p\n", userIndex, path, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XStorageBuildServerPathByXuid(DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR, LPWSTR out, DWORD *outSize) {
    if (outSize) *outSize = 0;
    if (out) *out = 0;
    return kOk;
}
extern "C" int __stdcall XOnlineStartup() {
#ifdef GFWL_PROXY_EARLY
    using Fn = int(__stdcall *)();
    if (auto fn = realFn<Fn>(5310)) {
        const int result = fn();
        logf("XOnlineStartup real -> %d\n", result);
        if (result == kOk) {
            return result;
        }
    }
#endif
    logf("XOnlineStartup\n");
    return kOk;
}
extern "C" int __stdcall XOnlineCleanup() { logf("XOnlineCleanup\n"); return kOk; }
extern "C" DWORD __stdcall XFriendsCreateEnumerator(DWORD userIndex, DWORD start, DWORD count, DWORD bufferSize, HANDLE *handle) {
    logf("XFriendsCreateEnumerator user=%lu start=%lu count=%lu bufferSize=%lu handle=%p\n",
         userIndex, start, count, bufferSize, handle);
    if (handle) *handle = INVALID_HANDLE_VALUE;
    return kOk;
}
extern "C" int __stdcall XPresenceInitialize(DWORD maxPeers) {
    logf("XPresenceInitialize maxPeers=%lu\n", maxPeers);
    return kOk;
}
extern "C" int __stdcall XUserMuteListQuery(DWORD userIndex, DWORD xuidLow, DWORD xuidHigh, DWORD result) {
    logf("XUserMuteListQuery user=%lu xuid=%08lx%08lx result=%08lx\n", userIndex, xuidHigh, xuidLow, result);
    return kOk;
}
extern "C" int __stdcall XInviteGetAcceptedInfo(DWORD userIndex, DWORD info) {
    logf("XInviteGetAcceptedInfo user=%lu info=%08lx\n", userIndex, info);
    return 1;
}
extern "C" int __stdcall XInviteSend(DWORD userIndex, DWORD xuids, DWORD xuidCount, DWORD text, DWORD overlapped) {
    logf("XInviteSend user=%lu xuids=%08lx count=%lu text=%08lx overlapped=%08lx\n",
         userIndex, xuids, xuidCount, text, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionWriteStats(DWORD handle, DWORD xuidLow, DWORD xuidHigh, DWORD count, DWORD views, DWORD overlapped) {
    logf("XSessionWriteStats handle=%08lx xuid=%08lx%08lx count=%lu views=%08lx overlapped=%08lx\n",
         handle, xuidHigh, xuidLow, count, views, overlapped);
    return kOk;
}
extern "C" int __stdcall XSessionStart(DWORD handle, DWORD flags, DWORD overlapped) {
    logf("XSessionStart handle=%08lx flags=%lu overlapped=%08lx\n", handle, flags, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionSearchEx(DWORD procedureIndex, DWORD userIndex, DWORD numResults,
                                            DWORD numUsers, DWORD contexts, DWORD properties, DWORD results,
                                            DWORD bufferSize, DWORD buffer, DWORD bytes, DWORD overlapped) {
    logf("XSessionSearchEx proc=%lu user=%lu numResults=%lu numUsers=%lu contexts=%08lx properties=%08lx results=%08lx bufferSize=%lu buffer=%08lx bytes=%08lx overlapped=%08lx\n",
         procedureIndex, userIndex, numResults, numUsers, contexts, properties, results, bufferSize, buffer, bytes, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionSearchByID(DWORD sessionId, DWORD userIndex, DWORD flags, DWORD *bytes, void *results, void *overlapped) {
    logf("XSessionSearchByID session=%08lx user=%lu flags=%lu bytes=%p results=%p overlapped=%p\n",
         sessionId, userIndex, flags, bytes, results, overlapped);
    if (bytes) *bytes = 0;
    return kOk;
}
extern "C" DWORD __stdcall XSessionModify(DWORD handle, DWORD flags, DWORD publicSlots, DWORD privateSlots, DWORD overlapped) {
    logf("XSessionModify handle=%08lx flags=%lu public=%lu private=%lu overlapped=%08lx\n",
         handle, flags, publicSlots, privateSlots, overlapped);
    return kOk;
}
extern "C" int __stdcall XOnlineGetNatType() { logf("XOnlineGetNatType\n"); return kOk; }
extern "C" DWORD __stdcall XSessionJoinRemote(DWORD handle, DWORD xuidCount, DWORD xuids, DWORD slots, DWORD overlapped) {
    logf("XSessionJoinRemote handle=%08lx xuidCount=%lu xuids=%08lx slots=%08lx overlapped=%08lx\n",
         handle, xuidCount, xuids, slots, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionJoinLocal(DWORD handle, DWORD userCount, DWORD users, DWORD slots, DWORD overlapped) {
    logf("XSessionJoinLocal handle=%08lx userCount=%lu users=%08lx slots=%08lx overlapped=%08lx\n",
         handle, userCount, users, slots, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionGetDetails(DWORD handle, DWORD flags, DWORD *bytes, DWORD results) {
    logf("XSessionGetDetails handle=%08lx flags=%lu bytes=%p results=%08lx\n", handle, flags, bytes, results);
    if (bytes) *bytes = 0;
    return kOk;
}
extern "C" int __stdcall XSessionFlushStats(DWORD handle, DWORD overlapped) {
    logf("XSessionFlushStats handle=%08lx overlapped=%08lx\n", handle, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionDelete(DWORD handle, DWORD overlapped) {
    logf("XSessionDelete handle=%08lx overlapped=%08lx\n", handle, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XUserReadProfileSettings(DWORD titleId, DWORD userIndex, DWORD settingCount,
                                                    DWORD *settingIds, DWORD *bufferSize, void *results,
                                                    void *overlapped) {
    logf("XUserReadProfileSettings title=%lu user=%lu count=%lu ids=%p bufferSize=%p results=%p overlapped=%p\n",
         titleId, userIndex, settingCount, settingIds, bufferSize, results, overlapped);
    if (results) {
        std::memset(results, 0, 4);
    }
    return kOk;
}
extern "C" DWORD __stdcall XUserReadProfileSettingsByXuid(DWORD titleId, DWORD userIndex, DWORD xuidCount, void *,
                                                          DWORD settingCount, DWORD *settingIds, DWORD *bufferSize,
                                                          void *results, void *overlapped) {
    logf("XUserReadProfileSettingsByXuid title=%lu user=%lu xuidCount=%lu count=%lu\n",
         titleId, userIndex, xuidCount, settingCount);
    return XUserReadProfileSettings(titleId, userIndex, settingCount, settingIds, bufferSize, results, overlapped);
}
extern "C" int __stdcall XSessionEnd(DWORD handle, DWORD overlapped) {
    logf("XSessionEnd handle=%08lx overlapped=%08lx\n", handle, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XSessionArbitrationRegister(DWORD handle, DWORD flags, DWORD count, DWORD results,
                                                       DWORD bufferSize, DWORD buffer, DWORD overlapped) {
    logf("XSessionArbitrationRegister handle=%08lx flags=%lu count=%lu results=%08lx bufferSize=%lu buffer=%08lx overlapped=%08lx\n",
         handle, flags, count, results, bufferSize, buffer, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XTitleServerCreateEnumerator(LPCSTR server, DWORD bufferSize, DWORD *bytes, HANDLE *handle) {
    logf("XTitleServerCreateEnumerator server=%p bufferSize=%lu bytes=%p handle=%p\n", server, bufferSize, bytes, handle);
    if (bytes) *bytes = 0;
    if (handle) *handle = INVALID_HANDLE_VALUE;
    return 1;
}
extern "C" DWORD __stdcall XSessionLeaveRemote(DWORD handle, DWORD xuidCount, DWORD xuids, DWORD overlapped) {
    logf("XSessionLeaveRemote handle=%08lx xuidCount=%lu xuids=%08lx overlapped=%08lx\n", handle, xuidCount, xuids, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XUserWriteProfileSettings(DWORD userIndex, DWORD count, DWORD settings, DWORD overlapped) {
    logf("XUserWriteProfileSettings user=%lu count=%lu settings=%08lx overlapped=%08lx\n", userIndex, count, settings, overlapped);
    return kOk;
}
extern "C" int __stdcall XPresenceSubscribe(DWORD userIndex, DWORD xuidCount, DWORD xuids) {
    logf("XPresenceSubscribe user=%lu count=%lu xuids=%08lx\n", userIndex, xuidCount, xuids);
    return kOk;
}
extern "C" DWORD __stdcall XPresenceCreateEnumerator(DWORD userIndex, DWORD peers, DWORD peerCount, HANDLE *handle) {
    logf("XPresenceCreateEnumerator user=%lu peers=%08lx count=%lu handle=%p\n", userIndex, peers, peerCount, handle);
    if (handle) *handle = INVALID_HANDLE_VALUE;
    return 1;
}
extern "C" DWORD __stdcall XSessionModifySkill(HANDLE handle, DWORD flags, void *skill, void *overlapped) {
    logf("XSessionModifySkill handle=%p flags=%lu skill=%p overlapped=%p\n", handle, flags, skill, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XLiveCalculateSkill(DWORD count, DWORD stats, DWORD results, DWORD size, DWORD buffer) {
    logf("XLiveCalculateSkill count=%lu stats=%08lx results=%08lx size=%lu buffer=%08lx\n", count, stats, results, size, buffer);
    return kOk;
}
extern "C" DWORD __stdcall XStorageBuildServerPath(DWORD userIndex, DWORD storageFacility, void *storageName,
                                                   DWORD contentType, void *fileName, void *out, DWORD *outSize) {
    logf("XStorageBuildServerPath user=%lu facility=%lu storageName=%p contentType=%lu fileName=%p out=%p outSize=%p\n",
         userIndex, storageFacility, storageName, contentType, fileName, out, outSize);
    if (outSize) *outSize = 0;
    return kOk;
}
extern "C" DWORD __stdcall XStorageDownloadToMemory(DWORD userIndex, DWORD path, DWORD buffer, DWORD size, DWORD bytes, DWORD flags, void *overlapped) {
    logf("XStorageDownloadToMemory user=%lu path=%08lx buffer=%08lx size=%lu bytes=%08lx flags=%lu overlapped=%p\n",
         userIndex, path, buffer, size, bytes, flags, overlapped);
    return kOk;
}
extern "C" DWORD __stdcall XShowMarketplaceUI(DWORD, DWORD, ULONGLONG, DWORD) { return kErrorNotLoggedOn; }
extern "C" HRESULT __stdcall XLiveProtectedLoadLibrary(HANDLE, void *, LPWSTR path, DWORD flags, HMODULE *module) {
    return XLiveLoadLibraryEx(path, module, flags);
}
extern "C" HRESULT __stdcall XLiveProtectedCreateFile(HANDLE, void *, LPWSTR path, DWORD access, DWORD share,
                                                      SECURITY_ATTRIBUTES *attrs, DWORD disposition, DWORD flags,
                                                      HANDLE *out) {
    if (!out) return kInvalidArg;
    *out = CreateFileW(path, access, share, attrs, disposition, flags, nullptr);
    return *out == INVALID_HANDLE_VALUE ? HRESULT_FROM_WIN32(GetLastError()) : S_OK;
}
extern "C" HRESULT __stdcall XLiveProtectedVerifyFile(HANDLE, void *, LPWSTR) { return S_OK; }
extern "C" HRESULT __stdcall XLiveContentCreateAccessHandle(DWORD, void *, DWORD, void *, DWORD, HANDLE *handle, void *) {
    if (handle) *handle = reinterpret_cast<HANDLE>(1);
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveContentInstallPackage(void *, LPCWSTR, void *) { return S_OK; }
extern "C" HRESULT __stdcall XLiveContentUninstall(void *, void *, void *) { return S_OK; }
extern "C" HRESULT __stdcall XLiveContentVerifyInstalledPackage(void *, void *) { return S_OK; }
extern "C" HRESULT __stdcall XLiveContentGetPath(DWORD, void *, LPWSTR out, DWORD *outSize) {
    if (outSize) *outSize = 0;
    if (out) *out = 0;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveContentGetDisplayName(DWORD, void *, LPWSTR out, DWORD *outSize) {
    return XLiveContentGetPath(0, nullptr, out, outSize);
}
extern "C" HRESULT __stdcall XLiveContentGetThumbnail(DWORD, void *, BYTE *, DWORD *outSize) {
    if (outSize) *outSize = 0;
    return S_OK;
}
extern "C" HRESULT __stdcall XLiveContentInstallLicense(void *, LPCWSTR, void *) { return S_OK; }
extern "C" HRESULT __stdcall XLiveGetUPnPState(DWORD *natType) { if (natType) *natType = 1; return S_OK; }
extern "C" DWORD __stdcall XLiveContentCreateEnumerator(DWORD, void *, DWORD *bytes, HANDLE *handle) {
    if (bytes) *bytes = 0;
    if (handle) *handle = INVALID_HANDLE_VALUE;
    return kNoMoreFiles;
}
extern "C" HRESULT __stdcall XLiveContentRetrieveOffersByDate(DWORD, DWORD, SYSTEMTIME *, void *, DWORD *count, void *) {
    if (count) *count = 0;
    return S_OK;
}
extern "C" BOOL __stdcall XLiveMarketplaceDoesContentIdMatch(const BYTE *, const void *) { return FALSE; }
extern "C" HRESULT __stdcall XLiveContentGetLicensePath(DWORD, void *, LPWSTR out, DWORD *outSize) {
    return XLiveContentGetPath(0, nullptr, out, outSize);
}
extern "C" DWORD __stdcall XShowMarketplaceDownloadItemsUI(DWORD, DWORD, const ULONGLONG *, DWORD, HRESULT *status, void *) {
    if (status) *status = S_OK;
    return kOk;
}
extern "C" DWORD __stdcall XContentGetMarketplaceCounts(DWORD, DWORD, DWORD, void *, void *) { return kOk; }

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        InitializeCriticalSection(&g_logLock);
        g_logLockReady = true;
        fopen_s(&g_log, "xlive-local-profile.log", "at");
        g_signedIn = true;
        g_consumedFirstTitleEnter = false;
        g_loggedLiveInput = false;
        g_pendingUiOpenNotification = false;
        g_pendingUiCloseNotification = false;
        g_pendingSigninNotification = false;
        g_deferredEnterHwnd = nullptr;
        g_deferredEnterLParam = 0;
        g_replayEnterAfterSignin = false;
        g_notifyListener = nullptr;
        g_vectoredFilter = AddVectoredExceptionHandler(1, dumpUnhandledException);
        logf("GFWL Fatality loaded\n");
    } else if (reason == DLL_PROCESS_DETACH) {
        logf("GFWL Fatality unloading\n");
        if (g_vectoredFilter) {
            RemoveVectoredExceptionHandler(g_vectoredFilter);
            g_vectoredFilter = nullptr;
        }
        if (g_log) {
            std::fclose(g_log);
            g_log = nullptr;
        }
        if (g_notifyListener) {
            CloseHandle(g_notifyListener);
            g_notifyListener = nullptr;
        }
        if (g_logLockReady) {
            DeleteCriticalSection(&g_logLock);
            g_logLockReady = false;
        }
    }
    return TRUE;
}
