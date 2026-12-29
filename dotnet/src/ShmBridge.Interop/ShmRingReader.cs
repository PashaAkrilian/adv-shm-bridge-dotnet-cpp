namespace ShmBridge.Interop;

public sealed class ShmRingReader : IDisposable
{
	private readonly ShmSafeHandle _handle;
	private readonly byte[] _buffer = new byte[ShmProtocol.PayloadMaxBytes];

	private ShmRingReader(ShmSafeHandle handle) => _handle = handle;

	public static ShmRingReader Create(string name, uint capacity = ShmProtocol.RingCapacity)
	{
		var ptr = NativeMethods.shm_bridge_create(name, capacity, ShmProtocol.PayloadMaxBytes);
		if (ptr == IntPtr.Zero) throw new InvalidOperationException($"Failed to create shm '{name}'.");
		return new ShmRingReader(new ShmSafeHandle(ptr, ownsHandle: true));
	}

	public static ShmRingReader Open(string name)
	{
		var ptr = NativeMethods.shm_bridge_open(name);
		if (ptr == IntPtr.Zero) throw new InvalidOperationException($"Failed to open shm '{name}'.");
		return new ShmRingReader(new ShmSafeHandle(ptr, ownsHandle: true));
	}

	public unsafe int Write(ReadOnlySpan<byte> payload, ulong timestampNs)
	{
		if (payload.Length > ShmProtocol.PayloadMaxBytes)
			throw new ArgumentOutOfRangeException(nameof(payload));

		fixed (byte* p = payload)
		{
			return NativeMethods.shm_bridge_write(_handle.DangerousGetHandle(), p, (uint)payload.Length, timestampNs);
		}
	}

	public unsafe int TryReadLatest(out ReadOnlySpan<byte> payload, out ulong seq, out ulong timestampNs)
	{
		fixed (byte* p = _buffer)
		{
			int rc = NativeMethods.shm_bridge_read_latest(
				_handle.DangerousGetHandle(),
				p,
				(uint)_buffer.Length,
				out uint len,
				out seq,
				out timestampNs);

			payload = rc == 1 ? new ReadOnlySpan<byte>(_buffer, 0, (int)len) : ReadOnlySpan<byte>.Empty;
			return rc;
		}
	}

	public ulong WriterPid => NativeMethods.shm_bridge_writer_pid(_handle.DangerousGetHandle());

	public void Dispose() => _handle.Dispose();
}

