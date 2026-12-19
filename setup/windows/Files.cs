using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Threading;

namespace KeroseneSetup
{
    static class Files
    {
        internal static readonly StringComparer CI = StringComparer.OrdinalIgnoreCase;
        public static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);

        public static void Require(bool valid, string message)
        {
            if (!valid)
                throw new InvalidDataException(message);
        }

        public static string Full(string path)
        {
            Require(!String.IsNullOrWhiteSpace(path) && Regex.IsMatch(path, @"^[A-Za-z]:[\\/]") &&
                        !path.Substring(2).Contains(":"),
                    "Choose an absolute, local Windows folder.");
            var full = Path.GetFullPath(path);
            Require(new DriveInfo(full.Substring(0, 3)).DriveType != DriveType.Network,
                    "Choose a local folder, not a network drive.");
            return full.Length > 3 ? full.TrimEnd('\\') : full;
        }

        public static void NoLinks(string path)
        {
            for (string p = Full(path); p != null; p = Path.GetDirectoryName(p))
            {
                try
                {
                    Require((File.GetAttributes(p) & FileAttributes.ReparsePoint) == 0,
                            "Setup won't follow a link or junction. Choose its actual folder.\n" + p);
                }
                catch (FileNotFoundException)
                {
                }
                catch (DirectoryNotFoundException)
                {
                }
            }
        }

        public static string Under(string root, string relative)
        {
            root = Full(root);
            Require(!Path.IsPathRooted(relative) && !relative.Contains(":") &&
                        !relative.Split('\\', '/').Any(
                            s => s.Length == 0 || s.Trim() != s || s.EndsWith(".") ||
                                 s.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 ||
                                 Regex.IsMatch(s, @"^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\.|$)",
                                               RegexOptions.IgnoreCase)),
                    "Invalid relative file name: " + relative);
            string dest = Full(Path.Combine(root, relative));
            Require(dest.StartsWith(root + "\\", StringComparison.OrdinalIgnoreCase), "Invalid destination.");
            return dest;
        }

        public static byte[] Read(Stream input, int limit)
        {
            using (var buf = new MemoryStream())
            {
                byte[] part = new byte[65536];
                int n;
                while ((n = input.Read(part, 0, part.Length)) != 0)
                {
                    Require(buf.Length + n <= limit, "File exceeds the size limit.");
                    buf.Write(part, 0, n);
                }
                return buf.ToArray();
            }
        }

        public static byte[] Read(string path, int limit)
        {
            NoLinks(path);
            using (var stream = File.OpenRead(path)) return Read(stream, limit);
        }

        public static string Hash(byte[] bytes)
        {
            using (SHA256 sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(bytes))
                .Replace("-", "")
                .ToLowerInvariant();
        }

        public static string Digest(string path)
        {
            if (!File.Exists(path))
                return null;
            NoLinks(path);
            using (SHA256 sha = SHA256.Create()) using (var file = File.OpenRead(path)) return BitConverter
                .ToString(sha.ComputeHash(file))
                .Replace("-", "")
                .ToLowerInvariant();
        }

        public static string Text(string path)
        {
            return File.Exists(path) ? Utf8.GetString(Read(path, 2097152)).TrimStart('\uFEFF') : "";
        }

        // Input is never executed or loaded as a library.
        public static bool HasText(string path, string marker)
        {
            NoLinks(path);
            using (var stream = File.OpenRead(path))
            {
                byte[] block = new byte[65536];
                string previous = "";
                int n;
                while ((n = stream.Read(block, 0, block.Length)) > 0)
                {
                    string current = previous + Encoding.ASCII.GetString(block, 0, n);
                    if (current.Contains(marker))
                        return true;
                    previous = current.Substring(Math.Max(0, current.Length - marker.Length));
                }
            }
            return false;
        }
    }

    sealed class Change
    {
        public string Path, Before, After, Backup;
        public byte[] Bytes;
    }

    // Plan all destinations, including metadata, before committing any of them.
    sealed class Batch
    {
        readonly HashSet<string> paths = new HashSet<string>(Files.CI);
        readonly Dictionary<string, string> unchanged = new Dictionary<string, string>(Files.CI);
        readonly string home;
        public readonly List<Change> Changes = new List<Change>();
        public readonly List<string> Warnings = new List<string>();
        public readonly List<string> Notes = new List<string>();
        public readonly string Backup;
        public Batch(string setupHome)
        {
            home = setupHome;
            Backup = Files.Under(home, "Backups\\" + DateTime.UtcNow.ToString("yyyyMMdd-HHmmss") + "-" +
                                           Guid.NewGuid().ToString("N").Substring(0, 8));
        }

        public void Put(string path, byte[] bytes)
        {
            path = Files.Full(path);
            Files.NoLinks(path);
            Files.Require(paths.Add(path), "Two files target the same location:\n" + path);
            Files.Require(!Directory.Exists(path), "A directory is in the way:\n" + path);
            string before = Files.Digest(path);
            string after = bytes == null ? null : Files.Hash(bytes);
            if (before == after)
            {
                unchanged.Add(path, before);
                return;
            }
            if (before != null)
            {
                Files.Require((File.GetAttributes(path) & FileAttributes.ReadOnly) == 0,
                              "Read-only file:\n" + path);
                using (var f = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.None)) Files.Require(
                    f.Length <= 128 * 1024 * 1024, "Please back up this large file manually:\n" + path);
            }
            Changes.Add(new Change { Path = path, Before = before, After = after, Bytes = bytes });
        }

        static void Replace(string path, byte[] bytes, string expected)
        {
            Files.NoLinks(path);
            Files.Require(Files.Digest(path) == expected, "The file changed. Review again:\n" + path);
            if (bytes == null)
            {
                File.Delete(path);
                return;
            }
            string dir = Path.GetDirectoryName(path);
            Directory.CreateDirectory(dir);
            string temp = Path.Combine(dir, ".ks-" + Guid.NewGuid().ToString("N") + ".tmp");
            try
            {
                using (var f = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    f.Write(bytes, 0, bytes.Length);
                    f.Flush(true);
                }
                Files.NoLinks(path);
                Files.Require(Files.Digest(path) == expected, "File changed while installing:\n" + path);
                if (expected == null)
                    File.Move(temp, path);
                else
                    File.Replace(temp, path, null);
            }
            finally
            {
                if (File.Exists(temp))
                    File.Delete(temp);
            }
        }

        public void Commit(Action<int, string> status, CancellationToken cancel)
        {
            var applied = new Stack<Change>();
            foreach (var pair in unchanged)
            {
                cancel.ThrowIfCancellationRequested();
                Files.NoLinks(pair.Key);
                Files.Require(Files.Digest(pair.Key) == pair.Value,
                              "File changed since review. Review again:\n" + pair.Key);
            }
            if (Changes.Count == 0)
            {
                status(100, "All selected files already match.");
                return;
            }
            Files.NoLinks(Backup);
            Files.Require(!Directory.Exists(Backup), "Backup already exists. Please retry.");
            Directory.CreateDirectory(Backup);
            string index = Path.Combine(Backup, "files.txt");
            try
            {
                int i = 0;
                foreach (Change c in Changes)
                {
                    cancel.ThrowIfCancellationRequested();
                    Files.NoLinks(c.Path);
                    Files.Require(Files.Digest(c.Path) == c.Before, "Review again. File changed:\n" + c.Path);
                    if (c.Before != null)
                    {
                        c.Backup = Path.Combine(Backup, i.ToString("D5") + ".bak");
                        File.Copy(c.Path, c.Backup, false);
                        Files.Require(Files.Digest(c.Backup) == c.Before, "Backup verification failed.");
                    }
                    File.AppendAllText(index,
                                       (c.Backup == null ? "new" : Path.GetFileName(c.Backup)) + " | " +
                                           (c.Before ?? "-") + " | " + (c.After ?? "-") + " | " + c.Path +
                                           Environment.NewLine,
                                       Files.Utf8);
                    status(25 * ++i / Changes.Count, "Checking files and saving backups");
                }
                foreach (Change c in Changes)
                {
                    cancel.ThrowIfCancellationRequested();
                    Replace(c.Path, c.Bytes, c.Before);
                    applied.Push(c);
                    Files.Require(Files.Digest(c.Path) == c.After, "Verification failed:\n" + c.Path);
                    status(25 + 75 * applied.Count / Changes.Count, "Verified " + Path.GetFileName(c.Path));
                }
                cancel.ThrowIfCancellationRequested();
            }
            catch (Exception problem)
            {
                var failed = new List<string>();
                foreach (var c in applied)
                {
                    try
                    {
                        var bytes = c.Backup == null ? null : Files.Read(c.Backup, 128 * 1024 * 1024);
                        Files.Require(bytes == null || Files.Hash(bytes) == c.Before, "Backup changed.");
                        Replace(c.Path, bytes, c.After);
                        Files.Require(Files.Digest(c.Path) == c.Before, "Restore verification failed.");
                    }
                    catch
                    {
                        failed.Add(c.Path);
                    }
                }
                throw new IOException(problem.Message +
                                          (failed.Count == 0
                                               ? "\nAll file changes were rolled back."
                                               : "\nManual recovery required:\n" + String.Join("\n", failed)) +
                                          "\nBackup index: " + index,
                                      problem);
            }
        }
    }
}
