// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Threading;

namespace System.Net.Sockets
{
    public partial class SocketAsyncEventArgs
    {
        private static readonly bool s_useLegacyWindowsConnect =
            AppContext.TryGetSwitch("System.Net.Sockets.UseLegacyWindowsConnect", out bool enabled)
                ? enabled : !OperatingSystem.IsWindowsVersionAtLeast(5, 1);

        private SocketError StartLegacyConnect(Socket socket, CancellationToken cancellationToken)
        {
            // Windows 2000 and earlier lack ConnectEx. Poll a nonblocking socket
            // on a worker so cancellation/disposal never waits on blocking connect.
            ThreadPool.UnsafeQueueUserWorkItem(static state =>
                state.Args.LegacyConnect(state.Socket, state.Token),
                (Args: this, Socket: socket, Token: cancellationToken), preferLocal: false);
            return SocketError.IOPending;
        }

        private void LegacyConnect(Socket socket, CancellationToken cancellationToken)
        {
            SocketError error = SocketError.OperationAborted;
            int transferred = 0;
            bool restoreBlocking = false;
            try
            {
                cancellationToken.ThrowIfCancellationRequested();
                restoreBlocking = socket.Blocking;
                socket.Blocking = false;
                error = SocketPal.Connect(socket.SafeHandle, _socketAddress!.Buffer);
                while (error is SocketError.WouldBlock or SocketError.InProgress or SocketError.AlreadyInProgress)
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    if (socket.Poll(100_000, SelectMode.SelectWrite) || socket.Poll(0, SelectMode.SelectError))
                    {
                        error = (SocketError)(int)socket.GetSocketOption(SocketOptionLevel.Socket, SocketOptionName.Error)!;
                    }
                }

                // ConnectEx can send the event args' initial buffer as well.
                while (error == SocketError.Success && transferred < _count)
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    error = SocketPal.Send(socket.SafeHandle, _buffer.Span.Slice(_offset + transferred, _count - transferred),
                        SocketFlags.None, out int sent);
                    transferred += sent;
                    if (error == SocketError.WouldBlock)
                    {
                        socket.Poll(100_000, SelectMode.SelectWrite);
                        error = SocketError.Success;
                    }
                    else if (error == SocketError.Success && sent == 0)
                    {
                        error = SocketError.ConnectionReset;
                    }
                }
                cancellationToken.ThrowIfCancellationRequested();
            }
            catch (OperationCanceledException)
            {
                error = SocketError.OperationAborted;
            }
            catch (ObjectDisposedException)
            {
                error = SocketError.OperationAborted;
            }
            catch (SocketException exception)
            {
                error = exception.SocketErrorCode;
            }
            finally
            {
                if (restoreBlocking)
                {
                    try
                    {
                        socket.Blocking = true;
                    }
                    catch (ObjectDisposedException)
                    {
                        error = SocketError.OperationAborted;
                    }
                    catch (SocketException exception)
                    {
                        error = exception.SocketErrorCode;
                    }
                }
            }

            if (error == SocketError.Success)
            {
                FinishOperationAsyncSuccess(transferred, SocketFlags.None);
            }
            else
            {
                if (error == SocketError.OperationAborted)
                {
                    // Polling cancellation must also stop a native connect that
                    // could otherwise finish after its managed operation ended.
                    socket.Dispose();
                }
                FinishOperationAsyncFailure(error, transferred, SocketFlags.None);
            }
        }
    }
}
