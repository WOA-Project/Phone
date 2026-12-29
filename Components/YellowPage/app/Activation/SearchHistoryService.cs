/*++

Module Name:

    SearchHistoryService.cs

Abstract:

    Maintain the YellowPage SearchHistory setting and select suggestions
    for the original search box. The application supplies the setting
    accessors and shares one service between its search pages.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Linq;
using Windows.Data.Json;

namespace YellowPageUAP.Activation;

internal sealed class SearchHistoryService
{
    private const string SettingName = "SearchHistory";
    private const int HistoryLimit = 50;
    private const int SuggestionLimit = 10;

    private readonly Func<string, string?> _readSetting;
    private readonly Action<string, string> _writeSetting;
    private readonly Func<DateTime> _now;
    private Dictionary<string, DateTime>? _history;

    internal SearchHistoryService(
        Func<string, string?> readSetting,
        Action<string, string> writeSetting,
        Func<DateTime>? now = null
    )
    {
        _readSetting = readSetting;
        _writeSetting = writeSetting;
        _now = now ?? (() => DateTime.Now);
    }

    private Dictionary<string, DateTime> History => _history ??= Load();

    internal List<string> GetSuggestions(string? input)
    {
        //
        // The empty query displays recent searches. A typed query
        // omits the exact match and accepts a match anywhere in a key.
        //

        IEnumerable<KeyValuePair<string, DateTime>> matches;

        if (string.IsNullOrEmpty(input))
        {
            matches = History;
        }
        else
        {
            string query = input.ToUpper();
            matches = History.Where(entry =>
            {
                string key = entry.Key.ToUpper();
                return key.Contains(query, StringComparison.Ordinal) && key != query;
            });
        }

        return matches
            .OrderByDescending(entry => entry.Value)
            .Select(entry => entry.Key)
            .Take(SuggestionLimit)
            .ToList();
    }

    internal void RecordSearch(string? input)
    {
        if (string.IsNullOrWhiteSpace(input))
        {
            return;
        }

        //
        // Keep spaces in the key. As in the original, an existing key
        // changes its time without entering the eviction branch.
        //

        Dictionary<string, DateTime> history = History;
        string key = input.ToUpper();

        if (history.ContainsKey(key))
        {
            history[key] = _now();
        }
        else
        {
            history.Add(key, _now());

            if (history.Count > HistoryLimit)
            {
                var oldest = history
                    .OrderBy(entry => entry.Value)
                    .Select(entry => entry.Key)
                    .Take(history.Count - HistoryLimit);

                foreach (string expired in oldest)
                {
                    history.Remove(expired);
                }
            }
        }

        Save(history);
    }

    private Dictionary<string, DateTime> Load()
    {
        var history = new Dictionary<string, DateTime>();
        string? text = _readSetting(SettingName);

        if (string.IsNullOrEmpty(text))
        {
            return history;
        }

        //
        // Read the array before building the dictionary. A bad array
        // element ends enumeration, leaving earlier items intact.
        // Duplicate keys fail later in the dictionary insertion loop.
        //

        var entries = new List<KeyValuePair<string, DateTime>>();

        try
        {
            JsonArray array = JsonArray.Parse(text);

            for (int index = 0; index < array.Count; index++)
            {
                JsonObject item = array[index].GetObject();
                entries.Add(ReadEntry(item));
            }
        }
        catch (Exception)
        {
            // The original array reader returns the entries collected so far.
        }

        foreach (var entry in entries)
        {
            history.Add(entry.Key, entry.Value);
        }

        return history;
    }

    private static KeyValuePair<string, DateTime> ReadEntry(JsonObject item)
    {
        string key = string.Empty;
        DateTime time = default;

        try
        {
            key = item.GetNamedString("Key", string.Empty);
            DateTime.TryParse(item.GetNamedString("LastSearchTime"), out time);
        }
        catch (Exception)
        {
            // The entry parser retains the fields it has already read.
        }

        return new KeyValuePair<string, DateTime>(key, time);
    }

    private void Save(Dictionary<string, DateTime> history)
    {
        var array = new JsonArray();

        foreach (var entry in history)
        {
            var item = new JsonObject();
            item.SetNamedValue("Key", JsonValue.CreateStringValue(entry.Key));
            item.SetNamedValue("LastSearchTime", JsonValue.CreateStringValue(entry.Value.ToString()));
            array.Add(item);
        }

        _writeSetting(SettingName, array.Stringify());
    }
}
