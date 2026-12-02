#include "Wire.h"

namespace MyDll
{
namespace Protocol
{
// 0x1002c651
void __stdcall XorWire(unsigned char* bytes, int length)
{
    int i;

    for (i = 0; i < length; ++i)
        bytes[i] ^= 0xaa;
}
} // namespace Protocol
} // namespace MyDll
