#pragma once
#include <cstddef>

namespace ServerDomain
{
    // Only the 11-character replacement used by the existing hook is known.
    // Do not infer a larger patch capacity from the INI or DNS limits.
    constexpr std::size_t MaxLength = 11;
    constexpr std::size_t FieldSize = MaxLength + 1;

    inline bool IsLetter(char ch)
    {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }

    inline bool IsValid(const char* value)
    {
        if (!value || !*value)
            return false;

        bool sawDot = false;
        bool labelHasLetter = false;
        std::size_t labelLength = 0;
        std::size_t i = 0;
        for (; value[i]; ++i)
        {
            if (i >= MaxLength)
                return false;
            const char ch = value[i];
            if (ch == '.')
            {
                if (labelLength == 0 || value[i - 1] == '-')
                    return false;
                sawDot = true;
                labelLength = 0;
                labelHasLetter = false;
                continue;
            }
            if (!(IsLetter(ch) || (ch >= '0' && ch <= '9') || ch == '-'))
                return false;
            if (labelLength == 0 && ch == '-')
                return false;
            labelHasLetter = labelHasLetter || IsLetter(ch);
            ++labelLength;
        }

        // Require a dotted DNS name whose last label includes a letter.
        // This excludes IPv4 literals, trailing dots, and empty labels.
        return sawDot && labelLength != 0 && value[i - 1] != '-' && labelHasLetter;
    }

    // Returns false for an explicitly requested but invalid custom target.
    // Use a reserved .invalid name instead of silently selecting production.
    inline bool Select(bool useCustom, const char* custom, bool useSpyNode,
                       char (&domain)[FieldSize])
    {
        const bool valid = !useCustom || IsValid(custom);
        const char* selected = !valid ? "bad.invalid" :
            useCustom ? custom : useSpyNode ? "spynode.net" : "openspy.net";
        std::size_t i = 0;
        for (; selected[i] && i < MaxLength; ++i)
            domain[i] = selected[i];
        for (; i < FieldSize; ++i)
            domain[i] = '\0';
        return valid;
    }
}
