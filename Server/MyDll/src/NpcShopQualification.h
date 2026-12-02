#pragma once

#include "Protocol/WorldEntry.h"

namespace MyDll
{
namespace Boot
{
typedef void (*NpcShopReceipt)(const char*, unsigned, unsigned long, unsigned long);

void BeginNpcShopEpoch();
bool AdmitNpcShopFixtureRequest(unsigned head, const unsigned char* packet, unsigned length, unsigned slot,
                                unsigned encrypted, NpcShopReceipt record);
unsigned FormatNpcShopFixtureSend(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                                  NpcShopReceipt record);
unsigned FormatNpcShopFixtureInventory(unsigned slot, const unsigned char* packet, unsigned length,
                                       unsigned char (&out)[Protocol::MaxClientInventoryBytes], NpcShopReceipt record);
} // namespace Boot
} // namespace MyDll
