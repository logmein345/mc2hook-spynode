#include "OpenSpyHandler.h"
#include <age/data/args.h>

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

    if (useSpyNode && HookConfig::GetBool("SpyNode", "ExperimentalLobbySearch", false))
    {
        if (HasExpectedSearchCall())
            InstallCallback("SpyNodeLobbySearch", &SearchSpecificLobby, { cb::call(0x4372F8) });
        else
            hook_output("[SpyNode] Lobby search hook skipped: unsupported executable call site.");
    }
}
