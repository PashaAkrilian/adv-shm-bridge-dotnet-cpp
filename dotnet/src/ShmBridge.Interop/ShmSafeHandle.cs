using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace ShmBridge.Interop;

public sealed class ShmSafeHandle : SafeHandleZeroOrMinusOneIsInvalid
{
	public ShmSafeHandle() : base(ownsHandle: true) { }

	public ShmSafeHandle(IntPtr preexistingHandle, bool ownsHandle) : base(ownsHandle)
	{
		SetHandle(preexistingHandle);
	}

	protected override bool ReleaseHandle()
	{
		if (handle != IntPtr.Zero)
		{
			NativeMethods.shm_bridge_close(handle);
			handle = IntPtr.Zero;
		}
		return true;
	}
}

internal static partial class NativeMethods
{
	private const string LibName = "shm_bridge";

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern IntPtr shm_bridge_create(
			[MarshalAs(UnmanagedType.LPStr)] string name,
			uint capacity,
			uint payloadMax);

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern IntPtr shm_bridge_open(
			[MarshalAs(UnmanagedType.LPStr)] string name);

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern void shm_bridge_close(IntPtr handle);

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern void shm_bridge_unlink(
			[MarshalAs(UnmanagedType.LPStr)] string name);

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern unsafe int shm_bridge_write(
			IntPtr handle,
			byte* payload,
			uint payloadLen,
			ulong timestampNs);

	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern unsafe int shm_bridge_read_latest(
			IntPtr handle,
			byte* outPayload,
			uint outCapacity,
			out uint outLen,
			out ulong ourSeq,
			out ulong outTimestampNs);
	[DllImport(LibName, CallingConvention = CallingConvention.Cdecl)]
	internal static extern ulong shm_bridge_writer_pid(IntPtr handle);
}
