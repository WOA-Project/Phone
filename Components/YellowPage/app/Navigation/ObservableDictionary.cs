/*++

Module Name:

    ObservableDictionary.cs

Abstract:

    Expose the YellowPage view model as a Windows Runtime observable map.
    Preserve the original notifications for indexer assignments and Clear.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections;
using System.Collections.Generic;
using System.Diagnostics.CodeAnalysis;
using System.Linq;
using Windows.Foundation.Collections;

namespace YellowPageUAP.Common;

public class ObservableDictionary : IObservableMap<string, object>
{
    private class ObservableDictionaryChangedEventArgs : IMapChangedEventArgs<string>
    {
        public ObservableDictionaryChangedEventArgs(CollectionChange change, string key)
        {
            CollectionChange = change;
            Key = key;
        }

        public CollectionChange CollectionChange { get; private set; }
        public string Key { get; private set; }
    }

    private readonly Dictionary<string, object> _dictionary = new();

    public event MapChangedEventHandler<string, object>? MapChanged;

    private void InvokeMapChanged(CollectionChange change, string key)
    {
        MapChanged?.Invoke(this, new ObservableDictionaryChangedEventArgs(change, key));
    }

    public void Add(string key, object value)
    {
        _dictionary.Add(key, value);
        InvokeMapChanged(CollectionChange.ItemInserted, key);
    }

    public void Add(KeyValuePair<string, object> item)
    {
        Add(item.Key, item.Value);
    }

    public bool Remove(string key)
    {
        if (!_dictionary.Remove(key))
        {
            return false;
        }

        InvokeMapChanged(CollectionChange.ItemRemoved, key);
        return true;
    }

    public bool Remove(KeyValuePair<string, object> item)
    {
        return _dictionary.TryGetValue(item.Key, out object? value)
            && object.Equals(item.Value, value)
            && Remove(item.Key);
    }

    public object this[string key]
    {
        get => _dictionary[key];
        set
        {
            //
            // Indexer assignments report ItemChanged even for a new key.
            //

            _dictionary[key] = value;
            InvokeMapChanged(CollectionChange.ItemChanged, key);
        }
    }

    public void Clear()
    {
        //
        // The map is already empty when the first handler runs. A handler
        // can add new entries without altering the pending notifications.
        //

        string[] keys = _dictionary.Keys.ToArray();
        _dictionary.Clear();

        foreach (string key in keys)
        {
            InvokeMapChanged(CollectionChange.ItemRemoved, key);
        }
    }

    public ICollection<string> Keys => _dictionary.Keys;

    public bool ContainsKey(string key) => _dictionary.ContainsKey(key);

    public bool TryGetValue(string key, [MaybeNullWhen(false)] out object value) =>
        _dictionary.TryGetValue(key, out value);

    public ICollection<object> Values => _dictionary.Values;

    public bool Contains(KeyValuePair<string, object> item) =>
        ((ICollection<KeyValuePair<string, object>>)_dictionary).Contains(item);

    public int Count => _dictionary.Count;

    public bool IsReadOnly => false;

    public IEnumerator<KeyValuePair<string, object>> GetEnumerator() =>
        _dictionary.GetEnumerator();

    IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

    public void CopyTo(KeyValuePair<string, object>[] array, int arrayIndex)
    {
        //
        // The original loop stops at the end of the destination array,
        // even when there are more entries in the dictionary.
        //

        int length = array.Length;

        foreach (KeyValuePair<string, object> item in _dictionary)
        {
            if (arrayIndex >= length)
            {
                break;
            }

            array[arrayIndex++] = item;
        }
    }
}
