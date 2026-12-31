# Put the test firmware inside a stock 1.18 image so the bootloader still finds what it expects.
# usage: python3 merge.py BIN_138_1.bin ace60_test.bin out.bin
import sys, struct
stock = bytearray(open(sys.argv[1], 'rb').read())
ours = open(sys.argv[2], 'rb').read()
assert struct.unpack_from('<III', stock, 0x1b000) == (0xfc3019f5, 0x210341e4, 0x0118), 'not Ace 60 Pro 1.18'
assert len(ours) < 0xb000      # must stay below MCHOSE's switch curves
assert not any(stock[0x1a000:0x1b000])
assert len(ours) < 0x1b000 and ours[4:0x200] == bytes(0x1fc)
out = bytearray(stock)
out[0:4] = ours[0:4]                  # our entry jump; stock table at 0x004-0x1ff is kept
out[0x200:len(ours)] = ours[0x200:]
open(sys.argv[3], 'wb').write(out)
