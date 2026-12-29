using System.Runtime.InteropServices;
using System.Text;
using ShmBridge.Interop;
using Xunit;

namespace ShmBridge.Tests;

public sealed class ShmRingBufferTests
{
    [Fact]
    public void ProtocolStructSizes_MatchCppContracts()
    {
        Assert.Equal(32, Marshal.SizeOf<ShmSlotHeader>());
        Assert.Equal(40, Marshal.SizeOf<ShmRingHeader>());
    }

    [Fact]
    public void WriteAndReadLatest_ValidatesPayload()
    {
        const string name = "/adv_shm_xunit_test";
        NativeMethods.shm_bridge_unlink(name);

        using var reader = ShmRingReader.Create(name, capacity: 8);
        var msg = Encoding.UTF8.GetBytes("FRAME-001");
        Assert.Equal(0, reader.Write(msg, 123456UL));

        int rc = reader.TryReadLatest(out var payload, out var seq, out var ts);
        Assert.Equal(1, rc);
        Assert.Equal("FRAME-001", Encoding.UTF8.GetString(payload));
        Assert.True(seq % 2 == 0);
        Assert.Equal(123456UL, ts);

        NativeMethods.shm_bridge_unlink(name);
    }
}
