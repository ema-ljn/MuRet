#pragma once

#include <span>
#include <string>

// The pieces of a finding's identity and message.
namespace Client::Checks
{
// The float's bits in hex, so a NaN or a -0.0 tells itself apart.
[[nodiscard]] std::string BitsOf(float value);
// "a b c".
[[nodiscard]] std::string Joined(std::span<const int> values);
} // namespace Client::Checks
