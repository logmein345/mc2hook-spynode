#pragma once
// Include before any windows.h include in this translation unit.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdint>
#include <cstring>
#include <framework/hook_output.h>
#pragma comment(lib, "Ws2_32.lib")

namespace NetworkTrace
{
    // Diagnostic only. Never log network payloads, credentials or user messages.
    inline void Fields(const char* phase)
    {
        const DWORD addresses[] = {0x64F3D4, 0x64F45C, 0x64F470, 0x64F4AA};
        for (DWORD address : addresses)
        {
            char field[12]{};
            SIZE_T got = 0;
            if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                field, sizeof(field), &got) && got == sizeof(field))
            {
                hook_output("[NetTrace] %s %08lX: %.12s (terminated=%d)", phase,
                    address, field, std::memchr(field, 0, sizeof(field)) != nullptr);
            }
            else
                hook_output("[NetTrace] %s %08lX: unreadable", phase, address);
        }
    }

    inline void FormatEndpoint(const sockaddr* address, int length, char (&out)[80])
    {
        sockaddr_in v4{};
        SIZE_T got = 0;
        if (address && length >= static_cast<int>(sizeof(v4)) &&
            ReadProcessMemory(GetCurrentProcess(), address, &v4, sizeof(v4), &got) &&
            got == sizeof(v4) && v4.sin_family == AF_INET)
        {
            const auto* ip = reinterpret_cast<const unsigned char*>(&v4.sin_addr);
            const auto* port = reinterpret_cast<const unsigned char*>(&v4.sin_port);
            sprintf_s(out, "%u.%u.%u.%u:%u", unsigned(ip[0]), unsigned(ip[1]),
                unsigned(ip[2]), unsigned(ip[3]), unsigned(port[0]) * 256 + port[1]);
        }
        else
            strcpy_s(out, "(non-IPv4 or unavailable)");
    }

    inline void FormatName(const char* name, char (&out)[129])
    {
        if (!name)
        {
            strcpy_s(out, "(null)");
            return;
        }
        for (std::size_t i = 0; i < sizeof(out) - 1; ++i)
        {
            SIZE_T got = 0;
            char ch = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), name + i, &ch, 1, &got) || got != 1)
                break;
            if (!ch)
                break;
            out[i] = (ch >= 32 && ch <= 126) ? ch : '?';
        }
    }

    // Hook only the game's executable IAT, not global library exports.
    static decltype(&::WSAStartup) originalStartup = nullptr;
    static decltype(&::socket) originalSocket = nullptr;
    static decltype(&::gethostbyname) originalHost = nullptr;
    static decltype(&::getaddrinfo) originalAddrInfo = nullptr;
    static decltype(&::connect) originalConnect = nullptr;
    static decltype(&::sendto) originalSendTo = nullptr;
    static volatile LONG udpCount = 0;

    inline int WSAAPI Startup(WORD version, LPWSADATA data)
    {
        int result = originalStartup(version, data);
        int error = WSAGetLastError();
        hook_output("[NetTrace] WSAStartup version=%04X result=%d", unsigned(version), result);
        WSASetLastError(error);
        return result;
    }

    inline SOCKET WSAAPI Socket(int family, int type, int protocol)
    {
        SOCKET result = originalSocket(family, type, protocol);
        int error = WSAGetLastError();
        hook_output("[NetTrace] socket family=%d type=%d protocol=%d result=%llu error=%d",
            family, type, protocol, static_cast<unsigned long long>(result),
            result == INVALID_SOCKET ? error : 0);
        WSASetLastError(error);
        return result;
    }

    inline hostent* WSAAPI Host(const char* name)
    {
        hostent* result = originalHost(name);
        int error = WSAGetLastError();
        char label[129]{};
        FormatName(name, label);
        if (result && result->h_addrtype == AF_INET && result->h_length == 4 &&
            result->h_addr_list && result->h_addr_list[0])
        {
            const auto* ip = reinterpret_cast<const unsigned char*>(result->h_addr_list[0]);
            hook_output("[NetTrace] gethostbyname %s -> %u.%u.%u.%u", label,
                unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
        }
        else
            hook_output("[NetTrace] gethostbyname %s result=%s error=%d",
                label, result ? "non-IPv4" : "failed", result ? 0 : error);
        WSASetLastError(error);
        return result;
    }

    inline int WSAAPI AddrInfo(PCSTR node, PCSTR service, const ADDRINFOA* hints, PADDRINFOA* result)
    {
        int status = originalAddrInfo(node, service, hints, result);
        int error = WSAGetLastError();
        char label[129]{};
        FormatName(node, label);
        char endpoint[80]{};
        if (!status && result && *result)
            FormatEndpoint((*result)->ai_addr, static_cast<int>((*result)->ai_addrlen), endpoint);
        hook_output("[NetTrace] getaddrinfo %s result=%d endpoint=%s", label, status, endpoint);
        WSASetLastError(error);
        return status;
    }

    inline int WSAAPI Connect(SOCKET s, const sockaddr* address, int length)
    {
        int result = originalConnect(s, address, length);
        int error = WSAGetLastError();
        char endpoint[80]{};
        FormatEndpoint(address, length, endpoint);
        hook_output("[NetTrace] connect %s result=%d error=%d", endpoint,
            result, result == SOCKET_ERROR ? error : 0);
        WSASetLastError(error);
        return result;
    }

    inline int WSAAPI SendTo(SOCKET s, const char* data, int size, int flags,
        const sockaddr* address, int length)
    {
        int result = originalSendTo(s, data, size, flags, address, length);
        int error = WSAGetLastError();
        // Bound log volume during gameplay. No packet contents are inspected.
        if (InterlockedIncrement(&udpCount) <= 100)
        {
            char endpoint[80]{};
            FormatEndpoint(address, length, endpoint);
            hook_output("[NetTrace] sendto %s bytes=%d result=%d error=%d", endpoint,
                size, result, result == SOCKET_ERROR ? error : 0);
        }
        WSASetLastError(error);
        return result;
    }

    template<typename Fn>
    unsigned PatchImport(const char* name, Fn replacement, Fn& original)
    {
        auto* image = reinterpret_cast<unsigned char*>(GetModuleHandleA(nullptr));
        if (!image)
            return 0;
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x100000)
            return 0;
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
            return 0;
        const DWORD imageSize = nt->OptionalHeader.SizeOfImage;
        const auto directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!directory.VirtualAddress || directory.VirtualAddress >= imageSize ||
            directory.Size > imageSize - directory.VirtualAddress)
            return 0;
        auto* imports = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(image + directory.VirtualAddress);
        unsigned count = 0;
        for (DWORD i = 0; i < directory.Size / sizeof(*imports) && imports[i].Name; ++i)
        {
            const auto& descriptor = imports[i];
            if (descriptor.Name >= imageSize || descriptor.FirstThunk >= imageSize || !descriptor.FirstThunk)
                continue;
            const auto* dll = reinterpret_cast<const char*>(image + descriptor.Name);
            if (!std::memchr(dll, 0, imageSize - descriptor.Name) ||
                (_stricmp(dll, "wsock32.dll") && _stricmp(dll, "ws2_32.dll")))
                continue;
            HMODULE module = GetModuleHandleA(dll);
            if (!module)
                continue;
            auto target = reinterpret_cast<Fn>(GetProcAddress(module, name));
            if (!target || (original && original != target))
                continue;
            auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(image + descriptor.FirstThunk);
            const DWORD maxSlots = (imageSize - descriptor.FirstThunk) / sizeof(*thunk);
            for (DWORD j = 0; j < maxSlots && thunk[j].u1.Function; ++j)
            {
                auto* slot = &thunk[j].u1.Function;
                if (*slot != static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(target)))
                    continue;
                DWORD protection = 0;
                if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection))
                    continue;
                original = target;
                *slot = static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(replacement));
                DWORD ignored = 0;
                VirtualProtect(slot, sizeof(*slot), protection, &ignored);
                ++count;
            }
        }
        return count;
    }

    inline void Install()
    {
        hook_output("[NetTrace] IAT WSAStartup slots=%u", PatchImport("WSAStartup", &Startup, originalStartup));
        hook_output("[NetTrace] IAT socket slots=%u", PatchImport("socket", &Socket, originalSocket));
        hook_output("[NetTrace] IAT gethostbyname slots=%u", PatchImport("gethostbyname", &Host, originalHost));
        hook_output("[NetTrace] IAT getaddrinfo slots=%u", PatchImport("getaddrinfo", &AddrInfo, originalAddrInfo));
        hook_output("[NetTrace] IAT connect slots=%u", PatchImport("connect", &Connect, originalConnect));
        hook_output("[NetTrace] IAT sendto slots=%u", PatchImport("sendto", &SendTo, originalSendTo));
    }
}
