#include "OpenSpyHandler.h"
#include <age/data/args.h>
#include <intrin.h>

namespace
{
    // Native Join Specific Game search takes a null-terminated 16-bit string.
    // Restrict startup input to a short SQL-LIKE-safe ASCII lobby name.
    bool ReadLobbyName(wchar_t (&name)[33])
    {
        const char* value = nullptr;
        if (!datArgParser::Get("spynodejoin", 0, &value) || !value)
            return false;
        size_t i = 0;
        for (; value[i] && i < 32; ++i)
        {
            const unsigned char ch = static_cast<unsigned char>(value[i]);
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-'))
                return false;
            name[i] = static_cast<wchar_t>(ch);
        }
        if (i == 0 || value[i] || name[0] == L' ' || name[i - 1] == L' ')
            return false;
        name[i] = L'\0';
        return true;
    }

    int __cdecl SearchSpecificLobby(const wchar_t* originalName)
    {
        wchar_t name[33]{};
        if (ReadLobbyName(name))
        {
            hook_output("[SpyNode] Using startup lobby name for native Internet search.");
            return hook::StaticThunk<0x418470>::Call<int>(static_cast<const wchar_t*>(name));
        }
        if (datArgParser::Get("spynodejoin"))
            hook_output("[SpyNode] Invalid or unsupported lobby name; using normal search.");
        return hook::StaticThunk<0x418470>::Call<int>(originalName);
    }

    // Trace the native frontend queue, without changing its state or invoking
    // a menu action. The original function is __thiscall with one int argument.
    void __fastcall TraceFrontendTransition(void* self, void*, int screen)
    {
        if (datArgParser::Get("spynodejoin"))
        {
            const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - 5;
            hook_output("[SpyNode] Frontend transition: screen=%d (0x%X), call=%08X",
                screen, static_cast<unsigned int>(screen), static_cast<unsigned int>(caller));
        }
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x41D6B0)(self, screen);
    }

    void InstallFrontendTrace()
    {
        // All entries are direct CALLs to 0x41D6B0 in the inspected executable.
        const unsigned int sites[] = {
            0x40737C, 0x41D732, 0x4205F9, 0x42068E, 0x420776,
            0x42AB36, 0x42ADBA, 0x42B0F8, 0x42B15A, 0x42B169,
            0x42B190, 0x42B293, 0x42B446, 0x42B56E, 0x431BD4,
            0x431BE0, 0x434B2B, 0x434D08, 0x43632B, 0x4378FD,
            0x437A04, 0x43A4CE, 0x43D0C0, 0x43D1B3, 0x43F5C5,
            0x440BB9, 0x444CF3
        };
        for (const auto site : sites)
        {
            unsigned char expected[5] = { 0xE8 };
            const int displacement = 0x41D6B0 - static_cast<int>(site + 5);
            memcpy(expected + 1, &displacement, sizeof(displacement));
            unsigned char actual[5]{};
            SIZE_T read = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(site),
                actual, sizeof(actual), &read) || read != sizeof(actual) ||
                memcmp(actual, expected, sizeof(expected)) != 0)
            {
                hook_output("[SpyNode] Frontend trace skipped: incompatible call %08X", site);
                return;
            }
        }
        for (const auto site : sites)
            InstallCallback("SpyNodeFrontendTrace", &TraceFrontendTransition, { cb::call(site) });
        hook_output("[SpyNode] Frontend trace installed.");
    }

    bool HasExpectedSearchCall()
    {
        // Exact call instruction from the inspected retail executable.
        const unsigned char expected[] = { 0xE8, 0x73, 0x11, 0xFE, 0xFF };
        unsigned char actual[sizeof(expected)]{};
        SIZE_T read = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x4372F8),
            actual, sizeof(actual), &read) && read == sizeof(actual) &&
            memcmp(actual, expected, sizeof(expected)) == 0;
    }
}

void OpenSpyHandler::Install()
{
    // Preserve upstream defaults unless the player opts into SpyNode.
    const bool useSpyNode = HookConfig::GetBool("SpyNode", "Enabled", false);
    const char* domain = useSpyNode ? "spynode.net" : "openspy.net";
    mem::write_string(0x64F3D4, domain); // %s.ms%d.gamespy.com
    mem::write_string(0x64F45C, domain); // natneg2.gamespy.com
    mem::write_string(0x64F470, domain); // natneg1.gamespy.com
    mem::write_string(0x64F4AA, domain); // %s.master.gamespy.com

    if (useSpyNode && HookConfig::GetBool("SpyNode", "TraceFrontend", false))
        InstallFrontendTrace();

    if (useSpyNode && HookConfig::GetBool("SpyNode", "ExperimentalLobbySearch", false))
    {
        if (HasExpectedSearchCall())
            InstallCallback("SpyNodeLobbySearch", &SearchSpecificLobby, { cb::call(0x4372F8) });
        else
            hook_output("[SpyNode] Lobby search hook skipped: unsupported executable call site.");
    }
}
