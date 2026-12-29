/*++

Module Name:

    IncrementalLoadingBase.cs

Abstract:

    Implement the Nearby Numbers incremental list and its dispatcher
    notifications. Derived sources supply the next page of items.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using System.Threading.Tasks;
using Windows.ApplicationModel.Core;
using Windows.Foundation;
using Windows.UI.Core;
using Windows.UI.Xaml.Data;

namespace CommonLibrary;

public class BindableObjectBase : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;

    public void NotifyChange([CallerMemberName] string? property = null)
    {
        if (!string.IsNullOrWhiteSpace(property))
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(property));
        }
    }

    protected async Task ExecuteOnUiThread(DispatchedHandler handler)
    {
        await CoreApplication.MainView.CoreWindow.Dispatcher.RunAsync(
            CoreDispatcherPriority.Normal,
            handler
        );
    }
}

public abstract class IncrementalLoadingBase :
    BindableObjectBase,
    IList,
    ISupportIncrementalLoading,
    INotifyCollectionChanged
{
    public delegate void LoadMoreDataStarting();
    public delegate void LoadMoreDataComplete();
    public delegate void LoadMoreDataFailed();

    private bool _isFirstPageLoadFailed;
    private bool _isLoadMoreFailed;
    private bool _isServerEmpty;
    private readonly List<object> _storage = new();
    private bool _busy;

    public event LoadMoreDataStarting? OnDataLoading;
    public event LoadMoreDataComplete? OnDataLoaded;
    public event LoadMoreDataFailed? OnDataFailed;
    public event NotifyCollectionChangedEventHandler? CollectionChanged;

    public bool IsFirstPageLoadFailed
    {
        get => _isFirstPageLoadFailed;
        set
        {
            if (_isFirstPageLoadFailed != value)
            {
                _isFirstPageLoadFailed = value;
                NotifyChange();
            }
        }
    }

    public bool IsLoadMoreFailed
    {
        get => _isLoadMoreFailed;
        set
        {
            if (_isLoadMoreFailed != value)
            {
                _isLoadMoreFailed = value;
                NotifyChange();
            }
        }
    }

    public bool IsServerEmpty
    {
        get => _isServerEmpty;
        set
        {
            if (_isServerEmpty != value)
            {
                _isServerEmpty = value;
                NotifyChange();
            }
        }
    }

    protected async void RaiseOndataLoading()
    {
        await ExecuteOnUiThread(() =>
        {
            IsLoadMoreFailed = false;
            IsServerEmpty = false;
            IsFirstPageLoadFailed = false;
            OnDataLoading?.Invoke();
        });
    }

    protected async void RaiseOnDataLoaded()
    {
        await ExecuteOnUiThread(() =>
        {
            IsServerEmpty = !IsLoadMoreFailed && !IsFirstPageLoadFailed && Count == 0;
            OnDataLoaded?.Invoke();
        });
    }

    protected async void RaiseOndataFialed()
    {
        await ExecuteOnUiThread(() =>
        {
            if (Count > 0)
            {
                IsLoadMoreFailed = true;
            }
            else
            {
                IsFirstPageLoadFailed = true;
            }

            OnDataFailed?.Invoke();
        });
    }

    public bool HasMoreItems => HasMoreItemsOverride();

    public IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count)
    {
        //
        // The original queues its loading notification before checking
        // whether another operation is still in progress.
        //

        RaiseOndataLoading();

        if (_busy)
        {
            throw new InvalidOperationException("Only one operation in flight at a time");
        }

        _busy = true;
        return AsyncInfo.Run<LoadMoreItemsResult>(c => LoadMoreItemsAsync(c, count));
    }

    private async Task<LoadMoreItemsResult> LoadMoreItemsAsync(CancellationToken c, uint count)
    {
        try
        {
            IList<object> items = await LoadMoreItemsOverrideAsync(c, count);
            int baseIndex = _storage.Count;

            _storage.InsertRange(baseIndex, items);
            NotifyOfInsertedItems(baseIndex, items.Count);
            RaiseOnDataLoaded();

            return new LoadMoreItemsResult { Count = (uint)items.Count };
        }
        finally
        {
            _busy = false;
        }
    }

    private void NotifyOfInsertedItems(int baseIndex, int count)
    {
        if (CollectionChanged == null)
        {
            return;
        }

        for (int i = baseIndex; i < baseIndex + count; ++i)
        {
            var args = new NotifyCollectionChangedEventArgs(
                NotifyCollectionChangedAction.Add,
                _storage[i],
                i
            );

            CollectionChanged(this, args);
        }
    }

    protected abstract Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    );

    protected abstract bool HasMoreItemsOverride();

    //
    // The projected incremental list is read-only. Only a completed
    // load inserts items into the backing list.
    //

    public int Add(object? value) => throw new NotImplementedException();

    public void Clear() => throw new NotImplementedException();

    public bool Contains(object? value) => _storage.Contains(value!);

    public int IndexOf(object? value) => _storage.IndexOf(value!);

    public void Insert(int index, object? value) => throw new NotImplementedException();

    public bool IsFixedSize => false;

    public bool IsReadOnly => true;

    public void Remove(object? value) => throw new NotImplementedException();

    public void RemoveAt(int index) => throw new NotImplementedException();

    public object? this[int index]
    {
        get => _storage[index];
        set => throw new NotImplementedException();
    }

    public void CopyTo(Array array, int index) => ((ICollection)_storage).CopyTo(array, index);

    public int Count => _storage.Count;

    public bool IsSynchronized => false;

    public object SyncRoot => throw new NotImplementedException();

    public IEnumerator GetEnumerator() => _storage.GetEnumerator();
}
