#include "OpenSpyHandler.h"
#include <age/data/args.h>
#include <intrin.h>
#include <wchar.h>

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

    // Monotonic elapsed time since hook installation, not process creation.
    ULONGLONG joinStart = 0;
    void JoinTiming(const char* stage)
    {
        if (joinStart && datArgParser::Get("spynodejoin"))
            hook_output("[SpyNode] Join timing: %s +%llu ms", stage,
                static_cast<unsigned long long>(GetTickCount64() - joinStart));
    }

    bool autoSelectEnabled = false;
    bool searchPending = false;
    bool autoSelectConsumed = false;
    wchar_t requestedLobby[33]{};

    int __cdecl SearchSpecificLobby(const wchar_t* originalName)
    {
        wchar_t name[33]{};
        if (ReadLobbyName(name))
        {
            if (autoSelectEnabled && !autoSelectConsumed)
            {
                wcscpy_s(requestedLobby, name);
                searchPending = true;
            }
            hook_output("[SpyNode] Using startup lobby name for native Internet search.");
            if (!autoSelectConsumed) JoinTiming("search requested");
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
            if (screen == 0x14) JoinTiming("profile screen queued");
            if (screen == 0x1E) JoinTiming("main menu queued");
            if (screen == 0x64) JoinTiming("login queued");
            if (screen == 0x32 && autoSelectConsumed) JoinTiming("lobby screen queued");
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

    // Called at the end of the native Internet list update, on the game thread.
    void __fastcall UpdateLobbySelection(void* self, void*)
    {
        reinterpret_cast<void(__thiscall*)(void*)>(0x436DE0)(self);
        if (!searchPending || autoSelectConsumed)
            return;

        // Screen 0x3C, normal list state, list populated and query complete.
        auto* bytes = static_cast<unsigned char*>(self);
        void* frontend = *reinterpret_cast<void**>(0x6957A8);
        if (!frontend || reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(frontend) != 0x3C ||
            *reinterpret_cast<int*>(bytes + 0x68) != 0 ||
            *reinterpret_cast<int*>(bytes + 0xE8) != 0 ||
            *reinterpret_cast<int*>(0x6956FC) != -142 ||
            !*reinterpret_cast<void**>(0x695710))
            return;

        searchPending = false;
        autoSelectConsumed = true;
        const int count = hook::StaticThunk<0x418F80>::Call<int>();
        if (count < 1 || count > 10000)
        {
            hook_output("[SpyNode] No usable lobby results; leaving manual selection.");
            return;
        }
        int match = -1;
        int matches = 0;
        for (int i = 0; i < count; ++i)
        {
            if (!hook::StaticThunk<0x419410>::Call<int>(i) ||
                !hook::StaticThunk<0x419440>::Call<bool>(i))
                continue;
            const wchar_t* name = hook::StaticThunk<0x419010>::Call<const wchar_t*>(i);
            if (name && wcscmp(name, requestedLobby) == 0)
            {
                ++matches;
                match = i;
            }
        }
        if (matches != 1)
        {
            hook_output("[SpyNode] Exact lobby matches: %d; leaving manual selection.", matches);
            return;
        }
        if (hook::StaticThunk<0x419240>::Call<bool>(match))
        {
            hook_output("[SpyNode] Lobby requires a password; leaving manual selection.");
            return;
        }
        hook_output("[SpyNode] Selecting unique exact lobby match, index=%d.", match);
        JoinTiming("unique match selected");
        // Same native selection handler used for manual selection, including its
        // connection checks and asynchronous session setup.
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x4365B0)(self, match);
    }

    // The original frontend update and confirmation event are reused; only the
    // current, recognized screen is eligible for an automated action.
    bool fastJoin = false;
    bool fastEarlyLogin = false;
    bool earlyLoginAttempted = false;
    bool autoProfile = false;
    bool profileAttempted = false;
    bool connectAttempted = false;
    bool nicknameAttempted = false;
    bool searchMenuAttempted = false;
    bool submitAttempted = false;
    bool navigationBusy = false;

    template<typename T>
    T& Field(void* object, unsigned int offset)
    {
        return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
    }

    bool IsCurrentScreen(void* self, int screen, unsigned int table, unsigned int offset)
    {
        if (!self || Field<unsigned int>(self, 0) != table ||
            !(Field<unsigned char>(self, 0x44) & 1))
            return false;
        void* frontend = *reinterpret_cast<void**>(0x6957A8);
        if (!frontend || Field<int>(frontend, 0x4C) != 0 ||
            reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(frontend) != screen)
            return false;
        void* groups = Field<void*>(frontend, 4);
        return groups && Field<void*>(groups, offset) == self;
    }

    bool NativeReady(void* self)
    {
        auto table = Field<unsigned int*>(self, 0);
        void* button = Field<void*>(self, 0x50);
        return button && (Field<unsigned char>(button, 0x44) & 1) &&
            reinterpret_cast<bool(__thiscall*)(void*)>(table[0xAC / 4])(self);
    }

    void Confirm(void* self)
    {
        auto table = Field<unsigned int*>(self, 0);
        void* result = nullptr;
        // Same event and argument layout as native -autoprogressfe.
        reinterpret_cast<void(__thiscall*)(void*, void**, unsigned int, void**)>(
            table[0x14 / 4])(self, &Field<void*>(self, 0x50), 0xC0000BB8, &result);
        if (result)
            reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(result, 0)[2])(result);
    }

    bool SetMenuChoice(void* self, unsigned int nameAddress, int value)
    {
        void* variable = nullptr;
        const char* name = *reinterpret_cast<const char**>(nameAddress);
        reinterpret_cast<void**(__thiscall*)(void*, void**, const char*)>(
            0x4633C0)(self, &variable, name);
        if (!variable)
            return false;
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x55EE70)(variable, value);
        const bool ok = reinterpret_cast<int(__thiscall*)(void*)>(0x55E930)(variable) == value;
        reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(variable, 0)[3])(variable);
        return ok;
    }

    bool NavigationRequested()
    {
        wchar_t name[33]{};
        return autoSelectEnabled && !autoSelectConsumed && !navigationBusy && ReadLobbyName(name);
    }

    void __fastcall UpdateProfile(void* self, void*)
    {
        reinterpret_cast<void(__thiscall*)(void*)>(0x440A50)(self);
        if (!autoProfile || profileAttempted || !NavigationRequested() ||
            !IsCurrentScreen(self, 0x14, 0x637928, 0x3C) ||
            (Field<int>(self, 0x64) != 0 && Field<int>(self, 0x64) != 1) ||
            !NativeReady(self))
            return;
        void* data = Field<void*>(self, 0x60);
        void* list = data ? Field<void*>(data, 8) : nullptr;
        if (!list)
            return;
        const int index = Field<int>(list, 0x9C);
        // The game's confirm handler checks the entry flag and nonnegative
        // profile ID; never select create/delete/special entries.
        if (index < 0 || index >= 12 ||
            Field<unsigned char>(list, 0xA8 + 24 * index) != 1 ||
            !Field<void*>(list, 0x6C + 4 * index) ||
            Field<int>(list, 0xB0 + 24 * index) < 0)
            return;
        profileAttempted = true;
        navigationBusy = true;
        hook_output("[SpyNode] Confirming highlighted existing profile.");
        Confirm(self);
        navigationBusy = false;
    }

    // The native hostname submit handler (42AD0C..42ADBA) sets the
    // frontend hostname variable, sets specific-search mode at +EC and
    // queues screen 3C. Skip opening the dialog, including its balanced
    // 4355F0 modal activation/deactivation calls. Keep native login and
    // the list's own asynchronous search and connection routines.
    bool TryFastSearch(void* self, bool queueScreen = true)
    {
        void* frontend = *reinterpret_cast<void**>(0x6957A8);
        void* groups = frontend ? Field<void*>(frontend, 4) : nullptr;
        if (!groups || !Field<void*>(groups, 0x58) ||
            !*reinterpret_cast<void**>(0x695710))
            return false;
        wchar_t name[33]{};
        if (!ReadLobbyName(name))
            return false;
        char narrow[33]{};
        for (size_t i = 0; name[i]; ++i)
            narrow[i] = static_cast<char>(name[i]);

        void* list = nullptr;
        reinterpret_cast<void**(__thiscall*)(void*, void**)>(0x4255A0)(frontend, &list);
        if (!list)
            return false;
        void* variable = nullptr;
        reinterpret_cast<void**(__thiscall*)(void*, void**, const char*)>(
            0x4633C0)(self, &variable, *reinterpret_cast<const char**>(0x662490));
        if (!variable)
        {
            reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(list, 0)[3])(list);
            return false;
        }
        reinterpret_cast<void(__thiscall*)(void*, const char*)>(0x55EEE0)(variable, narrow);
        const char* stored = reinterpret_cast<const char*(__thiscall*)(void*)>(0x55E940)(variable);
        const bool ok = stored && strcmp(stored, narrow) == 0;
        reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(variable, 0)[3])(variable);
        if (ok)
            Field<unsigned char>(list, 0xEC) = 1;
        reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(list, 0)[3])(list);
        if (!ok)
            return false;
        if (queueScreen)
        {
            hook_output("[SpyNode] FastJoin: skipping host name dialog; entering native specific search.");
            JoinTiming("connected; specific search queued");
            reinterpret_cast<void(__thiscall*)(void*, int)>(0x41D6B0)(frontend, 0x3C);
        }
        return true;
    }

    // InternetRoleVar=1 is the game's own direct login route (42B375).
    // The ordinary nickname confirmation stores the wide name via 53E040
    // before queueing the same screen 64. Leave special online-service
    // initialization to the original nickname screen.
    bool PrepareFastLogin(void* self)
    {
        void* network = *reinterpret_cast<void**>(0x692EB4);
        if (!network || (Field<unsigned char>(network, 0x1CF8) &&
            (!*reinterpret_cast<void**>(0x6C3898) ||
             hook::StaticThunk<0x405C00>::Call<int>())))
            return false;
        wchar_t name[17]{};
        // Saved multiplayer nickname, as read by native 4180A0.
        const wchar_t* saved = reinterpret_cast<const wchar_t*>(0x6C2E4A);
        const char* configured = HookConfig::GetString("SpyNode", "Nickname", "");
        size_t n = 0;
        if (configured && *configured)
        {
            for (; n < 16 && configured[n]; ++n)
                name[n] = static_cast<unsigned char>(configured[n]);
            if (configured[n])
                return false;
        }
        else
        {
            for (; n < 16 && saved[n]; ++n)
                name[n] = saved[n];
            if (saved[n])
                return false;
        }
        if (!n)
            return false;
        for (size_t i = 0; i < n; ++i)
        {
            const wchar_t ch = name[i];
            if (!((ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z') ||
                  (ch >= L'0' && ch <= L'9') || ch == L'-' || ch == L'_'))
                return false;
        }
        if (!SetMenuChoice(self, 0x662458, 1))
            return false;
        reinterpret_cast<void(__thiscall*)(void*, const wchar_t*)>(0x53E040)(
            reinterpret_cast<void*>(0x6C2C70), name);
        nicknameAttempted = true;
        return true;
    }

    bool TryFastLogin(void* self)
    {
        if (!PrepareFastLogin(self))
            return false;
        hook_output("[SpyNode] FastJoin v2: bypassing nickname screen via native Internet login.");
        JoinTiming("native login submitted");
        Confirm(self);
        return true;
    }

    // The native role-1 branch at 42B375 only queues screen 64.
    // Keep the main menu beneath login on the native screen stack: login
    // completes with a pop (41D730), and the existing search hook needs it.
    // Do this only after the real main-menu update has run, not while the
    // profile screen is still active or its save operation is outstanding.
    bool TryEarlyLogin(void* self)
    {
        if (!Field<void*>(self, 0x60) || !Field<void*>(self, 0x50))
            return false;
        void* frontend = *reinterpret_cast<void**>(0x6957A8);
        void* groups = frontend ? Field<void*>(frontend, 4) : nullptr;
        if (!groups || !*reinterpret_cast<void**>(0x692EB4))
            return false;
        if (!SetMenuChoice(self, 0x662410, 2) ||
            !SetMenuChoice(self, 0x662450, 1) ||
            !PrepareFastLogin(self))
            return false;
        connectAttempted = true;
        hook_output("[SpyNode] FastJoin v3: queuing Internet login directly from main menu.");
        JoinTiming("early login queued");
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x41D6B0)(frontend, 0x64);
        return true;
    }

    void __fastcall UpdateMainMenu(void* self, void*)
    {
        reinterpret_cast<void(__thiscall*)(void*)>(0x42AA00)(self);
        if (!NavigationRequested() || !IsCurrentScreen(self, 0x1E, 0x633098, 0x40))
            return;

        const int state = Field<int>(self, 0x80);
        const bool connected = *reinterpret_cast<unsigned char*>(0x6956F8) != 0;
        if (state == 0)
        {
            if (!connected && fastJoin && fastEarlyLogin &&
                !connectAttempted && !earlyLoginAttempted)
            {
                earlyLoginAttempted = true;
                navigationBusy = true;
                const bool started = TryEarlyLogin(self);
                navigationBusy = false;
                if (started)
                    return;
                hook_output("[SpyNode] FastJoin v3: early prerequisites unavailable; using v2.");
            }
            // The ordinary menu button is deliberately disabled by the game
            // while the host-name dialog is open. Only require it here.
            if (!NativeReady(self))
                return;
            bool& attempted = connected ? searchMenuAttempted : connectAttempted;
            if (attempted)
                return;
            attempted = true;
            navigationBusy = true;
            // MainSelectionVar=2 (multiplayer), NetworkTypeVar=1 (Internet),
            // InternetRoleVar=0 (connect/name screen) or 5 (specific game).
            if (SetMenuChoice(self, 0x662410, 2) &&
                SetMenuChoice(self, 0x662450, 1) &&
                SetMenuChoice(self, 0x662458, connected ? 5 : 0))
            {
                if (!connected && fastJoin && TryFastLogin(self))
                {
                    // The native login screen owns asynchronous initialization.
                }
                else if (connected && fastJoin && TryFastSearch(self))
                    submitAttempted = true;
                else
                {
                    if (connected && fastJoin)
                        hook_output("[SpyNode] FastJoin prerequisites unavailable; using normal dialog.");
                    hook_output("[SpyNode] Auto navigation: %s.", connected ? "specific game" : "Internet connection");
                    Confirm(self);
                }
            }
            else
                hook_output("[SpyNode] Menu variable unavailable; use manual navigation.");
            navigationBusy = false;
        }
        else if (state == 1 && connected && searchMenuAttempted && !submitAttempted)
        {
            void* data = Field<void*>(self, 0x60);
            void* textbox = data ? Field<void*>(data, 0x28) : nullptr;
            // Native dialog activation (0x44E050) sets byte 0x4F.
            // Do not use NativeReady here: it tests the disabled main button.
            if (!textbox || !Field<unsigned char>(textbox, 0x4F) ||
                !Field<const char*>(textbox, 0x22C) || Field<int>(textbox, 0x68) < 1)
                return;
            submitAttempted = true;
            navigationBusy = true;
            // The validated full name is substituted by the existing search
            // hook; a single character satisfies the native dialog's input limit.
            reinterpret_cast<void(__thiscall*)(void*, const char*)>(0x44D8B0)(textbox, "A");
            if (!*Field<const char*>(textbox, 0x22C))
            {
                hook_output("[SpyNode] Host name field remained empty; use manual input.");
                navigationBusy = false;
                return;
            }
            hook_output("[SpyNode] Auto navigation: submitting specific game search.");
            // Use the same textbox sender/event as the native dialog handler.
            void* result = nullptr;
            reinterpret_cast<void(__thiscall*)(void*, void**, unsigned int, void**)>(
                0x42AC20)(self, &Field<void*>(data, 0x28), 0x40022790, &result);
            if (result)
                reinterpret_cast<void(__thiscall*)(void*)>(Field<unsigned int*>(result, 0)[2])(result);
            navigationBusy = false;
        }
    }

    void __fastcall UpdateNetworkName(void* self, void*)
    {
        reinterpret_cast<void(__thiscall*)(void*)>(0x43D130)(self);
        if (nicknameAttempted || !NavigationRequested() || !connectAttempted ||
            !IsCurrentScreen(self, 0x82, 0x636EB8, 0x6C) ||
            Field<int>(self, 0x6C) != 0 || !NativeReady(self))
            return;
        void* data = Field<void*>(self, 0x60);
        void* textbox = data ? Field<void*>(data, 0x10) : nullptr;
        if (!textbox)
            return;
        const char* name = Field<const char*>(textbox, 0x22C);
        if (!name || !*name)
        {
            const char* configured = HookConfig::GetString("SpyNode", "Nickname", "");
            if (!configured || !*configured || strlen(configured) > 16)
                return; // allow manual nickname entry
            for (const char* p = configured; *p; ++p)
                if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                    (*p >= '0' && *p <= '9') || *p == '-' || *p == '_'))
                    return;
            reinterpret_cast<void(__thiscall*)(void*, const char*)>(0x44D8B0)(textbox, configured);
        }
        nicknameAttempted = true;
        navigationBusy = true;
        hook_output("[SpyNode] Auto navigation: submitting multiplayer nickname.");
        Confirm(self);
        navigationBusy = false;
    }

    bool CheckPointer(unsigned int address, unsigned int expected)
    {
        unsigned int actual = 0;
        SIZE_T read = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
            &actual, sizeof(actual), &read) && read == sizeof(actual) && actual == expected;
    }

    // Diagnostic only: retain all original return values and state changes.
    // 446260 tests animation state (1/2), not a network timeout.
    bool preWaitSeen = false, preWaitDone = false;
    bool postWaitSeen = false, postWaitDone = false;
    void* successfulExitAnimation = nullptr;
    void* successfulLoginObject = nullptr;
    bool successfulExitPoll = false;
    bool LoginTimingActive()
    {
        return fastJoin && !autoSelectConsumed && datArgParser::Get("spynodejoin");
    }

    bool fastLoginAnimations = false;
    // Native animation update 446390 computes progress from the frontend
    // clock (8602E0), start (+4), duration (+8), and state (+C).
    // Advance only this animation's start time, then let the original
    // update clamp progress and clear the active state itself.
    bool FinishLoginAnimation(void* animation, int expectedState)
    {
        if (!fastLoginAnimations || !LoginTimingActive() || !animation ||
            !connectAttempted || Field<int>(animation, 0xC) != expectedState)
            return false;
        const float now = *reinterpret_cast<float*>(0x8602E0);
        const float duration = Field<float>(animation, 8);
        if (!(now >= 0.0f && now < 10000000.0f &&
            duration > 0.0f && duration < 30.0f))
            return false;
        Field<float>(animation, 4) = now - duration - 0.05f;
        reinterpret_cast<void(__thiscall*)(void*)>(0x446390)(animation);
        return Field<int>(animation, 0xC) == 0;
    }

    int __fastcall TraceLoginPreWait(void* self, void*)
    {
        // This call is exclusive to login state 2 (43DF73).
        if (FinishLoginAnimation(self, 1))
            JoinTiming("pre-login animation accelerated");
        const int active = reinterpret_cast<int(__thiscall*)(void*)>(0x446260)(self);
        if (LoginTimingActive())
        {
            if (!preWaitSeen) { preWaitSeen = true; JoinTiming("login pre-animation first poll"); }
            if (!active && !preWaitDone) { preWaitDone = true; JoinTiming("login pre-animation complete"); }
        }
        return active;
    }

    int __cdecl TraceNativeLogin(const wchar_t* nickname)
    {
        const bool trace = LoginTimingActive();
        if (trace) JoinTiming("native network login entered");
        const int result = reinterpret_cast<int(__cdecl*)(const wchar_t*)>(0x418280)(nickname);
        if (trace)
        {
            JoinTiming("native network login returned");
            hook_output("[SpyNode] Login status: connected=%u, status=%d",
                static_cast<unsigned int>(*reinterpret_cast<unsigned char*>(0x6956F8)),
                *reinterpret_cast<int*>(0x695708));
        }
        return result;
    }

    void __fastcall TraceLoginReady(void* self, void*)
    {
        if (LoginTimingActive())
        {
            JoinTiming("network ready; starting native exit animation");
            successfulLoginObject = self;
            successfulExitPoll = false;
            successfulExitAnimation = static_cast<unsigned char*>(self) + 0xDC;
        }
        reinterpret_cast<void(__thiscall*)(void*)>(0x43D6E0)(self);
        if (fastLoginAnimations && LoginTimingActive() && successfulExitAnimation &&
            *reinterpret_cast<unsigned char*>(0x6956F8) &&
            FinishLoginAnimation(successfulExitAnimation, 1))
            JoinTiming("post-login animation accelerated at native success");
    }

    int __fastcall TraceLoginPostWait(void* self, void*)
    {
        // Native success handler 43D757 calls 446290 on login+DC,
        // which initializes state 1 (not state 2). Cancellation shares
        // the poll site; restrict acceleration to the successful object.
        if (fastLoginAnimations && self == successfulExitAnimation && !postWaitDone &&
            *reinterpret_cast<unsigned char*>(0x6956F8) &&
            FinishLoginAnimation(self, 1))
            JoinTiming("post-login animation accelerated");
        const int active = reinterpret_cast<int(__thiscall*)(void*)>(0x446260)(self);
        // Only retain the successful login object for the immediately ensuing pop.
        successfulExitPoll = LoginTimingActive() && successfulLoginObject &&
            self == successfulExitAnimation && !active &&
            *reinterpret_cast<unsigned char*>(0x6956F8);
        if (LoginTimingActive())
        {
            if (!postWaitSeen) { postWaitSeen = true; JoinTiming("login post-animation first poll"); }
            if (!active && !postWaitDone) { postWaitDone = true; JoinTiming("login post-animation complete"); }
        }
        return active;
    }

    bool fastDirectSearch = false;
    // 43E0A5 is the login update's native pop call, after state=7.
    // Keep the pop; append search to the native FIFO instead of rewriting
    // the screen stack. The engine owns both transitions and cleanup.
    bool traceDirectTransition = false;
    void __fastcall QueueSearchAfterLogin(void* frontend, void*)
    {
        bool prepared = false;
        const bool sameFrontend = frontend && frontend == *reinterpret_cast<void**>(0x6957A8);
        hook_output("[SpyNode] v9 direct entry: enabled=%d navigation=%d connectAttempted=%d searchAttempted=%d submitAttempted=%d successObject=%p connected=%d frontend=%p sameFrontend=%d",
            int(fastDirectSearch), int(NavigationRequested()), int(connectAttempted),
            int(searchMenuAttempted), int(submitAttempted), successfulExitAnimation,
            int(*reinterpret_cast<unsigned char*>(0x6956F8)), frontend, int(sameFrontend));
        if (sameFrontend)
            hook_output("[SpyNode] v9 frontend: queueField=%d screen=%X",
                Field<int>(frontend, 0x4C),
                reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(frontend));
        if (fastDirectSearch && NavigationRequested() && connectAttempted &&
            !searchMenuAttempted && !submitAttempted && successfulExitAnimation &&
            *reinterpret_cast<unsigned char*>(0x6956F8) &&
            frontend && frontend == *reinterpret_cast<void**>(0x6957A8) &&
            Field<int>(frontend, 0x4C) == 0 &&
            reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(frontend) == 0x64)
        {
            void* groups = Field<void*>(frontend, 4);
            void* menu = groups ? Field<void*>(groups, 0x40) : nullptr;
            // The group at +60 was not the object that executed the success callback.
            // Only use the captured object after its own completed exit poll.
            void* login = successfulExitPoll ? successfulLoginObject : nullptr;
            hook_output("[SpyNode] v9 objects: groups=%p menu=%p login=%p menuTable=%X menuState=%d loginState=%d successMatch=%d",
                groups, menu, login, menu ? Field<unsigned int>(menu, 0) : 0u,
                menu ? Field<int>(menu, 0x80) : -1, login ? Field<int>(login, 0x60) : -1,
                int(login && static_cast<unsigned char*>(login) + 0xDC == successfulExitAnimation));
            if (menu && login && Field<unsigned int>(menu, 0) == 0x633098 &&
                Field<int>(menu, 0x80) == 0 &&
                Field<int>(login, 0x60) == 7 &&
                static_cast<unsigned char*>(login) + 0xDC == successfulExitAnimation)
            {
                navigationBusy = true;
                const bool mainOK = SetMenuChoice(menu, 0x662410, 2);
                const bool networkOK = mainOK && SetMenuChoice(menu, 0x662450, 1);
                const bool roleOK = networkOK && SetMenuChoice(menu, 0x662458, 5);
                prepared = roleOK && TryFastSearch(menu, false);
                hook_output("[SpyNode] v9 preparation: main=%d network=%d role=%d search=%d",
                    int(mainOK), int(networkOK), int(roleOK), int(prepared));
                navigationBusy = false;
            }
        }
        if (!prepared)
            hook_output("[SpyNode] v9 direct search not prepared; retaining native pop and fallback.");
        // Consume the captured pointer before the native pop can release the object.
        successfulExitPoll = false;
        successfulLoginObject = nullptr;
        successfulExitAnimation = nullptr;
        // Always retain the original login pop, including cancellation.
        reinterpret_cast<void(__thiscall*)(void*)>(0x41D730)(frontend);
        if (prepared)
        {
            searchMenuAttempted = true;
            submitAttempted = true;
            traceDirectTransition = true;
            hook_output("[SpyNode] FastJoin v9: queued lobby search immediately after native login pop.");
            JoinTiming("connected; specific search queued");
            reinterpret_cast<void(__thiscall*)(void*, int)>(0x41D6B0)(frontend, 0x3C);
        }
    }

    // Trace the native FIFO consumer and transition-completion poll. These
    // functions are called by the frontend update, not by networking code.
    void __fastcall TraceTransitionQueue(void* self, void*)
    {
        const bool trace = traceDirectTransition && LoginTimingActive() &&
            self == *reinterpret_cast<void**>(0x6957A8);
        const int count = trace ? Field<int>(self, 0x4C) : 0;
        const int busy = trace ? Field<unsigned char>(self, 0x50) : 0;
        int next = 0;
        if (trace && count > 0 && count <= 10 && !busy)
        {
            const int head = Field<int>(self, 0x48);
            if (head >= 0 && head < 10)
                next = Field<int>(self, 0x1C + 4 * ((head + 1) % 10));
            hook_output("[SpyNode] v10 FIFO dispatch: pending=%d next=%X current=%X",
                count, next, reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(self));
            JoinTiming("native FIFO dispatch");
        }
        reinterpret_cast<void(__thiscall*)(void*)>(0x4207C0)(self);
    }

    bool fastMenuTransition = false;
    void* scopedMenuAnimation = nullptr;

    int __fastcall TraceMainMenuAnimation(void* animation, void*)
    {
        const int active = reinterpret_cast<int(__thiscall*)(void*)>(0x450500)(animation);
        if (fastMenuTransition && animation && animation == scopedMenuAnimation && active)
        {
            // Native update 454E70..455096 selects duration by state and
            // completes naturally when start+duration <= frontend clock.
            const int state = Field<int>(animation, 0x1A4);
            const unsigned int durationOffset = state == 5 ? 0x1D0 :
                state == 6 ? 0x1D4 : state == 7 ? 0x1EC : state == 8 ? 0x1F0 : 0;
            if (durationOffset)
            {
                const float now = *reinterpret_cast<float*>(0x8602E0);
                const float duration = Field<float>(animation, durationOffset);
                const float start = Field<float>(animation, 0x1A0);
                if (now >= 0.0f && now < 10000000.0f && duration > 0.0f &&
                    duration < 10.0f && start >= 0.0f && start <= now &&
                    now < start + duration)
                {
                    Field<float>(animation, 0x1A0) = now - duration - 0.05f;
                    hook_output("[SpyNode] v11 main-menu animation accelerated: state=%d duration=%f", state, duration);
                    JoinTiming("main-menu animation timer advanced");
                }
            }
        }
        // Keep original busy result; next native update must finish the animation.
        return active;
    }

    void __fastcall TraceTransitionPoll(void* self, void*, int current, int previous)
    {
        const bool trace = traceDirectTransition && LoginTimingActive() &&
            self == *reinterpret_cast<void**>(0x6957A8);
        const bool busy = trace && Field<unsigned char>(self, 0x50);
        // Scope only to the verified login/main-menu transition pair.
        scopedMenuAnimation = nullptr;
        if (busy && fastMenuTransition && current == 0x64 && previous == 0x1E &&
            *reinterpret_cast<unsigned char*>(0x6956F8))
        {
            void* groups = Field<void*>(self, 4);
            void* menu = groups ? Field<void*>(groups, 0x40) : nullptr;
            if (menu && Field<unsigned int>(menu, 0) == 0x633098)
            {
                void* data = Field<void*>(menu, 0x60);
                scopedMenuAnimation = data ? Field<void*>(data, 0xC) : nullptr;
            }
        }
        reinterpret_cast<void(__thiscall*)(void*, int, int)>(0x420AC0)(self, current, previous);
        scopedMenuAnimation = nullptr;
        if (busy && !Field<unsigned char>(self, 0x50))
        {
            hook_output("[SpyNode] v10 native transition complete: current=%X previous=%X now=%X pending=%d",
                current, previous, reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(self),
                Field<int>(self, 0x4C));
            JoinTiming("native screen transition complete");
            if (reinterpret_cast<int(__thiscall*)(void*)>(0x41D740)(self) == 0x3C)
                traceDirectTransition = false;
        }
    }

    void InstallTransitionDiagnostics()
    {
        const unsigned int sites[] = {0x420B77, 0x420BBB};
        const unsigned int targets[] = {0x4207C0, 0x420AC0};
        for (int i = 0; i < 2; ++i)
        {
            unsigned char expected[5] = {0xE8}, actual[5]{};
            const int displacement = static_cast<int>(targets[i]) - static_cast<int>(sites[i] + 5);
            memcpy(expected + 1, &displacement, sizeof(displacement));
            SIZE_T read = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(sites[i]),
                actual, sizeof(actual), &read) || read != sizeof(actual) ||
                memcmp(actual, expected, sizeof(expected)) != 0)
            {
                hook_output("[SpyNode] v10 transition diagnostics skipped: incompatible call %08X", sites[i]);
                return;
            }
        }
        InstallCallback("SpyNodeTransitionQueue", &TraceTransitionQueue, {cb::call(0x420B77)});
        InstallCallback("SpyNodeTransitionPoll", &TraceTransitionPoll, {cb::call(0x420BBB)});
        hook_output("[SpyNode] FastJoin v10 native transition diagnostics installed.");
        if (fastMenuTransition)
        {
            const unsigned char expected[] = {0xE8, 0xD2, 0x92, 0x02, 0x00};
            unsigned char actual[sizeof(expected)]{};
            SIZE_T read = 0;
            if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x427229),
                actual, sizeof(actual), &read) && read == sizeof(actual) &&
                memcmp(actual, expected, sizeof(expected)) == 0)
            {
                InstallCallback("SpyNodeMainMenuAnimation", &TraceMainMenuAnimation, {cb::call(0x427229)});
                hook_output("[SpyNode] FastJoin v11 main-menu animation experiment installed.");
            }
            else
                hook_output("[SpyNode] FastJoin v11 skipped: incompatible animation call.");
        }
    }

    void InstallDirectSearch()
    {
        const unsigned char expected[] = {0xE8, 0x86, 0xF6, 0xFD, 0xFF};
        unsigned char actual[sizeof(expected)]{};
        SIZE_T read = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x43E0A5),
            actual, sizeof(actual), &read) || read != sizeof(actual) ||
            memcmp(actual, expected, sizeof(expected)) != 0)
        {
            hook_output("[SpyNode] FastJoin v7 skipped: incompatible login pop call.");
            return;
        }
        InstallCallback("SpyNodeDirectSearch", &QueueSearchAfterLogin, {cb::call(0x43E0A5)});
        hook_output("[SpyNode] FastJoin v9 captured login object experiment installed.");
        InstallTransitionDiagnostics();
    }

    void InstallLoginTiming()
    {
        const unsigned int sites[] = {0x43DF79, 0x43DFE2, 0x43E080, 0x43E091};
        const unsigned int targets[] = {0x446260, 0x418280, 0x43D6E0, 0x446260};
        for (int i = 0; i < 4; ++i)
        {
            unsigned char expected[5] = {0xE8};
            const int displacement = static_cast<int>(targets[i]) - static_cast<int>(sites[i] + 5);
            memcpy(expected + 1, &displacement, sizeof(displacement));
            unsigned char actual[5]{};
            SIZE_T read = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(sites[i]),
                actual, sizeof(actual), &read) || read != sizeof(actual) ||
                memcmp(actual, expected, sizeof(expected)) != 0)
            {
                hook_output("[SpyNode] Login timing skipped: incompatible call %08X", sites[i]);
                return;
            }
        }
        InstallCallback("SpyNodeLoginPreWait", &TraceLoginPreWait, {cb::call(0x43DF79)});
        InstallCallback("SpyNodeNativeLoginTiming", &TraceNativeLogin, {cb::call(0x43DFE2)});
        InstallCallback("SpyNodeLoginReadyTiming", &TraceLoginReady, {cb::call(0x43E080)});
        InstallCallback("SpyNodeLoginPostWait", &TraceLoginPostWait, {cb::call(0x43E091)});
        hook_output("[SpyNode] FastJoin v4 login diagnostics installed.");
    }

    void InstallAutoNavigation()
    {
        // Validate original virtual update and event pointers before changing any.
        if (!CheckPointer(0x6330B4, 0x42AA00) || !CheckPointer(0x6330AC, 0x42AC20) ||
            !CheckPointer(0x636ED4, 0x43D130) || !CheckPointer(0x636ECC, 0x43CFA0) ||
            !CheckPointer(0x637944, 0x440A50) || !CheckPointer(0x63793C, 0x441110))
        {
            hook_output("[SpyNode] Auto navigation skipped: incompatible frontend.");
            return;
        }
        autoProfile = HookConfig::GetBool("SpyNode", "AutoSelectProfile", false);
        fastJoin = HookConfig::GetBool("SpyNode", "FastJoin", false);
        fastEarlyLogin = fastJoin && HookConfig::GetBool("SpyNode", "FastJoinEarlyLogin", false);
        fastLoginAnimations = fastJoin && HookConfig::GetBool("SpyNode", "FastJoinLoginAnimations", false);
        fastDirectSearch = fastJoin && HookConfig::GetBool("SpyNode", "FastJoinDirectSearch", false);
        fastMenuTransition = fastDirectSearch && HookConfig::GetBool("SpyNode", "FastJoinMenuTransition", false);
        if (fastJoin && (fastDirectSearch || fastLoginAnimations || HookConfig::GetBool("SpyNode", "FastJoinLoginTiming", false)))
            InstallLoginTiming();
        if (fastDirectSearch)
            InstallDirectSearch();
        if (fastJoin)
            hook_output("[SpyNode] FastJoin enabled; early login %s.", fastEarlyLogin ? "enabled" : "disabled");
        InstallVTableHook("SpyNodeMainMenu", &UpdateMainMenu, { 0x6330B4 });
        InstallVTableHook("SpyNodeNetworkName", &UpdateNetworkName, { 0x636ED4 });
        if (autoProfile)
            InstallVTableHook("SpyNodeProfile", &UpdateProfile, { 0x637944 });
        hook_output("[SpyNode] Auto navigation installed; automatic profile selection %s.",
            autoProfile ? "enabled" : "disabled");
    }

    bool HasExpectedUpdateCall()
    {
        const unsigned char expected[] = { 0xE8, 0x65, 0xF1, 0xFF, 0xFF };
        unsigned char actual[sizeof(expected)]{};
        SIZE_T read = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(0x437C76),
            actual, sizeof(actual), &read) && read == sizeof(actual) &&
            memcmp(actual, expected, sizeof(expected)) == 0;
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
    joinStart = GetTickCount64();
    // Preserve upstream defaults unless the player opts into SpyNode.
    const bool useSpyNode = HookConfig::GetBool("SpyNode", "Enabled", false);
    const char* domain = useSpyNode ? "spynode.net" : "openspy.net";
    mem::write_string(0x64F3D4, domain); // %s.ms%d.gamespy.com
    mem::write_string(0x64F45C, domain); // natneg2.gamespy.com
    mem::write_string(0x64F470, domain); // natneg1.gamespy.com
    mem::write_string(0x64F4AA, domain); // %s.master.gamespy.com

    if (useSpyNode && HookConfig::GetBool("SpyNode", "TraceFrontend", false))
        InstallFrontendTrace();

    const bool fastJoinRequested = useSpyNode && HookConfig::GetBool("SpyNode", "FastJoin", false);
    if (useSpyNode && (fastJoinRequested || HookConfig::GetBool("SpyNode", "ExperimentalLobbySearch", false)))
    {
        if (HasExpectedSearchCall())
        {
            InstallCallback("SpyNodeLobbySearch", &SearchSpecificLobby, { cb::call(0x4372F8) });
            if (fastJoinRequested || HookConfig::GetBool("SpyNode", "ExperimentalAutoSelect", false))
            {
                if (HasExpectedUpdateCall())
                {
                    InstallCallback("SpyNodeAutoSelect", &UpdateLobbySelection, { cb::call(0x437C76) });
                    autoSelectEnabled = true;
                    if (fastJoinRequested || HookConfig::GetBool("SpyNode", "AutoNavigate", false))
                        InstallAutoNavigation();
                }
                else
                    hook_output("[SpyNode] Auto-selection skipped: unsupported executable call site.");
            }
        }
        else
            hook_output("[SpyNode] Lobby search hook skipped: unsupported executable call site.");
    }
}
