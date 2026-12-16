using System;
using System.Diagnostics;
using System.IO;
using Microsoft.Win32;
using System.Windows.Forms;
using System.Text.RegularExpressions;

internal static class SpyNodeJoin
{
    internal static string Parse(string input)
    {
        const string prefix = "spynode://join/mclub2pc/";
        if (input == null || input.Length > 256 ||
            !input.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
            throw new ArgumentException("Unsupported SpyNode join link.");
        string encoded = input.Substring(prefix.Length);
        if (!Regex.IsMatch(encoded, @"\A(?:[A-Za-z0-9 -]|%[0-9A-Fa-f]{2})+\z"))
            throw new ArgumentException("Malformed lobby link.");
        string name = Uri.UnescapeDataString(encoded);
        if (!Regex.IsMatch(name, @"\A[A-Za-z0-9 -]{1,32}\z") || name != name.Trim())
            throw new ArgumentException("Unsupported lobby name.");
        return name;
    }

    private const string ProtocolKey = @"Software\Classes\spynode";
    private static int ManageRegistration()
    {
        string directory = AppDomain.CurrentDomain.BaseDirectory;
        string command = "\"" + Path.Combine(directory, "SpyNodeJoin.exe") + "\" \"%1\"";
        bool registered;
        using (RegistryKey key = Registry.CurrentUser.OpenSubKey(ProtocolKey))
        {
            registered = key != null;
            if (registered)
            {
                using (RegistryKey existing = key.OpenSubKey(@"shell\open\command"))
                {
                    if (existing == null || !String.Equals(existing.GetValue("") as string, command, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidOperationException("SpyNode links are registered to another installation. Remove that registration first.");
                }
            }
        }
        if (registered)
        {
            if (MessageBox.Show("SpyNode links are already registered for this installation. Remove registration?", "SpyNode setup", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
                return 0;
            Registry.CurrentUser.DeleteSubKeyTree(ProtocolKey);
            MessageBox.Show("SpyNode links have been unregistered.", "SpyNode setup");
            return 0;
        }
        foreach (string file in new[] { "mc2.exe", "dinput8.dll", "SpyNodeJoin.exe" })
            if (!File.Exists(Path.Combine(directory, file)))
                throw new FileNotFoundException("Place SpyNodeJoin.exe alongside mc2.exe and the SpyNode hook.");
        if (MessageBox.Show("Register SpyNode join links for this Windows user?", "SpyNode setup", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
            return 0;
        using (RegistryKey key = Registry.CurrentUser.CreateSubKey(ProtocolKey))
        {
            key.SetValue("", "URL:SpyNode Join Protocol", RegistryValueKind.String);
            key.SetValue("URL Protocol", "", RegistryValueKind.String);
            using (RegistryKey open = key.CreateSubKey(@"shell\open\command"))
                open.SetValue("", command, RegistryValueKind.String);
        }
        MessageBox.Show("SpyNode links are registered. You can now open join links from your browser.", "SpyNode setup");
        return 0;
    }

    [STAThread]
    private static int Main(string[] args)
    {
        try
        {
            if (args.Length == 1 && args[0] == "--self-test")
            {
                foreach (string uri in new[] {
                    "spynode://join/mclub2pc/Test%20Lobby",
                    "spynode://join/mclub2pc/Room-1" })
                    Parse(uri);
                foreach (string uri in new[] {
                    "https://join/mclub2pc/Test", "spynode://join/other/Test",
                    "spynode://join/mclub2pc/Test%22", "spynode://join/mclub2pc/Test%2520",
                    "spynode://join/mclub2pc/Test?x=1", "spynode://join/mclub2pc/../Test",
                    "spynode://join/mclub2pc/%20Test", "spynode://join/mclub2pc/Test%00",
                    "spynode://join/mclub2pc/123456789012345678901234567890123",
                    "spynode://join/mclub2pc/Test%ZZ" })
                {
                    try { Parse(uri); return 1; }
                    catch (ArgumentException) { }
                }
                return Parse("spynode://join/mclub2pc/Test%20Lobby") == "Test Lobby" ? 0 : 1;
            }
            if (args.Length == 0)
                return ManageRegistration();
            if (args.Length != 1)
                throw new ArgumentException("Expected exactly one SpyNode join link.");
            string name = Parse(args[0]);
            string directory = AppDomain.CurrentDomain.BaseDirectory;
            string executable = Path.Combine(directory, "mc2.exe");
            if (!File.Exists(executable) || !File.Exists(Path.Combine(directory, "dinput8.dll")))
                throw new FileNotFoundException("Install SpyNodeJoin.exe next to mc2.exe and the SpyNode hook.");
            if (System.Windows.Forms.MessageBox.Show(
                "Launch Midnight Club II and join \"" + name + "\"?",
                "SpyNode", System.Windows.Forms.MessageBoxButtons.YesNo,
                System.Windows.Forms.MessageBoxIcon.Question,
                System.Windows.Forms.MessageBoxDefaultButton.Button2) != System.Windows.Forms.DialogResult.Yes)
                return 0;
            using (Process.Start(new ProcessStartInfo {
                FileName = executable, WorkingDirectory = directory,
                Arguments = "-skipintro -spynodejoin \"" + name + "\"",
                UseShellExecute = false })) { }
            return 0;
        }
        catch (Exception ex)
        {
            System.Windows.Forms.MessageBox.Show(ex.Message, "SpyNode join",
                System.Windows.Forms.MessageBoxButtons.OK, System.Windows.Forms.MessageBoxIcon.Error);
            return 1;
        }
    }
}
