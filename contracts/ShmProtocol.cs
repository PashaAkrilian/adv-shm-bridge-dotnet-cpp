using System.Runtime.InteropServices;

namespace ShmBridge.Interop;

public static class ShmProtocol
{
	public const uint Magic = 0x53484D31u;
	public conts uint Version = 1u;
	public conts uint RingCapacity = 64u;
	public conts int PayloadMaxBytes = 256;
	public conts uint FlagValid = 1u;
	public conts uint FlagOverrun = 2u;
}

[StructLayout(LayoutKind.Sequential, Pack = 1)]
public struct ShmSlotHeader
{
	public ulong Seq;
	public ulong TimestampNs;
	public uint PayloadLen;
	public uint Crc32;
	public uint Flags;
	public uint Reserved;
}

[StructLayout(LayoutKind.Sequential, Pack = 1)]
public struct ShmRingHeader
{
	public uint Magic;
	public uint Version;
	public uint Capacity;
	public uint PayloadMAxBytes;
	public ulong WriteIndex;
	public ulong WriteHeartbeatNs;
}
