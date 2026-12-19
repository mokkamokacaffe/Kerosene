using System;
using System.IO;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using System.IO.Compression;

namespace KeroseneSetup
{
    sealed class Release
    {
        public const string Bundled = "0.14.0-alpha";
        public const string Project = "https://github.com/ACDevkit/Kerosene/releases";
        public readonly string Tag;
        readonly Dictionary<string, string> hashes = new Dictionary<string, string>();
        readonly Dictionary<string, Package> cache = new Dictionary<string, Package>();

        public static bool Valid(string v)
        {
            return v != null &&
                   Regex.IsMatch(v, @"^\d{1,5}\.\d{1,5}\.\d{1,5}(?:-[a-zA-Z]+(?:[.-]?\d{1,5})?)?$");
        }

        public static int Compare(string a, string b)
        {
            Files.Require(Valid(a) && Valid(b), "Cannot compare unknown versions.");
            var x = a.Split('-');
            var y = b.Split('-');
            int cmp = new Version(x[0]).CompareTo(new Version(y[0]));
            if (cmp != 0)
                return cmp;
            if (x.Length != y.Length)
                return y.Length.CompareTo(x.Length);
            if (x.Length == 1)
                return 0;
            var l = Regex.Match(a, @"-([a-zA-Z]+)[.-]?(\d*)$");
            var r = Regex.Match(b, @"-([a-zA-Z]+)[.-]?(\d*)$");
            cmp = String.Compare(l.Groups[1].Value, r.Groups[1].Value, StringComparison.OrdinalIgnoreCase);
            return cmp == 0
                       ? Int32.Parse("0" + l.Groups[2].Value).CompareTo(Int32.Parse("0" + r.Groups[2].Value))
                       : cmp;
        }

        public Release()
        {
            Tag = Bundled;
            hashes.Add("larp", "96670568da388bc843266c3d0da31a5c756065734b75f6f12d9f8e829375ec5a");
            hashes.Add("victory-darner", "d914787520445b3dfd4941c6a31f159e79517fc7c10b1bd60131d6ee5e0e9fca");
        }

        public static byte[] Resource(string name)
        {
            using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
            {
                Files.Require(s != null, "Missing installer resource: " + name);
                return Files.Read(s, 64 * 1024 * 1024);
            }
        }

        // Public release metadata only. No token, folder names or machine identifiers.
        static byte[] Get(string address, int max)
        {
            var uri = new Uri(address);
            for (int i = 0; i < 4; i++)
            {
                Files.Require(uri.Scheme == "https" && uri.IsDefaultPort &&
                                  new[] { "github.com", "api.github.com",
                                          "release-assets.githubusercontent.com",
                                          "objects.githubusercontent.com" }
                                      .Contains(uri.Host),
                              "Unexpected release host.");
                var req = (HttpWebRequest)WebRequest.Create(uri);
                req.AllowAutoRedirect = false;
                req.UserAgent = "Kerosene-Setup/1.0";
                req.Timeout = 22000;
                req.ReadWriteTimeout = 22000;
                using (var response = (HttpWebResponse)req.GetResponse())
                {
                    if ((int)response.StatusCode >= 300 && (int)response.StatusCode < 400)
                    {
                        uri = new Uri(uri, response.Headers["Location"]);
                        continue;
                    }
                    Files.Require(response.StatusCode == HttpStatusCode.OK && response.ContentLength <= max,
                                  "Release download unavailable or too large.");
                    using (var s = response.GetResponseStream()) return Files.Read(s, max);
                }
            }
            throw new IOException("Unexpected redirect chain.");
        }

        public sealed class Meta
        {
            public string tag_name { get; set; }
            public Asset[] assets { get; set; }
        }
        public sealed class Asset
        {
            public string name { get; set; }
            public string digest { get; set; }
        }
        string Url(string name)
        {
            return Project + "/download/v" + Tag + "/Kerosene-" + Tag + "-" + name;
        }

        public static Release Latest()
        {
            var meta = new JavaScriptSerializer().Deserialize<Meta>(Files.Utf8.GetString(
                Get("https://api.github.com/repos/ACDevkit/Kerosene/releases/latest", 1024 * 1024)));
            Files.Require(meta != null && meta.tag_name != null && meta.tag_name.StartsWith("v") &&
                              Valid(meta.tag_name.Substring(1)),
                          "Unknown Kerosene release format.");
            if (Compare(meta.tag_name.Substring(1), Bundled) <= 0)
                return new Release();
            return new Release(meta);
        }

        Release(Meta meta)
        {
            Tag = meta.tag_name.Substring(1);
            var manifest = Files.Utf8.GetString(Get(Url("SHA256SUMS.txt"), 32768));
            foreach (string family in new[] { "larp", "victory-darner" })
            {
                var name = "Kerosene-" + Tag + "-" + family + ".zip";
                var line =
                    Regex.Match(manifest, @"(?im)^([0-9a-f]{64})[ \t]+\*?" + Regex.Escape(name) + @"\r?$");
                var asset = meta.assets.SingleOrDefault(a => a.name == name);
                Files.Require(line.Success && asset != null &&
                                  Files.CI.Equals("sha256:" + line.Groups[1].Value, asset.digest),
                              "The published package checksums disagree or are unavailable.");
                hashes.Add(family, line.Groups[1].Value);
            }
        }

        public Package Payload(string family)
        {
            if (!cache.ContainsKey(family))
            {
                var bytes =
                    Tag == Bundled ? Resource(family + ".zip") : Get(Url(family + ".zip"), 64 * 1024 * 1024);
                Files.Require(Files.CI.Equals(Files.Hash(bytes), hashes[family]),
                              "Release checksum mismatch. Nothing was installed.");
                cache.Add(family, new Package(bytes, family == "larp"));
            }
            return cache[family];
        }
    }

    sealed class Package
    {
        public readonly Dictionary<string, byte[]> Data = new Dictionary<string, byte[]>(Files.CI);
        public byte[] Loader, Sdl;
        public Package(byte[] bytes, bool larp)
        {
            using (var zip = new ZipArchive(new MemoryStream(bytes), ZipArchiveMode.Read))
            {
                int left = 128 * 1024 * 1024;
                Files.Require(zip.Entries.Count <= 2048, "Too many release files.");
                foreach (var e in zip.Entries)
                {
                    if (String.IsNullOrEmpty(e.Name))
                        continue;
                    string path = e.FullName;
                    if (path != "bin/xinput1_4.dll" && path != "sdl3/SDL3.dll" && !path.StartsWith("mods/"))
                        continue;
                    Files.Require(e.Length <= left, "Release payload is too large.");
                    byte[] data;
                    using (var s = e.Open()) data = Files.Read(s, left);
                    left -= data.Length;
                    if (path == "bin/xinput1_4.dll")
                    {
                        Loader = data;
                        continue;
                    }
                    if (path == "sdl3/SDL3.dll")
                    {
                        Sdl = data;
                        continue;
                    }
                    path = path.Substring(5);
                    Files.Require(
                        !path.Contains("\\") &&
                            (path == "Kerosene.asi" || path == "ViceHook.dll" ||
                             Regex.IsMatch(
                                 path,
                                 @"^Kerosene/(?:[\w.-]+\.(?:png|txt)|(?:locales|themes|pricedown|xmas)/[\w ./()-]+\.(?:png|txt|ini|json)|update\.(bat|sh)|updater/install\.(bat|sh))$")),
                        "Unexpected release file. Use the latest official installer.\n" + path);
                    Data.Add(path.Replace('/', '\\'), data);
                }
            }
            Files.Require(Data.ContainsKey("Kerosene.asi") && Data.ContainsKey("ViceHook.dll") &&
                              Data.ContainsKey(@"Kerosene\banner.png") && (!larp || Loader != null),
                          "Release files are missing.");
        }
    }
}
