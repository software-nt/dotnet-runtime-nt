// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Threading;
using System.Threading.Tasks;
using Microsoft.DotNet.RemoteExecutor;
using Xunit;

namespace System.Net.Sockets.Tests
{
    [PlatformSpecific(TestPlatforms.Windows)]
    public class LegacyConnectTests
    {
        private static readonly TimeSpan s_timeout = TimeSpan.FromSeconds(30);

        private static RemoteInvokeOptions LegacyOptions()
        {
            RemoteInvokeOptions options = new();
            options.RuntimeConfigurationOptions.Add("System.Net.Sockets.UseLegacyWindowsConnect", true);
            return options;
        }

        private static Socket Listener()
        {
            Socket socket = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
            socket.Listen();
            return socket;
        }

        [ConditionalTheory(typeof(RemoteExecutor), nameof(RemoteExecutor.IsSupported))]
        [InlineData(true)]
        [InlineData(false)]
        public static async Task TaskConnect_PreservesBlocking(bool blocking)
        {
            await RemoteExecutor.Invoke(async blockingText =>
            {
                using Socket listener = Listener();
                using Socket client = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                client.Blocking = bool.Parse(blockingText);
                Task<Socket> accept = listener.AcceptAsync();
                await client.ConnectAsync(listener.LocalEndPoint!).WaitAsync(s_timeout);
                using Socket accepted = await accept.WaitAsync(s_timeout);
                Assert.True(client.Connected);
                Assert.Equal(bool.Parse(blockingText), client.Blocking);
            }, blocking.ToString(), LegacyOptions()).DisposeAsync();
        }

        [ConditionalTheory(typeof(RemoteExecutor), nameof(RemoteExecutor.IsSupported))]
        [InlineData(true)]
        [InlineData(false)]
        public static async Task EventArgsConnect_InitialBuffer(bool array)
        {
            await RemoteExecutor.Invoke(async arrayText =>
            {
                using Socket listener = Listener();
                using Socket client = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                using SocketAsyncEventArgs args = new() { RemoteEndPoint = listener.LocalEndPoint };
                byte[] data = [0, 1, 2, 3, 4];
                if (bool.Parse(arrayText))
                {
                    args.SetBuffer(data, 1, 3);
                }
                else
                {
                    args.SetBuffer(data.AsMemory(1, 3));
                }
                TaskCompletionSource completed = new(TaskCreationOptions.RunContinuationsAsynchronously);
                args.Completed += (_, _) => completed.TrySetResult();
                Task<Socket> accept = listener.AcceptAsync();
                Assert.True(client.ConnectAsync(args));
                await completed.Task.WaitAsync(s_timeout);
                Assert.Equal(SocketError.Success, args.SocketError);
                Assert.Equal(3, args.BytesTransferred);
                Assert.True(client.Blocking);
                using Socket accepted = await accept.WaitAsync(s_timeout);
                byte[] received = new byte[3];
                int count = 0;
                while (count != received.Length)
                {
                    int read = await accepted.ReceiveAsync(received.AsMemory(count), SocketFlags.None).AsTask().WaitAsync(s_timeout);
                    Assert.NotEqual(0, read);
                    count += read;
                }
                Assert.Equal(new byte[] { 1, 2, 3 }, received);
            }, array.ToString(), LegacyOptions()).DisposeAsync();
        }

        [ConditionalFact(typeof(RemoteExecutor), nameof(RemoteExecutor.IsSupported))]
        public static async Task TaskConnect_Refused()
        {
            await RemoteExecutor.Invoke(async () =>
            {
                using Socket bound = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                bound.Bind(new IPEndPoint(IPAddress.Loopback, 0));
                using Socket client = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                SocketException exception = await Assert.ThrowsAsync<SocketException>(() =>
                    client.ConnectAsync(bound.LocalEndPoint!).WaitAsync(s_timeout));
                Assert.Equal(SocketError.ConnectionRefused, exception.SocketErrorCode);
                Assert.True(client.Blocking);
                Assert.False(client.Connected);
            }, LegacyOptions()).DisposeAsync();
        }

        [ConditionalTheory(typeof(RemoteExecutor), nameof(RemoteExecutor.IsSupported))]
        [InlineData(true)]
        [InlineData(false)]
        public static async Task TaskConnect_CanceledOrDisposedWhileQueued(bool cancel)
        {
            await RemoteExecutor.Invoke(async cancelText =>
            {
                // Hold the only worker so this exercises cancellation after the
                // API accepted the operation, before the fallback starts polling.
                Assert.True(ThreadPool.SetMinThreads(1, 1));
                Assert.True(ThreadPool.SetMaxThreads(1, 1));
                using ManualResetEventSlim ready = new();
                using ManualResetEventSlim release = new();
                ThreadPool.UnsafeQueueUserWorkItem(_ =>
                {
                    ready.Set();
                    release.Wait(s_timeout);
                }, null);
                try
                {
                    Assert.True(ready.Wait(s_timeout));
                    using Socket listener = Listener();
                    using Socket client = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                    using CancellationTokenSource cancellation = new();
                    Task connect = client.ConnectAsync(listener.LocalEndPoint!, cancellation.Token).AsTask();
                    Assert.False(connect.IsCompleted);
                    if (bool.Parse(cancelText))
                    {
                        cancellation.Cancel();
                    }
                    else
                    {
                        client.Dispose();
                    }
                    release.Set();
                    if (bool.Parse(cancelText))
                    {
                        OperationCanceledException exception = await Assert.ThrowsAnyAsync<OperationCanceledException>(() => connect.WaitAsync(s_timeout));
                        Assert.Equal(cancellation.Token, exception.CancellationToken);
                        Assert.Throws<ObjectDisposedException>(() => client.Send(new byte[] { 1 }));
                    }
                    else
                    {
                        SocketException exception = await Assert.ThrowsAsync<SocketException>(() => connect.WaitAsync(s_timeout));
                        Assert.Equal(SocketError.OperationAborted, exception.SocketErrorCode);
                    }
                }
                finally
                {
                    release.Set();
                }
            }, cancel.ToString(), LegacyOptions()).DisposeAsync();
        }
    }
}
