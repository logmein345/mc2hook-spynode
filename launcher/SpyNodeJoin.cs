using System;
using System.Diagnostics;
using System.IO;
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
