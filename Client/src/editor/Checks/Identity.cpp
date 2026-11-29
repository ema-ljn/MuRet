#include "Checks/Identity.h"

#include <bit>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Checks
{
std::string BitsOf(float value)
{
    return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
}

std::string Joined(std::span<const int> values)
{
    std::string joined;
    for (const int value : values)
    {
        if (!joined.empty())
        {
            joined += ' ';
        }
        joined += std::to_string(value);
    }
    return joined;
}
} // namespace Client::Checks
