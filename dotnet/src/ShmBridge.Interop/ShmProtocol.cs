using System.Runtime.InteropServices;

namespace ShmBridge.Interop;

public static class ShmProtocol
{
    public const uint Magic = 0x53484D31u;
    public const uint Version = 1u;
    public const uint RingCapacity = 64u;
    public const int PayloadMaxBytes = 256;
    public const uint FlagValid = 1u;
    public const uint FlagOverrun = 2u;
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
    public uint PayloadMaxBytes;
    public ulong WriteIndex;
    public ulong WriterPid;
    public ulong WriterHeartbeatNs;
}
